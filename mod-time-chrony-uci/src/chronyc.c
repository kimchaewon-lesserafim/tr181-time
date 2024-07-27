/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2023 SoftAtHome
**
** Redistribution and use in source and binary forms, with or without modification,
** are permitted provided that the following conditions are met:
**
** 1. Redistributions of source code must retain the above copyright notice,
** this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above copyright notice,
** this list of conditions and the following disclaimer in the documentation
** and/or other materials provided with the distribution.
**
** Subject to the terms and conditions of this license, each copyright holder
** and contributor hereby grants to those receiving rights under this license
** a perpetual, worldwide, non-exclusive, no-charge, royalty-free, irrevocable
** (except for failure to satisfy the conditions of this license) patent license
** to make, have made, use, offer to sell, sell, import, and otherwise transfer
** this software, where such license applies only to those patent claims, already
** acquired or hereafter acquired, licensable by such copyright holder or contributor
** that are necessarily infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright holders and
** non-copyrightable additions of contributors, in source or binary form) alone;
** or
**
** (b) combination of their Contribution(s) with the work of authorship to which
** such Contribution(s) was added by such copyright holder or contributor, if,
** at the time the Contribution is added, such addition causes such combination
** to be necessarily infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any copyright
** holder or contributor is granted under this license, whether expressly, by
** implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
** AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
** IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
** ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE
** LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
** DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
** SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
** CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
** OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
** USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/

#include <string.h>
#include <unistd.h>

#include <amxc/amxc.h>
#include <amxp/amxp.h>

#include "socket.h"
#include "chronyc.h"

#define ME "chronyc"

static void uti_ipnetworktohost(const IPAddr* src, IPAddr* dest) {
    dest->family = ntohs(src->family);
    dest->_pad = 0;

    switch(dest->family) {
    case IPADDR_INET4:
        dest->addr.in4 = ntohl(src->addr.in4);
        break;
    case IPADDR_INET6:
        memcpy(dest->addr.in6, src->addr.in6, sizeof(dest->addr.in6));
        break;
    case IPADDR_ID:
        dest->addr.id = ntohl(src->addr.id);
        break;
    default:
        dest->family = IPADDR_UNSPEC;
    }
}

static int submit_request(CMD_Request* request, CMD_Reply* reply) {
    int n = 0;
    int sock = chrony_def_socket();

    if(sock == -1) {
        SAH_TRACEZ_ERROR(ME, "Failed to create socket");
        return 0;
    }

    request->pkt_type = PKT_TYPE_CMD_REQUEST;
    request->res1 = 0;
    request->res2 = 0;
    request->pad1 = 0;
    request->pad2 = 0;
    request->sequence = 1;
    request->attempt = htons(1);
    request->version = PROTO_VERSION_NUMBER;

    n = send(sock, request, sizeof(*request), 0);
    when_false_trace(0 <= n, clean_up, ERROR, "Unable to send command to NTP daemon");

    n = wait_for_response(sock);
    when_false_trace(0 < n, clean_up, ERROR, "Select return: %s", (n == -1 ? "error" : "timeout"));

    n = recv(sock, reply, sizeof(*reply), 0);
    when_false_trace(0 < n, clean_up, ERROR, "Unable to talk with NTP daemon");

clean_up:
    close(sock);
    return 1;
}

static int request_reply(CMD_Request* request, CMD_Reply* reply, int requested_reply) {
    int status;

    if(submit_request(request, reply) == 0) {
        SAH_TRACEZ_ERROR(ME, "506 Cannot talk to daemon");
        return 0;
    }

    status = ntohs(reply->status);

    if(status != STT_SUCCESS) {
        switch(status) {
        case STT_ACCESSDENIED:
            SAH_TRACEZ_ERROR(ME, "209 Access denied");
            break;
        case STT_FAILED:
            SAH_TRACEZ_ERROR(ME, "500 Failure");
            break;
        case STT_UNAUTH:
            SAH_TRACEZ_ERROR(ME, "501 Not authorised");
            break;
        case STT_INVALID:
            SAH_TRACEZ_ERROR(ME, "502 Invalid command");
            break;
        case STT_BADPKTVERSION:
            SAH_TRACEZ_ERROR(ME, "517 Protocol version mismatch");
            break;
        case STT_BADPKTLENGTH:
            SAH_TRACEZ_ERROR(ME, "518 Packet length mismatch");
            break;
        default:
            SAH_TRACEZ_ERROR(ME, "520 Got unexpected error [%d] from daemon", status);
        }
        return 0;
    }

    if(ntohs(reply->reply) != requested_reply) {
        SAH_TRACEZ_ERROR(ME, "508 Bad reply from daemon");
        return 0;
    }

    return 1;
}

