/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2022 SoftAtHome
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

#include <amxc/amxc.h>

#include "time-manager.h"
#include "server/dm_time-manager_server.h"
#include "server/time-manager_server.h"
#include "server/netmodel.h"
#include "time-manager_soc_utils.h"
#include "configuration/time_configuration.h"
#include "client/time-manager_client.h"
#include "utils.h"
#include "ntp_daemon/service.h"

static time_app_t* app = NULL;

void server_init(time_app_t* time_app) {
    if(NULL != time_app) {
        app = time_app;
        (void) time_server_init();
        time_netmodel_init();
    }
}

void server_cleanup(void) {
    if(NULL != app) {
        time_server_cleanup();
        app = NULL;
        time_netmodel_cleanup();
    }
}

void _server_added(UNUSED const char* const event_name,
                   const amxc_var_t* const event_data,
                   UNUSED void* const priv) {
    amxd_object_t* server_object = NULL;
    amxd_object_t* instance = NULL;
    server_object = amxd_dm_signal_get_object(time_get_dm(), event_data);
    when_null_trace(server_object, exit, ERROR, "Could not get template object");

    instance = amxd_object_get_instance(server_object, NULL, GET_UINT32(event_data, "index"));
    when_null_trace(instance, exit, ERROR, "Could not get the added instance");

    SAH_TRACEZ_INFO(ME, "Going to create server info");
    create_server_info(instance);

exit:
    return;
}

amxd_status_t _del_server(amxd_object_t* object,
                          amxd_param_t* param,
                          amxd_action_t reason,
                          const amxc_var_t* const args,
                          amxc_var_t* const retval,
                          void* priv) {
    amxd_object_t* time_object = NULL;
    if(object != NULL) {
        clear_server_info((server_info_t*) object->priv);
    }

    time_server_refresh(object);
    time_object = amxd_dm_findf(time_get_dm(), "Time.");
    when_null(time_object, exit);
    time_config_update(time_object);

exit:
    return amxd_action_object_destroy(object, param, reason, args, retval, priv);
}

void _server_interface_changed(UNUSED const char* const event_name,
                               const amxc_var_t* const event_data,
                               UNUSED void* const priv) {

    amxd_object_t* server_object = NULL;
    server_object = amxd_dm_signal_get_object(time_get_dm(), event_data);
    when_null(server_object, exit);
    update_server_info(server_object);
exit:
    return;
}

void _server_changed(UNUSED const char* const event_name,
                     const amxc_var_t* const event_data,
                     UNUSED void* const priv) {

    amxd_object_t* server_object = NULL;
    amxd_object_t* time_object = NULL;
    server_object = amxd_dm_signal_get_object(time_get_dm(), event_data);
    time_object = amxd_dm_findf(time_get_dm(), "Time.");
    when_null(server_object, exit);
    time_server_refresh(server_object);
    when_null(time_object, exit);
    time_config_update(time_object);
exit:
    return;
}


