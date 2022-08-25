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
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include <amxc/amxc.h>
#include <amxp/amxp.h>
#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_object_event.h>
#include <amxd/amxd_transaction.h>
#include <amxd/amxd_action.h>

#include "time-manager.h"
#include "client/ntp_object.h"
#include "configuration/time_configuration.h"
#include "ntp_daemon/service.h"
#include "server/time_server.h"
#include "server/time_server_interface.h"
#include "server/firewall.h"
#include "server/netmodel.h"
#include "utils.h"
#include "netmodel/common_api.h"

const char* time_server_intf_status_string[] = {
    "Disabled",
    "Enabled",
    "Error"
};

const char* time_server_intf_status_to_string(time_server_intf_status_t status) {
    return Interface_Disabled <= status && Interface_Error >= status ? time_server_intf_status_string[status] : "Unsupported";
}

static time_server_intf_status_t time_server_intf_current_status(amxd_object_t* intf);

time_server_intf_status_t time_server_intf_status_from_string(const char* status_str) {
    time_server_intf_status_t status = Interface_Disabled;
    if(NULL != status_str) {
        for(int i = Interface_Disabled; i <= Interface_Error; ++i) {
            if(strcmp(status_str, time_server_intf_status_string[i]) == 0) {
                status = (time_server_intf_status_t) i;
                break;
            }
        }
    }
    return status;
}

amxd_status_t time_server_intf_refresh(amxd_object_t* intf) {
    amxd_status_t ret = amxd_status_parameter_not_found;
    const time_server_intf_status_t current_status = time_server_intf_current_status(intf);
    time_server_intf_status_t status = Interface_Error;
    intf_info_t* info = NULL;
    bool is_enabled = false;


    amxd_object_t* temp = NULL;
    amxd_object_t* server_object = NULL;
    amxd_object_t* time_object = NULL;
    amxd_object_t* interfaces = NULL;

    temp = amxd_object_get_parent(intf);
    server_object = amxd_object_get_parent(temp);
    time_object = amxd_object_get_parent(server_object);

    when_null(intf, exit);
    when_null(temp, exit);
    when_null(server_object, exit);
    when_null(time_object, exit);

    interfaces = amxd_object_get_child(server_object, "Intf");

    is_enabled = amxd_object_get_value(bool, intf, "Enable", NULL);

    if((false == ntp_get_enable(time_object)) || (false == is_enabled) || (false == time_server_is_enable(server_object))) {
        status = Interface_Disabled;
    } else {
        info = (intf_info_t*) intf->priv;
        if(NULL == info) {
            status = Interface_Error;
        } else {
            status = (get_state_intf(info) ? Interface_Enabled : Interface_Error);
        }
    }

    if(current_status != status) {
        firewall_close_ntp_port();
        amxd_object_for_all(interfaces, "[Enable == true].", firewall_open_ntp_port, NULL);
        ret = update_dm_time_server_intf_status_parameter(intf, status);
        when_failed_trace(ret, exit, ERROR, "Failed to apply a transaction to time_server_intf");
    }

    if(write_ntp_config() &&
       ntp_service_running()) {
        ntp_service_restart();
    }

    ret = amxd_status_ok;

exit:
    return ret;
}

amxd_status_t update_dm_time_server_intf_status_parameter(amxd_object_t* intf, time_server_intf_status_t status) {
    amxd_trans_t transaction;
    amxd_status_t rc = amxd_status_unknown_error;

    when_null(intf, exit);

    amxd_trans_init(&transaction);
    amxd_trans_set_attr(&transaction, amxd_tattr_change_ro, true);
    amxd_trans_select_object(&transaction, intf);
    amxd_trans_set_value(cstring_t, &transaction, "Status", time_server_intf_status_to_string(status));

    rc = amxd_trans_apply(&transaction, time_get_dm());
    amxd_trans_clean(&transaction);

exit:
    return rc;
}

bool time_server_intf_enabled(amxd_object_t* intf) {
    bool rc = false;

    when_null(intf, exit);
    rc = Interface_Enabled == time_server_intf_current_status(intf);

exit:
    return rc;
}

char* time_server_intf_value(amxd_object_t* intf) {
    char* interface = NULL;
    intf_info_t* info = NULL;
    when_null(intf, exit);
    info = (intf_info_t*) intf->priv;
    when_null(info, exit);
    when_str_empty(info->intf_interface, exit);

    interface = strdup(info->intf_interface);
exit:
    return interface;
}


static time_server_intf_status_t time_server_intf_current_status(amxd_object_t* intf) {
    time_server_intf_status_t status = Interface_Error;
    char* status_str = NULL;
    status_str = amxd_object_get_value(cstring_t, intf, "Status", NULL);
    when_null(status_str, exit);
    status = time_server_intf_status_from_string(status_str);

exit:
    free(status_str);
    return status;
}