int chronyc_cmd_tracking(amxc_var_t* result) {
    CMD_Request request;
    CMD_Reply reply;

    if(result == NULL) {
        SAH_TRACEZ_ERROR(ME, "Invalid arg(s)");
        return 0;
    }

    memset(&reply, 0, sizeof(CMD_Reply));
    memset(&request, 0, sizeof(CMD_Request));
    request.command = htons(REQ_TRACKING);

    if(request_reply(&request, &reply, RPY_TRACKING) == 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to get TRACKING reply");
        return 0;
    }

    amxc_var_add_key(uint16_t, result, "leap_status", ntohs(reply.data.tracking.leap_status));

    return 1;
}

int chronyc_cmd_reload(void) {
    //FIXME: "reload sources" command should be sent to daemon using unix socket
    // but the current implementation of unix socket is not working.
    // instead a subprocess is used to send the command using chronyc
#if 0
    CMD_Reply reply;
    CMD_Request request;
    memset(&reply, 0, sizeof(CMD_Reply));
    memset(&request, 0, sizeof(CMD_Request));
    request.command = htons(REQ_RELOAD_SOURCES);

    return request_reply(&request, &reply, RPY_NULL);
#else
    int rv = -1;
    amxp_subproc_t* chronyc_subproc = NULL;
    rv = amxp_subproc_new(&chronyc_subproc);
    when_failed_trace(rv, exit, ERROR, "Failed to create the subprocess.");

    rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "reload", "sources", NULL);
    when_failed_trace(rv, exit, ERROR, "Failed to start or wait for the subprocess");

    rv = amxp_subproc_get_exitstatus(chronyc_subproc);
    SAH_TRACEZ_INFO(ME, "subprocess exit code [%d]", rv);
exit:
    amxp_subproc_delete(&chronyc_subproc);
    return (rv == 0) ? 1 : 0;
#endif
}

int chronyc_cmd_refresh(void) {
    int rv = -1;
    amxp_subproc_t* chronyc_subproc = NULL;

    rv = amxp_subproc_new(&chronyc_subproc);
    when_failed_trace(rv, exit, ERROR, "Failed to create the subprocess.");

    rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "refresh", NULL);
    when_failed_trace(rv, exit, ERROR, "Failed to start or wait for the subprocess");
    rv = amxp_subproc_get_exitstatus(chronyc_subproc);
    SAH_TRACEZ_INFO(ME, "subprocess exit code [%d]", rv);
exit:
    amxp_subproc_delete(&chronyc_subproc);

    return (rv == 0) ? 1 : 0;
}

int chronyc_cmd_reset(void) {
    int rv = -1;
    amxp_subproc_t* chronyc_subproc = NULL;

    rv = amxp_subproc_new(&chronyc_subproc);
    when_failed_trace(rv, exit, ERROR, "Failed to create the subprocess.");

    rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "reset", "sources", NULL);
    when_failed_trace(rv, exit, ERROR, "Failed to start or wait for the subprocess");
    rv = amxp_subproc_get_exitstatus(chronyc_subproc);
    SAH_TRACEZ_INFO(ME, "subprocess exit code [%d]", rv);
exit:
    amxp_subproc_delete(&chronyc_subproc);

    return (rv == 0) ? 1 : 0;
}

int chronyc_cmd_onoffline(bool onoff) {
    int rv = -1;
    amxp_subproc_t* chronyc_subproc = NULL;
    rv = amxp_subproc_new(&chronyc_subproc);
    when_failed_trace(rv, exit, ERROR, "Failed to create the subprocess.");

    if(onoff) {
        rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "online", NULL);
    } else {
        rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "offline", NULL);
        chronyc_cmd_reset();
    }

    when_failed_trace(rv, exit, ERROR, "Failed to start or wait for the subprocess");

    rv = amxp_subproc_get_exitstatus(chronyc_subproc);
    SAH_TRACEZ_INFO(ME, "subprocess exit code [%d]", rv);
exit:
    amxp_subproc_delete(&chronyc_subproc);
    return (rv == 0) ? 1 : 0;
}

int chronyc_cmd_sources(amxc_var_t* result) {
    CMD_Request request;
    CMD_Reply reply;
    uint32_t i, n_sources;
    IPAddr ip_addr;
    char name[256];

    if(result == NULL) {
        SAH_TRACEZ_ERROR(ME, "Invalid arg(s)");
        return 0;
    }

    memset(&reply, 0, sizeof(CMD_Reply));
    memset(&request, 0, sizeof(CMD_Request));
    request.command = htons(REQ_N_SOURCES);
    if(request_reply(&request, &reply, RPY_N_SOURCES) == 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to get N_SOURCES reply");
        return 0;
    }

    n_sources = ntohl(reply.data.n_sources.n_sources);

    for(i = 0; i < n_sources; i++) {
        unsigned long a, b, c, d, ip;
        const uint8_t* ip6;
        amxc_var_t* source = NULL;

        request.command = htons(REQ_SOURCE_DATA);
        request.data.source_data.index = htonl(i);
        if(request_reply(&request, &reply, RPY_SOURCE_DATA) == 0) {
            SAH_TRACEZ_ERROR(ME, "Failed to get SOURCE_DATA reply");
            return 0;
        }

        uti_ipnetworktohost(&reply.data.source_data.ip_addr, &ip_addr);

        if(ip_addr.family == IPADDR_INET4) {
            ip = ip_addr.addr.in4;
            a = (ip >> 24) & 0xff;
            b = (ip >> 16) & 0xff;
            c = (ip >> 8) & 0xff;
            d = (ip >> 0) & 0xff;
            snprintf(name, sizeof(name), "%lu.%lu.%lu.%lu", a, b, c, d);
        } else if(ip_addr.family == IPADDR_INET6) {
            ip6 = ip_addr.addr.in6;
            for(a = 0; a < 8; a++) {
                snprintf(name + a * 5, 40 - a * 5, "%04x:", (unsigned int) (ip6[2 * a] << 8 | ip6[2 * a + 1]));
            }
        } else {
            /* ignore */
            continue;
        }

        source = amxc_var_add(amxc_htable_t, result, NULL);
        amxc_var_add_key(cstring_t, source, "name", name);
        amxc_var_add_key(uint16_t, source, "timeout_counter", ntohs(reply.data.source_data.timeout_counter));
    }

    return 1;
}

