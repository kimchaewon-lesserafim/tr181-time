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

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>

#include <sys/wait.h>
#include <sys/types.h>

#include "utils.h"
#include "ntp_daemon/service.h"

typedef struct {
    pid_t service_pid;
    const char* name;
    pthread_t work_thread;
} chronyd_service_t;

static chronyd_service_t chronyd = {
    .service_pid = -1,
    .name = "/usr/sbin/chronyd",
    .work_thread = 0
};

static pthread_mutex_t guard;

static void* spawner(void*);

static pid_t get_pid(void);

static void set_pid(pid_t);

bool ntp_daemon_service_running(void) {
    return (-1 != get_pid());
}

bool ntp_daemon_service_start(void) {
    return (0 == pthread_create(&chronyd.work_thread, NULL, spawner, NULL));
}

void ntp_daemon_service_terminate(void) {
    pid_t pid = get_pid();
    printf("Terminate chronyd [PID=%d]\n", pid);
    if(-1 != pid) {
        kill(pid, SIGKILL);
    }
    (void) pthread_join(chronyd.work_thread, NULL);

}

void ntp_daemon_service_restart(void) {
    ntp_daemon_service_terminate();
    (void) ntp_daemon_service_start();
}

static void* spawner(UNUSED void* param) {
    pid_t pid = fork();
    if(-1 == pid) {
        fprintf(stderr, "Error! Fork failed\n");
    } else if(pid > 0) {
        int status;
        set_pid(pid);
        waitpid(pid, &status, 0);
        set_pid(-1);
    } else {
        char* args[] = {(char*) "chronyd",
            (char*) "-n",
            (char*) "-f",
            (char*) "/var/etc/chrony.conf",
            (char*) NULL};
        execv(chronyd.name, args);
        _exit(EXIT_FAILURE);
    }
    return NULL;
}

static pid_t get_pid(void) {
    pid_t pid = -1;
    pthread_mutex_lock(&guard);
    pid = chronyd.service_pid;
    pthread_mutex_unlock(&guard);
    return pid;
}

static void set_pid(pid_t pid) {
    pthread_mutex_lock(&guard);
    chronyd.service_pid = pid;
    pthread_mutex_unlock(&guard);
}