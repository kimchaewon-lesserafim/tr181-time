/****************************************************************************
**
** Copyright (c) 2021 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/
#ifndef _POSIX_SOURCE
#define _POSIX_SOURCE
#endif

#include <asm/types.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <net/if.h>
#include <pthread.h>

#include <netinet/in.h>

#include <linux/netlink.h>
#include <linux/rtnetlink.h>

#include <amxc/amxc.h>
#include <amxp/amxp.h>
#include <fcntl.h>

#include "utils.h"
#include "interface/interface_monitor.h"

#define BUFFER_SIZE (4096)

typedef struct {
    pthread_t monitor_thread;
    amxp_signal_t* signal;
    int netlink_socket;
    volatile bool active;
} interface_monitor_t;

static interface_monitor_t monitor;

static interface_state_t interface_monitor_check_carrier_up(const char* carrier);
static bool interface_monitor_create_netlink_socket(void);
static void interface_monitor_handle_netlink_messages(void);
static void* interface_monitor_serve(void* param);

bool interface_monitor_init(void) {
    bool rc = false;
    memset(&monitor, 0, sizeof(interface_monitor_t));
    when_failed(amxp_signal_new(NULL, &monitor.signal, INTERFACE_UPDATE_SIGNAL), exit);
    monitor.active = true;

    rc = interface_monitor_create_netlink_socket();
    when_false(rc, exit);
    rc = (0 == pthread_create(&monitor.monitor_thread, NULL, interface_monitor_serve, NULL));
exit:
    return rc;
}

void interface_monitor_cleanup(void) {
    monitor.active = false;
    (void) pthread_join(monitor.monitor_thread, NULL);
    if(-1 != monitor.netlink_socket) {
        close(monitor.netlink_socket);
    }
    amxp_signal_delete(&monitor.signal);
}

interface_state_t interface_monitor_get_state(const char* intf) {
    interface_state_t state = Interface_Invalid;
    amxc_string_t path;
    amxc_string_init(&path, 0);
    if(NULL != intf) {
        amxc_string_setf(&path, "/sys/class/net/%s/carrier", intf);
        const char* interface_path = amxc_string_get(&path, 0);

        when_null(interface_path, exit);
        if(0 == access(interface_path, F_OK)) {
            state = interface_monitor_check_carrier_up(interface_path);
        }
    }
exit:
    amxc_string_clean(&path);
    return state;
}

static interface_state_t interface_monitor_check_carrier_up(const char* carrier) {
    interface_state_t rc = Interface_Invalid;
    int carrier_state = -1;
    FILE* file = fopen(carrier, "r");

    when_null(file, exit);
    when_false((1 == fscanf(file, "%d", &carrier_state)), exit);

    switch(carrier_state) {
    case 1:
    {
        rc = Interface_Up;
    }
    break;
    case 0:
    {
        rc = Interface_Down;
    }
    break;
    default:
        rc = Interface_Invalid;

    }
exit:
    if(NULL != file) {
        fclose(file);
    }
    return rc;
}

static bool interface_monitor_create_netlink_socket(void) {
    struct sockaddr_nl addr;
    bool rc = false;

    monitor.netlink_socket = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
    when_false(0 < monitor.netlink_socket, exit);
    fcntl(monitor.netlink_socket, F_SETFL, O_NONBLOCK);

    memset((void*) &addr, 0, sizeof(addr));

    addr.nl_family = AF_NETLINK;
    addr.nl_pid = getpid();
    addr.nl_groups = RTMGRP_LINK | RTMGRP_IPV4_IFADDR | RTMGRP_IPV6_IFADDR;

    if(false == (rc = (bind(monitor.netlink_socket, (struct sockaddr*) &addr, sizeof(addr)) == 0))) {
        SAH_TRACEZ_ERROR(ME, "Netlink socket bind error: %d", errno);
        close(monitor.netlink_socket);
        monitor.netlink_socket = -1;
    }

exit:
    return rc;
}

static int wait_for_message(void) {
    struct timeval tv;
    fd_set readfds;
    tv.tv_sec = 1;
    tv.tv_usec = 0;

    FD_ZERO(&readfds);
    FD_SET(monitor.netlink_socket, &readfds);

    return select(monitor.netlink_socket + 1, &readfds, NULL, NULL, &tv);
}

static void interface_monitor_handle_netlink_messages(void) {
    int status;
    char buf[BUFFER_SIZE];
    struct iovec iov = { buf, sizeof buf };
    struct sockaddr_nl snl;
    struct msghdr msg;
    struct nlmsghdr* handler;

    if(wait_for_message() > 0) {
        memset(&msg, 0, sizeof(struct msghdr));

        msg.msg_name = (void*) &snl;
        msg.msg_namelen = sizeof(snl);
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;

        status = recvmsg(monitor.netlink_socket, &msg, 0);
        if(status > 0) {
            for(handler = (struct nlmsghdr*) buf;
                NLMSG_OK(handler, (unsigned int) status);
                handler = NLMSG_NEXT(handler, status)) {
                if((NLMSG_DONE != handler->nlmsg_type) && (NLMSG_ERROR != handler->nlmsg_type)) {
                    switch(handler->nlmsg_type) {
                    case RTM_NEWADDR:
                    case RTM_DELADDR:
                    case RTM_NEWLINK:
                    case RTM_DELLINK:
                    {
                        amxp_signal_emit(monitor.signal, NULL);
                    } break;
                    default:
                    {

                    }
                    }
                }
            }
        }
    }
}

static void* interface_monitor_serve(UNUSED void* param) {
    while(monitor.active) {
        interface_monitor_handle_netlink_messages();
    }
    return NULL;
}
