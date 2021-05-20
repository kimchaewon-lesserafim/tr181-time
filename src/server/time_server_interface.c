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

#include <amxc/amxc.h>
#include <amxp/amxp.h>
#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_object_event.h>
#include <amxd/amxd_transaction.h>
#include <amxd/amxd_action.h>

#include "time-manager.h"
#include "server/time_server_interface.h"
#include "interface/interface_monitor.h"
#include "utils.h"

const char* time_server_intf_status_string[] = {
    "Disabled",
    "Enabled",
    "Error"
};

static void time_server_intf_update_status(time_server_intf_t* intf);

const char* time_server_intf_status_to_string(time_server_intf_status_t status) {
    return Interface_Disabled <= status && Interface_Error >= status ? time_server_intf_status_string[status] : "Unsupported";
}

time_server_intf_status_t time_server_intf_status_from_string(const char* status_str) {
    time_server_intf_status_t status = Interface_Disabled;
    if(NULL != status_str) {
        for(int i = Interface_Disabled; i < Interface_Error; ++i) {
            if(strcmp(status_str, time_server_intf_status_string[i]) == 0) {
                status = (time_server_intf_status_t) i;
                break;
            }
        }
    }
    return status;
}

bool time_server_intf_init(time_server_intf_t* intf, const char* name) {
    bool rc = false;
    when_null(intf, exit);

    intf->enabled = false;
    intf->status = Interface_Disabled;

    rc = (0 == amxc_string_init(&intf->interface, 0));
    when_failed(rc, exit);
    if(NULL != name) {
        rc = (0 < amxc_string_set(&intf->interface, name));
    }

exit:
    return rc;
}

void time_server_intf_cleanup(time_server_intf_t* intf) {
    if(NULL != intf) {
        amxc_string_clean(&intf->interface);
    }
}

bool time_server_intf_set_enable(time_server_intf_t* intf, const bool value) {
    bool changed = false;

    when_null(intf, exit);
    if(value != intf->enabled) {
        intf->enabled = value;
        time_server_intf_update_status(intf);
        changed = true;
    }
exit:
    return changed;
}

bool time_server_intf_update(time_server_intf_t* intf, const char* value) {
    bool changed = false;
    if(NULL != intf) {
        when_null(value, exit);

        const char* current = amxc_string_get(&intf->interface, 0);

        if((NULL == current) || (0 != strcmp(value, current))) {
            amxc_string_set(&intf->interface, value);
            time_server_intf_update_status(intf);
            changed = true;
        }
    }
exit:
    return changed;
}


bool time_server_intf_is_error(time_server_intf_t* intf) {
    return NULL != intf ? Interface_Error == intf->status : true;
}

amxd_status_t update_dm_time_server_intf_status_parameter(time_server_intf_t* intf, const char* index) {
    amxd_trans_t transaction;
    amxd_status_t rc = amxd_status_unknown_error;
    const char* prefix = time_get_prefix();

    amxd_object_t* interface = NULL;

    when_null(intf, exit);
    when_null(index, exit);
    when_null(prefix, exit);

    interface = amxd_dm_findf(time_get_dm(), "Time.%sTimeServer.Intf.%s", prefix, index);
    when_null(interface, exit);

    amxd_trans_init(&transaction);
    amxd_trans_set_attr(&transaction, amxd_tattr_change_ro, true);
    amxd_trans_select_object(&transaction, interface);
    amxd_trans_set_value(cstring_t, &transaction, "Status", time_server_intf_status_to_string(intf->status));

    rc = amxd_trans_apply(&transaction, time_get_dm());
    amxd_trans_clean(&transaction);

exit:

    return rc;
}

bool time_server_intf_refresh(time_server_intf_t* intf) {
    bool rc = false;

    when_null(intf, exit);

    if(intf->enabled) {
        const time_server_intf_status_t current = intf->status;
        time_server_intf_update_status(intf);
        if(current != intf->status) {
            rc = true;
        }
    }
exit:
    return rc;
}


static void time_server_intf_update_status(time_server_intf_t* intf) {
    if(NULL != intf) {
        if(false == intf->enabled) {
            intf->status = Interface_Disabled;
        } else {
            if(amxc_string_is_empty(&intf->interface) ||
               (Interface_Up != interface_monitor_get_state(amxc_string_get(&intf->interface, 0)))) {
                intf->status = Interface_Error;
            } else {
                intf->status = Interface_Enabled;
            }

        }
    }
}

