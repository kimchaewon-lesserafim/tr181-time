/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2021 SoftAtHome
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
#include <debug/sahtrace.h>
#include "uci.h"

#include <amxp/amxp.h>
#include <amxd/amxd_types.h>
#include <amxb/amxb.h>
#include <stdio.h>
#include <stdlib.h>
#include <debug/sahtrace.h>
#include "mod_time_chrony.h"
#include "mod_time_uci.h"
#include "chrony.h"
#include "service.h"
#include "utils.h"

static int set_enable(UNUSED const char* function_name,
                      amxc_var_t* args,
                      amxc_var_t* ret) {

    int retval = 0;
    bool enable = GETP_BOOL(args, "Time.enable");

    if(enable != uci_enable_get(false, ret)) {
        retval = uci_enable_set(false, enable, ret);
    }
    return retval;
}

static int set_server_enable(UNUSED const char* function_name,
                             amxc_var_t* args,
                             amxc_var_t* ret) {
    int retval = 0;
    when_null(args, exit);
    bool enable = false;
    uint32_t servers = GETP_UINT32(args, "Time.servers");
    char* server_enable_path = NULL;
    uint32_t id = 0;

    for(uint32_t i = 0; i < servers; i++) {
        id = i + 1;
        server_enable_path = get_server_parameter_path("enable", id);
        if(GETP_BOOL(args, server_enable_path)) {
            enable = true;
        }
        free(server_enable_path);
    }

    if(enable != uci_enable_get(true, ret)) {
        retval = uci_enable_set(true, enable, ret);
    }

exit:
    return retval;
}


static int set_timezone(UNUSED const char* function_name,
                        amxc_var_t* args,
                        amxc_var_t* ret) {
    int retval = -1;
    when_null(args, exit);
    const char* timezone = GETP_CHAR(args, "Time.timezone");
    when_str_empty(timezone, exit);

    retval = uci_timezone_set(timezone, ret);

exit:
    return retval;
}

static int align_with_tr181(UNUSED const char* function_name,
                            amxc_var_t* args,
                            amxc_var_t* ret) {
    int retval = -1;
    when_null(args, exit);
    bool enable = GETP_BOOL(args, "Time.enable");
    bool client_enable = false;
    const char* timezone = GETP_CHAR(args, "Time.timezone");
    uint32_t clients = GETP_UINT32(args, "Time.clients");
    uint32_t id = 0;
    char* client_servers = NULL;
    char* client_enable_path = NULL;
    amxc_string_t servers;
    amxc_var_t* server;
    amxc_string_init(&servers, 0);
    amxc_var_new(&server);
    amxc_llist_t* servers_list = NULL;
    amxc_llist_new(&servers_list);

    amxc_string_appendf(&servers, " ");

    for(uint32_t i = 0; i < clients; i++) {
        id = i + 1;
        client_servers = get_client_parameter_path("servers", id);
        client_enable_path = get_client_parameter_path("enable", id);
        client_enable = GETP_BOOL(args, client_enable_path);
        if(client_enable) {
            amxc_llist_t* tmp = amxc_var_dyncast(amxc_llist_t, GETP_ARG(args, client_servers));
            amxc_llist_move(servers_list, tmp);
            amxc_llist_delete(&tmp, amxc_string_list_it_free);
        }
        free(client_servers);
        free(client_enable_path);
    }

    uci_timezone_set(timezone, ret);
    if(enable != uci_enable_get(false, ret)) {
        uci_enable_set(false, enable, ret);
    }
    amxc_llist_for_each(iter, servers_list) {
        server = amxc_llist_it_get_data(iter, amxc_var_t, lit);
        amxc_string_appendf(&servers, "%s ", GETP_CHAR(server, NULL));
    }
    retval = uci_servers_set(&servers, ret);
    amxc_string_clean(&servers);
    amxc_var_delete(&server);
    amxc_llist_delete(&servers_list, variant_list_it_free);
exit:
    return retval;

}

static int write_chrony_config(UNUSED const char* function_name,
                               amxc_var_t* args,
                               amxc_var_t* ret) {
    int retval = -1;
    when_null(args, exit);
    retval = uci_write_chrony_config(args, ret);
exit:
    return retval;
}

static int apply_chrony_config(UNUSED const char* function_name,
                               UNUSED amxc_var_t* args,
                               UNUSED amxc_var_t* ret) {
    return uci_apply_chorny_config();
}

static int service_start(UNUSED const char* function_name,
                         UNUSED amxc_var_t* args,
                         UNUSED amxc_var_t* ret) {
    return start_chrony() ? 0 : -1;
}

static int service_restart(UNUSED const char* function_name,
                           UNUSED amxc_var_t* args,
                           UNUSED amxc_var_t* ret) {
    return ntp_daemon_service_restart() ? 0 : -1;
}

static int service_terminate(UNUSED const char* function_name,
                             UNUSED amxc_var_t* args,
                             UNUSED amxc_var_t* ret) {
    ntp_daemon_service_terminate();
    return 0;
}

static int service_state(UNUSED const char* function_name,
                         UNUSED amxc_var_t* args,
                         UNUSED amxc_var_t* ret) {
    return get_sync_state();
}

static int daemon_init(UNUSED const char* function_name,
                       UNUSED amxc_var_t* args,
                       UNUSED amxc_var_t* ret) {
    return chrony_init();
}
static int service_running(UNUSED const char* function_name,
                           UNUSED amxc_var_t* args,
                           UNUSED amxc_var_t* ret) {
    return ntp_daemon_service_running() ? 0 : -1;
}


static AMXM_CONSTRUCTOR chrony_uci_module_start(void) {
    amxm_shared_object_t* so = amxm_so_get_current();
    amxm_module_t* mod = NULL;

    amxm_module_register(&mod, so, MOD_TIME_CTRL);
    amxm_module_add_function(mod, "set-enable", set_enable);
    amxm_module_add_function(mod, "set-server-enable", set_server_enable);
    amxm_module_add_function(mod, "set-timezone", set_timezone);
    amxm_module_add_function(mod, "align-with-tr181", align_with_tr181);
    amxm_module_add_function(mod, "write-ntp-config-file", write_chrony_config);
    amxm_module_add_function(mod, "apply-ntp-config", apply_chrony_config);
    amxm_module_add_function(mod, "init-daemon", daemon_init);
    amxm_module_add_function(mod, "service-running", service_running);
    amxm_module_add_function(mod, "service-restart", service_restart);
    amxm_module_add_function(mod, "service-start", service_start);
    amxm_module_add_function(mod, "service-terminate", service_terminate);
    amxm_module_add_function(mod, "service-state", service_state);

    return 0;
}

static AMXM_DESTRUCTOR chrony_uci_module_stop(void) {
    return 0;
}
