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

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "time-manager.h"
#include "client/time-manager_client.h"
#include "server/time-manager_server.h"
#include "client/ntp_object.h"
#include "configuration/time_configuration.h"
#include "configuration/tr_181.h"
#include "ntp_daemon/service.h"

static time_app_t app;


static void ntp_daemon_termination_event_handler(const char* const sig_name,
                                                 const amxc_var_t* const data,
                                                 void* const priv);

void _print_event(const char* const sig_name,
                  const amxc_var_t* const data,
                  UNUSED void* const priv) {
    printf("event received - %s\n", sig_name);
    if(data != NULL) {
        printf("Event data = \n");
        fflush(stdout);
        amxc_var_dump(data, STDOUT_FILENO);
    }
}

amxd_dm_t* PRIVATE time_get_dm(void) {
    return app.dm;
}

amxo_parser_t* PRIVATE time_get_parser(void) {
    return app.parser;
}

const char* PRIVATE time_get_prefix(void) {
    amxc_var_t* setting = amxo_parser_get_config(time_get_parser(), "prefix_");
    return amxc_var_constcast(cstring_t, setting);
}


int _time_main(int reason,
               amxd_dm_t* dm,
               amxo_parser_t* parser) {
    switch(reason) {
    case 0:                             // START
        printf("*************************************\n");
        printf("*          Time plugin started      *\n");
        printf("*************************************\n");
        app.dm = dm;
        app.parser = parser;
        ntp_init(ntp_daemon_termination_event_handler);
        time_config_init();
        client_init(&app);
        server_init(&app);
        printf("*************************************\n");
        break;
    case 1:                             // STOP
        printf("\n*************************************\n");
        client_cleanup();
        server_cleanup();
        time_config_cleanup();
        ntp_cleanup();
        if(ntp_daemon_service_running()) {
            ntp_daemon_service_terminate();
        }
        app.dm = NULL;
        app.parser = NULL;
        printf("*************************************\n");
        printf("*          Time plugin stopped      *\n");
        printf("*************************************\n");
        break;
    }

    return 0;
}


static void ntp_daemon_termination_event_handler(const char* const sig_name,
                                                 const amxc_var_t* const data,
                                                 UNUSED void* const priv) {
    int pid = amxc_var_dyncast(int64_t, amxc_var_get_key(data, "PID", AMXC_VAR_FLAG_DEFAULT));
    SAH_TRACEZ_ERROR(ME, "NTP Daemon terminated:[PID=%d, Signal=%s]", pid, sig_name);
    (void) update_ntp_status();
}
