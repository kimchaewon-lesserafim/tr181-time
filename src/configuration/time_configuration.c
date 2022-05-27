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
#include <stdlib.h>
#include <string.h>

#include <amxc/amxc.h>
#include <time-manager.h>

#include "utils.h"
#include "configuration/time_configuration.h"
#include "timezone.h"
#include "time-manager.h"
#include "time-manager_soc_utils.h"
#include "ntp_daemon/service.h"
#include "server/time_server.h"

static bool align_config_with_tr_181(amxd_object_t* time_object);

void time_config_init(void) {
    amxd_object_t* time_object = time_dm_get_object("Time");
    when_null(time_object, exit);
    align_config_with_tr_181(time_object);
    (void) write_ntp_config();
exit:
    return;
}

void time_config_cleanup(void) {
    return;
}

void time_config_set_enable(amxd_object_t* time_object) {
    when_null(time_object, exit);
    const char* module = time_get_config_ctrl(time_object);
    mod_time_config_execute_function("set-enable", module, time_object);

exit:
    return;
}

void time_config_server_set_enable(amxd_object_t* server_object, const char* module) {
    when_null(server_object, exit);
    mod_time_config_execute_function("set-server-enable", module, server_object);

exit:
    return;
}

bool config_timezone_set(amxd_object_t* time_object) {
    bool status = false;
    when_null(time_object, exit);
    const char* module = time_get_config_ctrl(time_object);
    when_failed(mod_time_config_execute_function("set-timezone", module, time_object), exit);
    status = true;
exit:
    return status;
}

bool time_config_update(amxd_object_t* time_object) {
    bool status = false;
    when_null(time_object, exit);
    const char* module = time_get_config_ctrl(time_object);
    status = (mod_time_config_execute_function("align-tr181-with-config", module, time_object) == amxd_status_ok);

    if(write_ntp_config() &&
       ntp_service_running()) {
        ntp_service_restart();
    }

exit:
    return status;
}

void time_config_server_config_update(void) {
    if(write_ntp_config() && ntp_service_running()) {
        ntp_service_restart();
    }
}

void time_config_tr_181_ntp_server_x_update(amxd_object_t* time_object) {
    when_null(time_object, exit);
    align_config_with_tr_181(time_object);
    if(write_ntp_config() && ntp_service_running()) {
        ntp_service_restart();
    }
exit:
    return;
}


static bool align_config_with_tr_181(amxd_object_t* time_object) {
    bool mismatched = true;
    const char* prefix = time_get_prefix();
    amxd_object_t* server_object = NULL;
    amxc_string_t server_path;
    amxc_string_init(&server_path, 0);
    when_null(time_object, exit);
    const char* module = time_get_config_ctrl(time_object);

    when_failed(amxc_string_appendf(&server_path, "%s%s", prefix, "TimeServer"), exit);
    server_object = amxd_object_get_child(time_object, amxc_string_get(&server_path, 0));

    set_timezone(time_object);
    when_failed(mod_time_config_execute_function("align-with-tr181", module, time_object), exit);

    when_null(server_object, exit);
    when_failed(mod_time_config_execute_function("set-server-enable", module, server_object), exit);

    mismatched = false;

exit:
    amxc_string_clean(&server_path);
    return mismatched;
}

bool write_ntp_config(void) {
    bool retval = false;
    amxc_var_t* data = NULL;
    amxd_object_t* time = time_dm_get_object("Time");
    amxd_object_t* server_object = NULL;
    amxc_string_t server_path;
    amxc_var_t interfaces_variant;
    amxc_llist_t* interfaces = NULL;
    amxc_string_init(&server_path, 0);
    amxc_var_init(&interfaces_variant);
    when_null(time, exit);
    const char* time_module = time_get_time_ctrl(time);
    const char* module = time_get_config_ctrl(time);
    const char* prefix = time_get_prefix();

    when_failed(amxc_string_appendf(&server_path, "%s%s", prefix, "TimeServer"), exit);
    server_object = amxd_object_get_child(time, amxc_string_get(&server_path, 0));
    interfaces = time_server_get_allowed_interfaces(server_object);

    amxc_var_set_type(&interfaces_variant, AMXC_VAR_ID_LIST);

    amxc_llist_for_each(iter, interfaces) {
        amxc_string_t* intf = amxc_llist_it_get_data(iter, amxc_string_t, it);
        if(NULL != intf) {
            const char* interface = amxc_string_get(intf, 0);
            amxc_var_add(cstring_t, &interfaces_variant, interface);
        }
    }

    data = time_build_dm_variant(time);

    amxc_var_add_key(amxc_llist_t, data, "interfaces", amxc_var_constcast(amxc_llist_t, &interfaces_variant));

    if(!strcmp(time_module, "mod-time-chrony")) {
        when_failed(mod_time_config_execute_custom_variant("write-chrony-config-file", module, data), failed);
        when_failed(mod_time_config_execute_custom_variant("apply-chrony-config", module, data), failed);
    } else {
        when_failed(mod_time_config_execute_custom_variant("write-ntpd-config-file", module, data), failed);
    }

    retval = true;

failed:
    amxc_llist_delete(&interfaces, amxc_string_list_it_free);

exit:
    amxc_string_clean(&server_path);
    amxc_var_delete(&data);
    amxc_var_clean(&interfaces_variant);
    return retval;
}

bool ntp_service_running(void) {
    bool retval = false;
    amxd_object_t* time = time_dm_get_object("Time");
    when_null(time, exit);
    const char* module = time_get_time_ctrl(time);

    when_failed(mod_time_ntp_execute_function("service-running", module, time), exit);
    retval = true;
exit:
    return retval;

}

void ntp_service_restart(void) {
    amxd_object_t* time = time_dm_get_object("Time");
    when_null(time, exit);
    const char* module = time_get_time_ctrl(time);
    const char* config_module = time_get_config_ctrl(time);

    if(!strcmp(module, "mod-time-chrony")) {
        mod_time_config_execute_function("apply-chrony-config", config_module, time);
    }

    mod_time_ntp_execute_function("service-restart", module, time);

exit:
    return;
}
