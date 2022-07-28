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
#include <stdio.h>
#include <stdlib.h>
#include <amxc/amxc.h>
#include <amxp/amxp_signal.h>
#include <amxd/amxd_action.h>
#include "client/dm_time-manager_client.h"
#include "client/time-manager_client.h"
#include "server/time_server.h"
#include "timezone.h"
#include "configuration/time_configuration.h"
#include <amxd/amxd_action.h>
#include <time.h>

void _ntp_toggle(const char* const event_name UNUSED,
                 const amxc_var_t* const event_data,
                 UNUSED void* const priv) {
    const char* prefix = time_get_prefix();
    amxd_object_t* time_object = NULL;
    amxd_object_t* server_object = NULL;
    amxc_string_t server_path;

    amxc_string_init(&server_path, 128);
    time_object = amxd_dm_signal_get_object(time_get_dm(), event_data);
    when_null(time_object, exit);
    update_time_config_enable(time_object);

    when_failed(amxc_string_appendf(&server_path, "%s%s", prefix, "TimeServer"), exit);
    server_object = amxd_object_get_child(time_object, amxc_string_get(&server_path, 0));
    when_null(server_object, exit);

    if(time_server_refresh(server_object, time_object) != amxd_status_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to update all the time server interfaces");
    } else {
        SAH_TRACEZ_INFO(ME, "Successfully updated all the time server interfaces");
    }
exit:
    amxc_string_clean(&server_path);
    return;
}

void _update_local_timezone(UNUSED const char* const event_name,
                            const amxc_var_t* const event_data,
                            UNUSED void* const priv) {
    amxd_object_t* time_object = NULL;
    time_object = amxd_dm_signal_get_object(time_get_dm(), event_data);
    set_timezone(time_object);
}


void _ntp_server_changed(UNUSED const char* const event_name,
                         const amxc_var_t* const event_data,
                         UNUSED void* const priv) {
    amxd_object_t* time_object = amxd_dm_signal_get_object(time_get_dm(), event_data);
    when_null(time_object, exit);

    time_config_tr_181_ntp_server_x_update(time_object);

exit:
    return;
}

amxd_status_t _update_status(amxd_object_t* object,
                             UNUSED amxd_function_t* func,
                             UNUSED amxc_var_t* args,
                             UNUSED amxc_var_t* ret) {
    amxd_status_t rc = amxd_status_ok;

    const char* status = update_ntp_status(object);
    if(NULL != status) {
        amxc_var_set(cstring_t, ret, status);
    } else {
        rc = amxd_status_unknown_error;
    }
    return rc;
}

amxd_status_t _update_uci(amxd_object_t* object,
                          UNUSED amxd_function_t* func,
                          UNUSED amxc_var_t* args,
                          UNUSED amxc_var_t* ret) {
    return time_config_update(object) ? amxd_status_ok : amxd_status_unknown_error;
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
                                       UNUSED amxd_param_t* param,
                                       UNUSED amxd_action_t reason,
                                       UNUSED const amxc_var_t* const args,
                                       UNUSED amxc_var_t* const retval,
                                       UNUSED void* priv) {

    amxc_ts_t now;
    amxc_ts_now(&now);

    amxd_object_t* time_object = amxd_dm_findf(time_get_dm(), "Time.");
    when_null(time_object, exit);
    const char* timezone = amxc_var_constcast(cstring_t, amxd_object_get_param_value(time_object, "LocalTimeZone"));
    setenv("TZ", timezone, 1);
    tzset();

exit:
    amxc_ts_to_local(&now);

    amxc_var_set(amxc_ts_t, &param->value, &now);
    return amxd_action_param_read(object,
                                  param,
                                  reason,
                                  args,
                                  retval,
                                  priv);

}
