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
#include "server/time_server.h"
#include "server/time_server_interface.h"
#include "interface/interface_monitor.h"
#include "configuration/time_configuration.h"
#include "utils.h"

typedef struct {
    bool enabled;
    time_server_status_t status;
    amxc_htable_t interfaces;
} time_server_t;

static time_server_t time_server;

const char* time_server_status_string[] = {
    "Disabled",
    "Enabled",
    "Error"
};

static void time_server_interface_deleter(const char* key, amxc_htable_it_t*);
static void time_server_update_status(void);
static amxd_status_t update_dm_time_server_status_parameter(void);
static void time_server_netlink_event(const char* const sig_name,
                                      const amxc_var_t* const data,
                                      void* const priv);


const char* time_server_status_to_string(time_server_status_t status) {
    return TimeServer_Disabled <= status && TimeServer_Error >= status ? time_server_status_string[status] : "Unsupported";
}

time_server_status_t time_server_status_from_string(const char* status_str) {
    time_server_status_t status = TimeServer_Disabled;
    if(NULL != status_str) {
        for(int i = TimeServer_Disabled; i < TimeServer_Error; ++i) {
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
    time_server.enabled = false;
    time_server.status = TimeServer_Disabled;

    rc = (0 == amxc_htable_init(&time_server.interfaces, 0));
    when_failed(rc, exit);

    rc = interface_monitor_init();
    when_failed(rc, exit);

    rc = amxp_slot_connect(NULL, INTERFACE_UPDATE_SIGNAL, NULL, time_server_netlink_event, NULL);

exit:
    return rc;
}

void time_server_cleanup(void) {
    amxc_htable_clean(&time_server.interfaces, time_server_interface_deleter);
    amxp_slot_disconnect(NULL, INTERFACE_UPDATE_SIGNAL, time_server_netlink_event);
    interface_monitor_cleanup();
}


bool time_server_set_enable(const bool value) {
    bool changed = (value != time_server.enabled);

    if(changed) {
        time_server.enabled = value;
        time_server_update_status();
    }
    return changed;
}

bool time_server_add_interface(const char* index) {
    time_server_intf_t* interface = (time_server_intf_t*) calloc(1, sizeof(time_server_intf_t));

    when_null(interface, error);
    when_failed(time_server_intf_init(interface, NULL), error);
    when_failed(0 == amxc_htable_insert(&time_server.interfaces, index, &interface->it), error);

    if(time_server.enabled) {
        time_server_update_status();
    }

    return true;
error:
    free(interface);
    return false;
}

void time_server_remove_interface(const char* index) {
    if(NULL != index) {
        amxc_htable_it_t* iter = amxc_htable_take(&time_server.interfaces, index);
        if(NULL != iter) {
            amxc_htable_it_clean(iter, time_server_interface_deleter);
            if(time_server.enabled) {
                time_server_update_status();
            }
        }
    }
}

void time_server_update_intf(const char* index, const char* value) {
    if((NULL != index) && (NULL != value)) {
        amxc_htable_it_t* iter = amxc_htable_get(&time_server.interfaces, index);
        if(NULL != iter) {
            time_server_intf_t* interface = amxc_htable_it_get_data(iter, time_server_intf_t, it);
            if(time_server_intf_update(interface, value)) {
                update_dm_time_server_intf_status_parameter(interface, index);
                time_server_update_status();
            }

        }
    }
}


void time_server_set_intf_enable(const char* index, const bool value) {
    if(NULL != index) {
        amxc_htable_it_t* iter = amxc_htable_get(&time_server.interfaces, index);
        if(NULL != iter) {
            time_server_intf_t* interface = amxc_htable_it_get_data(iter, time_server_intf_t, it);

            if(time_server_intf_set_enable(interface, value)) {
                update_dm_time_server_intf_status_parameter(interface, index);
                time_server_update_status();
            }
        }
    }
}

amxc_llist_t* time_server_get_allowed_interfaces(void) {
    amxc_llist_t* interfaces = NULL;
    if(TimeServer_Enabled == time_server.status) {
        amxc_llist_new(&interfaces);

        amxc_htable_for_each(iter, &time_server.interfaces) {
            time_server_intf_t* intf = amxc_htable_it_get_data(iter, time_server_intf_t, it);
            if((NULL != intf) && (Interface_Enabled == intf->status)) {
                amxc_llist_add_string(interfaces, amxc_string_get(&intf->interface, 0));
            }
        }
    }
    return interfaces;
}


static void time_server_interface_deleter(UNUSED const char* key, amxc_htable_it_t* iter) {
    if(NULL != iter) {
        time_server_intf_t* interface = amxc_container_of(iter, time_server_intf_t, it);

        if(NULL != interface) {
            time_server_intf_cleanup(interface);
            free(interface);
        }
    }
}

static void time_server_update_status(void) {
    if(false == time_server.enabled) {
        time_server.status = TimeServer_Disabled;
    } else {
        if(amxc_htable_is_empty(&time_server.interfaces)) {
            time_server.status = TimeServer_Error;
        } else {
            time_server.status = TimeServer_Enabled;
            amxc_htable_for_each(it, &time_server.interfaces) {
                time_server_intf_t* intf = amxc_htable_it_get_data(it, time_server_intf_t, it);

                if((NULL == intf) || (time_server_intf_is_error(intf))) {
                    time_server.status = TimeServer_Error;
                    break;
                }
            }
        }
    }

    time_config_server_config_update();
    (void) update_dm_time_server_status_parameter();
}

static amxd_status_t update_dm_time_server_status_parameter(void) {
    amxd_trans_t transaction;
    amxd_status_t rc = amxd_status_unknown_error;
    const char* value = time_server_status_to_string(time_server.status);
    amxd_object_t* time_ts = NULL;
    const char* prefix = time_get_prefix();

    when_null(time, exit);
    when_null(prefix, exit);

    time_ts = amxd_dm_findf(time_get_dm(), "Time.%sTimeServer", prefix);
    when_null(time_ts, exit);

    amxd_trans_init(&transaction);
    amxd_trans_set_attr(&transaction, amxd_tattr_change_ro, true);
    amxd_trans_select_object(&transaction, time_ts);
    amxd_trans_set_value(cstring_t, &transaction, "Status", value);

    rc = amxd_trans_apply(&transaction, time_get_dm());
    amxd_trans_clean(&transaction);

exit:
    return rc;
}


static void time_server_netlink_event(UNUSED const char* const sig_name,
                                      UNUSED const amxc_var_t* const data,
                                      UNUSED void* const priv) {
    bool changed = false;
    amxc_htable_for_each(it, &time_server.interfaces) {
        time_server_intf_t* intf = amxc_htable_it_get_data(it, time_server_intf_t, it);
        if(time_server_intf_refresh(intf)) {
            changed = true;
            update_dm_time_server_intf_status_parameter(intf, amxc_htable_it_get_key(it));
        }
    }

    if(changed) {
        SAH_TRACEZ_INFO(ME, "NETLINK event received. Regenerate status information");
        time_server_update_status();
    }

}