int chronyc_cmd_add_source(const cstring_t hostname, uint32_t maxpoll, bool iburst) {
    int rv = -1;
    int retries = 0;
    amxc_string_t maxpoll_s;

    amxc_string_init(&maxpoll_s, 0);
    amxc_string_setf(&maxpoll_s, "%u", maxpoll);

    /* getaddrinfo() fails right after wan iface is up, so keep trying for a few
     * times */
    while(retries < 5) {
        amxp_subproc_t* chronyc_subproc = NULL;
        rv = amxp_subproc_new(&chronyc_subproc);
        when_failed_trace(rv, next, ERROR, "Failed to create the subprocess.");

        rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "add", "pool", hostname, "maxpoll", amxc_string_get(&maxpoll_s, 0), iburst ? "iburst" : NULL, NULL);
        when_failed_trace(rv, next, ERROR, "Failed to start or wait for the subprocess");

        rv = amxp_subproc_get_exitstatus(chronyc_subproc);
        SAH_TRACEZ_INFO(ME, "subprocess exit code [%d]", rv);
        if(rv == 0) {
            amxp_subproc_delete(&chronyc_subproc);
            break;
        }
next:
        retries += 1;
        amxp_subproc_delete(&chronyc_subproc);
        sleep(1);
    }

    amxc_string_clean(&maxpoll_s);
    return (rv == 0) ? 1 : 0;
}

int chronyc_cmd_makestep(uint32_t limit, const cstring_t thres) {
    int rv = -1;
    amxc_string_t limit_s;
    amxp_subproc_t* chronyc_subproc = NULL;

    amxc_string_init(&limit_s, 0);
    amxc_string_setf(&limit_s, "%u", limit);
    rv = amxp_subproc_new(&chronyc_subproc);
    when_failed_trace(rv, exit, ERROR, "Failed to create the subprocess.");

    rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "makestep", thres, amxc_string_get(&limit_s, 0), NULL);
    when_failed_trace(rv, exit, ERROR, "Failed to start or wait for the subprocess");

    rv = amxp_subproc_get_exitstatus(chronyc_subproc);
    SAH_TRACEZ_INFO(ME, "subprocess exit code [%d]", rv);
exit:
    amxp_subproc_delete(&chronyc_subproc);
    amxc_string_clean(&limit_s);

    return (rv == 0) ? 1 : 0;
}

int chronyc_cmd_allow(const cstring_t iface) {
    int rv = -1;
    amxp_subproc_t* chronyc_subproc = NULL;

    rv = amxp_subproc_new(&chronyc_subproc);
    when_failed_trace(rv, exit, ERROR, "Failed to create the subprocess.");

    rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "allow", iface, NULL);
    when_failed_trace(rv, exit, ERROR, "Failed to start or wait for the subprocess");

    rv = amxp_subproc_get_exitstatus(chronyc_subproc);
    SAH_TRACEZ_INFO(ME, "subprocess exit code [%d]", rv);
exit:
    amxp_subproc_delete(&chronyc_subproc);

    return (rv == 0) ? 1 : 0;
}

int chronyc_cmd_deny(void) {
    int rv = -1;
    amxp_subproc_t* chronyc_subproc = NULL;

    rv = amxp_subproc_new(&chronyc_subproc);
    when_failed_trace(rv, exit, ERROR, "Failed to create the subprocess.");

    rv = amxp_subproc_start_wait(chronyc_subproc, 1000, (char*) "chronyc", "deny", "all", NULL);
    when_failed_trace(rv, exit, ERROR, "Failed to start or wait for the subprocess");

    rv = amxp_subproc_get_exitstatus(chronyc_subproc);
    SAH_TRACEZ_INFO(ME, "subprocess exit code [%d]", rv);
exit:
    amxp_subproc_delete(&chronyc_subproc);

    return (rv == 0) ? 1 : 0;
}
