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
static void toggle_ntp_daemon_state(amxd_object_t* time_object);
static amxd_status_t update_dm_status_parameter(const char*);

void client_init(time_app_t* time_app) {
    if(NULL != time_app) {
        amxd_object_t* instance = amxd_dm_findf(time_get_dm(), "Time.");
        app = time_app;
        amxp_timer_new(&app->timer, check_ntp_sync_status_cb, instance);
        ntp_sync_state_register_timer(app->timer);
        if(NULL != instance) {
            update_time_config_enable(instance);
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

const char* update_ntp_status(amxd_object_t* time_object) {
    ntp_sync_state_t state = Disabled;
    bool changed = ntp_sync_state(&state, time_object);
    const char* status = sync_state_to_string(state);
    if(changed) {
        if(amxd_status_ok != update_dm_status_parameter(status)) {
            return NULL;
        }
    }
    return status;
}

static void check_ntp_sync_status_cb(UNUSED amxp_timer_t* const timer, void* data) {
    amxd_object_t* time_object = (amxd_object_t*) data;
    (void) update_ntp_status(time_object);
}

static void toggle_ntp_daemon_state(amxd_object_t* time_object) {
    uint32_t interval = ntp_sync_state_polling_interval();
    bool value = amxd_object_get_value(bool, time_object, "Enable", NULL);

    if(true == ntp_set_enable(time_object)) {
        if(true == value) {
            amxp_timer_set_interval(app->timer, interval);
            if(amxp_timer_get_state(app->timer) != amxp_timer_running) {
                amxp_timer_start(app->timer, interval);
            }
        } else {
            (void) amxp_timer_stop(app->timer);
        }
        (void) update_ntp_status(time_object);
    }
}

static amxd_status_t update_dm_status_parameter(const char* value) {
    amxd_status_t rc = amxd_status_unknown_error;
    amxd_trans_t transaction;
    amxd_object_t* time = amxd_dm_get_object(time_get_dm(), "Time");
    when_null(time, exit);
    when_str_empty(value, exit);

    amxd_trans_init(&transaction);
    amxd_trans_set_attr(&transaction, amxd_tattr_change_ro, true);
    amxd_trans_select_object(&transaction, time);
    amxd_trans_set_value(cstring_t, &transaction, "Status", value);

    rc = amxd_trans_apply(&transaction, time_get_dm());
    amxd_trans_clean(&transaction);

exit:
    return rc;
}

void update_time_config_enable(amxd_object_t* time_instance) {
    time_config_set_enable(time_instance);
    toggle_ntp_daemon_state(time_instance);
}

