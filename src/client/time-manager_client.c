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
#include <string.h>
#include <stdlib.h>

#include <amxc/amxc.h>
#include <stdio.h>

#include "time-manager.h"
#include "timezone.h"
#include "client/time-manager_client.h"
#include "client/ntp_object.h"
#include "configuration/time_configuration.h"

#include "server/time_server.h"

static time_app_t* app = NULL;

static void check_ntp_sync_status_cb(amxp_timer_t* const timer, void* data);
static void toggle_ntp_daemon_state(bool);
static void update_time_config_enable(bool enable);
static amxd_status_t update_dm_status_parameter(const char*);

void client_init(time_app_t* time_app) {

    if(NULL != time_app) {
        amxd_object_t* instance = amxd_dm_findf(time_get_dm(), "Time.");
        app = time_app;
        amxp_timer_new(&app->timer, check_ntp_sync_status_cb, NULL);
        ntp_sync_state_register_timer(app->timer);
        if(NULL != instance) {
            bool enable = amxd_object_get_value(bool, instance, "Enable", NULL);
            update_time_config_enable(enable);
        }
    }
}

void client_cleanup(void) {
    if(NULL != app) {
        ntp_sync_state_register_timer(NULL);
        amxp_timer_delete(&app->timer);
        app = NULL;
    }
}

void _ntp_toggle(UNUSED const char* const event_name,
                 const amxc_var_t* const event_data,
                 UNUSED void* const priv) {
    bool enable = GETP_BOOL(event_data, "parameters.Enable.to");
    update_time_config_enable(enable);
    if(time_server_refresh() != amxd_status_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to update all the time server interfaces");
    } else {
        SAH_TRACEZ_INFO(ME, "Successfully updated all the time server interfaces");
    }
}

void _update_local_timezone(UNUSED const char* const event_name,
                            const amxc_var_t* const event_data,
                            UNUSED void* const priv) {
    const char* tz = GETP_CHAR(event_data, "parameters.LocalTimeZone.to");
    (void) set_timezone(tz);
}


void _ntp_server_changed(UNUSED const char* const event_name,
                         UNUSED const amxc_var_t* const event_data,
                         UNUSED void* const priv) {
    amxc_var_t* parameters = amxc_var_get_path(event_data, "parameters", AMXC_VAR_FLAG_DEFAULT);
    if(NULL != parameters) {
        const amxc_htable_t* param_table = amxc_var_constcast(amxc_htable_t, parameters);
        when_null(param_table, exit);
        amxc_htable_for_each(it, param_table) {
            const char* key = amxc_htable_it_get_key(it);
            amxc_var_t* changed_to = NULL;
            amxc_var_t* server = amxc_htable_it_get_data(it, amxc_var_t, hit);
            when_null(server, exit);

            changed_to = amxc_var_get_path(server, "to", AMXC_VAR_FLAG_DEFAULT);
            when_null(changed_to, exit);

            (void) time_config_tr_181_ntp_server_x_update(key, amxc_var_constcast(cstring_t, changed_to));
        }
    }

exit:
    return;
}

amxd_status_t _update_status(UNUSED amxd_object_t* object,
                             UNUSED amxd_function_t* func,
                             UNUSED amxc_var_t* args,
                             amxc_var_t* ret) {
    amxd_status_t rc = amxd_status_ok;

    const char* status = update_ntp_status();
    if(NULL != status) {
        amxc_var_set(cstring_t, ret, status);
    } else {
        rc = amxd_status_unknown_error;
    }
    return rc;
}

amxd_status_t _update_uci(UNUSED amxd_object_t* object,
                          UNUSED amxd_function_t* func,
                          amxc_var_t* args,
                          UNUSED amxc_var_t* ret) {
    amxc_var_t* param = GET_ARG(args, "param");
    amxc_var_t* value = GET_ARG(args, "value");
    char* param_txt = amxc_var_dyncast(cstring_t, param);
    char* value_txt = amxc_var_dyncast(cstring_t, value);
    amxd_status_t status = (time_config_uci_update(param_txt, value_txt)) ? amxd_status_ok : amxd_status_unknown_error;
    free(param_txt);
    free(value_txt);
    return status;
}

amxd_status_t _LocalTimeZone_check_local_timezone(UNUSED amxd_object_t* object,
                                                  amxd_param_t* param,
                                                  UNUSED amxd_action_t reason,
                                                  const amxc_var_t* const args,
                                                  UNUSED amxc_var_t* const retval,
                                                  UNUSED void* priv) {
    amxd_status_t status = amxd_status_invalid_value;

    const char* current_value = amxc_var_constcast(cstring_t, &param->value);
    char* new_value = amxc_var_dyncast(cstring_t, args);

    when_null(current_value, exit);
    when_null(new_value, exit);

    if((0 == strcmp(current_value, new_value)) || is_posix_timezone(new_value)) {
        status = amxd_status_ok;
    }

exit:
    free(new_value);
    return status;
}

amxd_status_t _read_current_local_time(UNUSED amxd_object_t* object,
                                       amxd_param_t* param,
                                       UNUSED amxd_action_t reason,
                                       UNUSED const amxc_var_t* const args,
                                       UNUSED amxc_var_t* const retval,
                                       UNUSED void* priv) {
    amxc_ts_t now;
    amxc_ts_now(&now);
    amxc_ts_to_local(&now);

    amxc_var_set(amxc_ts_t, &param->value, &now);
    return amxd_action_param_read(object,
                                  param,
                                  reason,
                                  args,
                                  retval,
                                  priv);
}


const char* update_ntp_status(void) {
    ntp_sync_state_t state = Disabled;
    bool changed = ntp_sync_state(&state);
    const char* status = sync_state_to_string(state);
    if(changed) {
        if(amxd_status_ok != update_dm_status_parameter(status)) {
            return NULL;
        }
    }
    return status;
}

static void check_ntp_sync_status_cb(UNUSED amxp_timer_t* const timer, UNUSED void* data) {
    (void) update_ntp_status();
}

static void toggle_ntp_daemon_state(bool value) {
    uint32_t interval = ntp_sync_state_polling_interval();

    if(true == ntp_set_enable(value)) {
        if(true == value) {
            amxp_timer_set_interval(app->timer, interval);
            if(amxp_timer_get_state(app->timer) != amxp_timer_running) {
                amxp_timer_start(app->timer, interval);
            }
        } else {
            (void) amxp_timer_stop(app->timer);
        }
        (void) update_ntp_status();
    }
}

static amxd_status_t update_dm_status_parameter(const char* value) {
    amxd_trans_t transaction;
    amxd_status_t rc = amxd_status_unknown_error;
    amxd_object_t* time = amxd_dm_get_object(time_get_dm(), "Time");

    when_null(time, exit);

    amxd_trans_init(&transaction);
    amxd_trans_set_attr(&transaction, amxd_tattr_change_ro, true);
    amxd_trans_select_object(&transaction, time);
    amxd_trans_set_value(cstring_t, &transaction, "Status", value);

    rc = amxd_trans_apply(&transaction, time_get_dm());
    amxd_trans_clean(&transaction);

exit:
    return rc;
}

static void update_time_config_enable(bool enable) {
    time_config_set_enable(enable);
    toggle_ntp_daemon_state(enable);
}

