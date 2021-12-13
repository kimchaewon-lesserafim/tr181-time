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

#include "utils.h"
#include "time-manager.h"
#include "server/time_server.h"
#include "server/netmodel.h"
#include "netmodel/client.h"

/**********************************************************
* Type definitions
**********************************************************/

typedef struct intf_info {
    amxc_htable_it_t it;        // for subcriptions
    netmodel_query_t* query;
    bool state;
    amxc_var_t priv_var;
} intf_info_t;

/**********************************************************
* Variable declarations
**********************************************************/

static amxc_htable_t intf_info_htable;

/**********************************************************
* Function Prototypes
**********************************************************/

static void subscribe_all_interfaces_netmodel(void);
static void interface_changed_state_cb(const char* const sig_name, const amxc_var_t* const data, void* const priv);
static void clear_intf_info(const char* key, amxc_htable_it_t* it);

/**********************************************************
* Functions
**********************************************************/

void time_netmodel_init(void) {
    amxc_htable_init(&intf_info_htable, 3);

    netmodel_initialize();

    subscribe_all_interfaces_netmodel();
    return;
}

void time_netmodel_cleanup(void) {
    amxc_htable_clean(&intf_info_htable, clear_intf_info);
    netmodel_cleanup();
}

bool get_state_for_interface(const cstring_t intf_name) {
    amxc_htable_it_t* it = NULL;
    intf_info_t* intf_info = NULL;
    bool ret = false;

    when_str_empty(intf_name, exit);

    it = amxc_htable_get(&intf_info_htable, intf_name);
    when_null_trace(it, exit, ERROR, "Failed to get interface name[%s]", intf_name);

    intf_info = amxc_htable_it_get_data(it, intf_info_t, it);
    when_null_trace(it, exit, ERROR, "Failed to get the interface %s", intf_name);

    ret = intf_info->state;
exit:
    return ret;
}

static void subscribe_all_interfaces_netmodel(void) {
    amxd_object_t* instance_server = NULL;
    const char* prefix = time_get_prefix();
    when_null(prefix, exit);

    instance_server = amxd_dm_findf(time_get_dm(), "Time.%sTimeServer.Intf", prefix);
    when_null(instance_server, exit);

    amxd_object_for_each(instance, it, instance_server) {
        amxd_object_t* interface = amxc_container_of(it, amxd_object_t, it);
        if(interface != NULL) {
            add_interface_to_netmodel(interface);
        }
    }
exit:
    return;
}

void add_interface_to_netmodel(amxd_object_t* intf) {
    int ret = -1;
    amxc_string_t ip_manager_path;
    intf_info_t* new_obj = NULL;
    amxd_status_t status = amxd_status_unknown_error;
    const char* intf_name = NULL;

    when_null(intf, exit);

    new_obj = (intf_info_t*) calloc(1, sizeof(intf_info_t));
    amxc_var_init(&(new_obj->priv_var));
    status = amxd_object_get_param(intf, "Interface", &(new_obj->priv_var));
    when_failed(status, exit);

    intf_name = amxc_var_constcast(cstring_t, &(new_obj->priv_var));
    when_str_empty(intf_name, exit);
    new_obj->state = 0;
    ret = amxc_htable_insert(&intf_info_htable, intf_name, &new_obj->it);
    when_false((ret == 0), exit);

    amxc_string_init(&ip_manager_path, 0);
    ret = amxc_string_appendf(&ip_manager_path, "IP.Interface.[Name == '%s'].", intf_name);
    when_false((ret == 0), exit);

    new_obj->query = netmodel_openQuery_isUp(amxc_string_get(&ip_manager_path, 0), "time-manager", NULL, netmodel_traverse_this, interface_changed_state_cb, (void*) &(new_obj->priv_var));
    when_null_trace(new_obj->query, exit, ERROR, "Failed to make a query for interface %s", intf_name);

exit:
    if(new_obj->query == NULL) {
        remove_interface_to_netmodel(intf_name);
        SAH_TRACEZ_ERROR(ME, "Failed to subscribe on netmodel with interface %s", intf_name);
    } else {
        SAH_TRACEZ_INFO(ME, "Successfully added a query for intf %s to netmodel", intf_name);
    }
    amxc_string_clean(&ip_manager_path);
    return;
}

void remove_interface_to_netmodel(const cstring_t intf_name) {
    amxc_htable_it_t* it = NULL;

    when_str_empty(intf_name, exit);

    it = amxc_htable_get(&intf_info_htable, intf_name);
    when_null_trace(it, exit, WARNING, "Iterator with key %s, could not be found in the htable", intf_name);

    amxc_htable_it_clean(it, clear_intf_info);
exit:
    return;
}

static void interface_changed_state_cb(UNUSED const char* const sig_name,
                                       const amxc_var_t* const data,
                                       void* const priv) {
    SAH_TRACE_IN();
    bool new_state = 0;
    amxc_htable_it_t* it = NULL;
    intf_info_t* intf_info = NULL;
    const cstring_t intf_name = NULL;
    amxd_status_t status = amxd_status_unknown_error;
    amxc_var_t* var = (amxc_var_t*) priv;

    when_null(data, exit);
    when_null(var, exit);
    intf_name = amxc_var_constcast(cstring_t, var);
    when_str_empty_trace(intf_name, exit, ERROR, "Failed to get the interface name from the private variable");

    new_state = amxc_var_dyncast(bool, data);

    it = amxc_htable_get(&intf_info_htable, intf_name);
    when_null_trace(it, exit, ERROR, "Failed to get the iterator from the htable, with key %s", intf_name);

    intf_info = amxc_htable_it_get_data(it, intf_info_t, it);
    when_null_trace(it, exit, ERROR, "Failed to get the intf_info_t struct from the iterator, for interface %s", intf_name);
    intf_info->state = new_state;

    status = time_server_refresh_interface_name(intf_name);
    when_failed_trace(status, exit, ERROR, "Failed to update the state for interface %s", intf_name);

exit:
    if(status == amxd_status_ok) {
        SAH_TRACEZ_INFO(ME, "Successfully changed intf %s state to %d", intf_name, new_state);
    }
    return;
}

static void clear_intf_info(UNUSED const char* key, amxc_htable_it_t* it) {
    if(it != NULL) {
        intf_info_t* intf_info = amxc_htable_it_get_data(it, intf_info_t, it);
        amxc_var_clean(&(intf_info->priv_var));
        if(intf_info->query != NULL) {
            netmodel_closeQuery(intf_info->query);
        }
        free(intf_info);
    }
}

