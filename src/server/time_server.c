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
#include <amxd/amxd_object_expression.h>

#include "time-manager.h"
#include "client/ntp_object.h"
#include "server/time_server.h"
#include "server/time_server_interface.h"
#include "interface/interface_monitor.h"
#include "configuration/time_configuration.h"
#include "utils.h"
#include "server/firewall.h"

typedef struct {
    amxd_object_t* server;
} time_server_t;

static time_server_t instance;

const char* time_server_status_string[] = {
    "Disabled",
    "Enabled",
    "Error"
};

static bool time_server_is_enable(void);
static amxd_status_t update_dm_time_server_status_parameter(time_server_status_t status);
static void time_server_netlink_event(const char* const sig_name,
                                      const amxc_var_t* const data,
                                      void* const priv);


const char* time_server_status_to_string(time_server_status_t status) {
    return TimeServer_Disabled <= status && TimeServer_Error >= status ? time_server_status_string[status] : "Unsupported";
}

time_server_status_t time_server_status_from_string(const char* status_str) {
    time_server_status_t status = TimeServer_Disabled;
    if(NULL != status_str) {
        for(int i = TimeServer_Disabled; i <= TimeServer_Error; ++i) {
            if(strcmp(status_str, time_server_status_string[i]) == 0) {
                status = (time_server_status_t) i;
                break;
            }
        }
    }
    return status;
}

bool time_server_init(void) {
    bool rc = false;
    const char* prefix = time_get_prefix();
    when_null(prefix, exit);

    instance.server = amxd_dm_findf(time_get_dm(), "Time.%sTimeServer", prefix);
    when_null(instance.server, exit);

    rc = interface_monitor_init();
    when_false(rc, exit);

    rc = amxp_slot_connect(NULL, INTERFACE_UPDATE_SIGNAL, NULL, time_server_netlink_event, NULL);
    time_server_refresh();
exit:
    return rc;
}

void time_server_cleanup(void) {
    firewall_close_ntp_port();
    instance.server = NULL;
    amxp_slot_disconnect(NULL, INTERFACE_UPDATE_SIGNAL, time_server_netlink_event);
    interface_monitor_cleanup();
}


void time_server_enable_update(void) {
    time_server_update_status();
}

void time_server_add_interface(void) {
    if(time_server_is_enable()) {
        time_server_update_status();
    }
}

void time_server_remove_interface(void) {
    if(time_server_is_enable()) {
        time_server_update_status();
    }
}

void time_server_update_intf(amxd_object_t* intf) {
    (void) time_server_intf_refresh(intf);
}

amxc_llist_t* time_server_get_allowed_interfaces(void) {
    amxc_llist_t* intf_list = NULL;
    if(time_server_is_enable()) {
        amxc_llist_new(&intf_list);

        amxd_object_t* interfaces = amxd_object_get_child(instance.server, "Intf");
        if(NULL != interfaces) {
            amxc_llist_for_each(iter, &interfaces->instances) {
                amxd_object_t* interface = amxc_llist_it_get_data(iter, amxd_object_t, it);
                if(time_server_intf_enabled(interface)) {
                    char* intf = time_server_intf_value(interface);
                    if(NULL != intf) {
                        amxc_llist_add_string(intf_list, intf);
                        free(intf);
                    }
                }
            }
        }

    }
    return intf_list;
}

void time_server_refresh(void) {
    amxd_object_t* interfaces = amxd_object_get_child(instance.server, "Intf");
    if(NULL != interfaces) {
        amxc_llist_for_each(iter, &interfaces->instances) {
            amxd_object_t* interface = amxc_llist_it_get_data(iter, amxd_object_t, it);
            (void) time_server_intf_refresh(interface);
        }
    }
    time_server_update_status();
}

void time_server_update_status(void) {
    time_server_status_t status = TimeServer_Error;
    amxd_object_t* interfaces = amxd_object_get_child(instance.server, "Intf");
    char* current_status_str = amxd_object_get_value(cstring_t, instance.server, "Status", NULL);
    const time_server_status_t current_status = time_server_status_from_string(current_status_str);

    when_null(current_status_str, exit);
    if((false == ntp_get_enable()) || (false == time_server_is_enable())) {
        status = TimeServer_Disabled;
    } else {
        if((NULL != interfaces) && (0u != amxd_object_get_instance_count(interfaces))) {
            amxp_expr_t expression;
            amxp_expr_init(&expression, "Enable==true && Status==\"Error\"");
            if(!amxd_object_has_matching_instances(interfaces, &expression)) {
                status = TimeServer_Enabled;
            }
            amxp_expr_clean(&expression);
        }
    }
    if(current_status != status) {
        time_config_server_config_update();
        (void) update_dm_time_server_status_parameter(status);
        if(status == TimeServer_Enabled) {
            amxd_object_for_all(interfaces, "[Status==\"Enabled\"].", firewall_open_ntp_port, NULL);
        } else {
            firewall_close_ntp_port();
        }
    }

exit:
    free(current_status_str);
}

static amxd_status_t update_dm_time_server_status_parameter(time_server_status_t status) {
    amxd_trans_t transaction;
    amxd_status_t rc = amxd_status_unknown_error;
    const char* value = time_server_status_to_string(status);
    const char* prefix = time_get_prefix();

    when_null(prefix, exit);

    amxd_trans_init(&transaction);
    amxd_trans_set_attr(&transaction, amxd_tattr_change_ro, true);
    amxd_trans_select_object(&transaction, instance.server);
    amxd_trans_set_value(cstring_t, &transaction, "Status", value);

    rc = amxd_trans_apply(&transaction, time_get_dm());
    amxd_trans_clean(&transaction);

exit:
    return rc;
}


static void time_server_netlink_event(UNUSED const char* const sig_name,
                                      UNUSED const amxc_var_t* const data,
                                      UNUSED void* const priv) {
    amxd_object_t* interfaces = amxd_object_get_child(instance.server, "Intf");
    if(NULL != interfaces) {
        amxc_llist_for_each(iter, &interfaces->instances) {
            amxd_object_t* interface = amxc_llist_it_get_data(iter, amxd_object_t, it);
            if(time_server_intf_refresh(interface)) {
                SAH_TRACEZ_INFO(ME, "NETLINK event received. Regenerate status information");
            }
        }
    }
}

static bool time_server_is_enable(void) {
    return amxd_object_get_value(bool, instance.server, "Enable", NULL);
}
