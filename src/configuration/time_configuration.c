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
#include "configuration/tr_181.h"
#include "configuration/uci.h"
#include "ntp_daemon/configuration.h"
#include "ntp_daemon/service.h"
#include "timezone.h"

static int tr_181_ntp_server_to_uci_mapping(tr_181_config_item_t);
static bool align_uci_with_tr_181(tr_181_config_item_t, const char*);
static void align_tr_181_with_uci(uci_config_item_t);
static amxd_status_t dm_update_item(tr_181_config_item_t item, amxc_var_t* value);
static void align_uci_with_odl(void);

void time_config_init(void) {
    tr_181_init();
    uci_time_config_init();
    align_uci_with_odl();
    (void) ntp_daemon_write_config_file();
}

void time_config_cleanup(void) {
    tr_181_cleanup();
    uci_time_config_cleanup();
}

void time_config_set_enable(bool value) {
    if(uci_get_enable() != value) {
        (void) uci_set_enable(value);
    }
}

bool time_config_uci_update(const char* param, const char* value) {
    bool status = false;
    uci_config_item_t item = System_ntp_undefined;

    when_null(param, exit);
    when_null(value, exit);
    item = uci_config_item_from_string(param);
    when_false_trace(System_ntp_undefined != item, exit, ERROR, "Incorrect UCI parameter %s", param);

    status = true;
    if(uci_update_parameter(item, value)) {
        align_tr_181_with_uci(item);
        if((System_ntp_server == item) &&
           ntp_daemon_write_config_file() &&
           ntp_daemon_service_running()) {
            ntp_daemon_service_restart();
        }
    }

exit:
    return status;
}

void time_config_server_config_update(void) {
    if(ntp_daemon_write_config_file() && ntp_daemon_service_running()) {
        ntp_daemon_service_restart();
    }
}

void time_config_tr_181_ntp_server_x_update(const char* param, const char* value) {
    tr_181_config_item_t item = tr_181_from_string(param);
    if((Tr_181_NTPServer1 <= item) && (Tr_181_NTPServer5 >= item)) {
        (void) align_uci_with_tr_181(item, value);
        if(ntp_daemon_write_config_file() && ntp_daemon_service_running()) {
            ntp_daemon_service_restart();
        }
    }
}


static bool align_uci_with_tr_181(tr_181_config_item_t item, const char* value) {
    int server_item_index = tr_181_ntp_server_to_uci_mapping(item);
    bool mismatched = uci_set_server_item(server_item_index, value);

    return mismatched;
}

static void align_tr_181_with_uci(uci_config_item_t item) {
    amxc_var_t dm_value;
    amxc_var_init(&dm_value);

    if(System_ntp_enabled == item) {
        bool uci_enable = uci_get_enable();
        if(tr_181_get_enable() != uci_enable) {
            amxc_var_set(bool, &dm_value, uci_enable);
            dm_update_item(Tr_181_Enable, &dm_value);
        }
    } else if(System_ntp_server == item) {
        for(int i = Tr_181_NTPServer1; i < Tr_181_Undefined; ++i) {
            const char* value = uci_get_server_item(tr_181_ntp_server_to_uci_mapping((tr_181_config_item_t) i));
            if(NULL == value) {
                continue;
            }
            if(tr_181_ntp_param_mismatch((tr_181_config_item_t) i, value)) {
                amxc_var_set(cstring_t, &dm_value, value);
                dm_update_item((tr_181_config_item_t) i, &dm_value);
            }
        }
    }
    amxc_var_clean(&dm_value);
}

static int tr_181_ntp_server_to_uci_mapping(tr_181_config_item_t item) {
    return item - (int) Tr_181_NTPServer1;
}

static amxd_status_t dm_update_item(tr_181_config_item_t item, amxc_var_t* value) {
    const char* dm_item = tr_181_to_string(item);
    uint32_t type = amxc_var_type_of(value);
    amxd_trans_t transaction;
    amxd_status_t rc = amxd_status_unknown_error;
    amxd_object_t* time = amxd_dm_get_object(time_get_dm(), "Time");

    amxd_trans_init(&transaction);

    when_false((Tr_181_Undefined != item), exit);
    when_null(time, exit);
    amxd_trans_set_attr(&transaction, amxd_tattr_change_pub, true);
    amxd_trans_select_object(&transaction, time);
    if(AMXC_VAR_ID_BOOL == type) {
        amxd_trans_set_value(bool, &transaction, dm_item, amxc_var_dyncast(bool, value));
    } else if(AMXC_VAR_ID_CSTRING == type) {
        const char* value_str = amxc_var_constcast(cstring_t, value);
        when_null(value_str, exit);
        amxd_trans_set_value(cstring_t, &transaction, dm_item, value_str);
    }

    rc = amxd_trans_apply(&transaction, time_get_dm());
exit:
    amxd_trans_clean(&transaction);
    return rc;
}

static void align_uci_with_odl(void) {
    bool status = tr_181_get_enable();
    char* tz = tr_181_get_local_timezone();

    time_config_set_enable(status);
    for(int i = (int) Tr_181_NTPServer1; i < (int) Tr_181_Undefined; ++i) {
        char* pool_item = tr_181_get_ntp_pool_item((tr_181_config_item_t) i);
        (void) align_uci_with_tr_181((tr_181_config_item_t) i, pool_item);
        free(pool_item);
    }
    set_timezone(tz);
    free(tz);
}
