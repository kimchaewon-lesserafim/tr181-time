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
#include "client/time-manager_client.h"
#include "server/time_server.h"
#include "server/netmodel.h"
#include "server/time_server_interface.h"
#include "configuration/time_configuration.h"

/**********************************************************
* Type definitions
**********************************************************/

/**********************************************************
* Variable declarations
**********************************************************/

/**********************************************************
* Function Prototypes
**********************************************************/

static void subscribe_all_netmodel(amxd_object_t* server_object, amxd_object_t* time_object);

static void unsubscribe_all_netmodel(void);

static void interface_changed_state_cb(const char* const sig_name,
                                       const amxc_var_t* const data,
                                       void* const priv);

/**********************************************************
* Functions
**********************************************************/

static void subscribe_all_netmodel(amxd_object_t* server_object, amxd_object_t* time_object) {
    amxd_object_t* interface_object = NULL;
    amxd_object_t* client_object = NULL;
    const char* prefix = time_get_prefix();
    when_null(prefix, exit);

    interface_object = amxd_dm_findf(time_get_dm(), "Time.%sTimeServer.Intf", prefix);
    when_null(interface_object, exit);
    client_object = amxd_dm_findf(time_get_dm(), "Time.Client");
    when_null(client_object, exit);

    amxd_object_for_each(instance, it, interface_object) {
        amxd_object_t* interface = amxc_container_of(it, amxd_object_t, it);
        create_intf_info(interface, server_object, time_object);
    }
    amxd_object_for_each(instance, it, client_object) {
        amxd_object_t* client = amxc_container_of(it, amxd_object_t, it);
        create_client_info(client);
    }
exit:
    return;
}

static void unsubscribe_all_netmodel(void) {
    amxd_object_t* interface_object = NULL;
    amxd_object_t* client_object = NULL;
    const char* prefix = time_get_prefix();
    when_null(prefix, exit);

    interface_object = amxd_dm_findf(time_get_dm(), "Time.%sTimeServer.Intf", prefix);
    when_null(interface_object, exit);
    client_object = amxd_dm_findf(time_get_dm(), "Time.Client");
    when_null(client_object, exit);

    amxd_object_for_each(instance, it, interface_object) {
        amxd_object_t* interface = amxc_container_of(it, amxd_object_t, it);
        clear_intf_info((intf_info_t*) interface->priv);
    }
    amxd_object_for_each(instance, it, client_object) {
        amxd_object_t* client = amxc_container_of(it, amxd_object_t, it);
        clear_client_info((client_info_t*) client->priv);
    }
exit:
    return;
}

static void interface_changed_state_cb(UNUSED const char* const sig_name,
                                       const amxc_var_t* const data,
                                       void* const priv) {
    amxd_status_t status = amxd_status_unknown_error;
    intf_info_t* info = (intf_info_t*) priv;

    when_null(info, exit);
    when_null(info->obj, exit);
    when_null(info->server_object, exit);
    when_null(info->time_object, exit);
    when_null(data, exit);

    info->state = amxc_var_dyncast(bool, data);

    status = time_server_intf_refresh(info->obj);
    when_failed(status, exit);

    time_server_update_status(info->server_object, info->time_object);
    SAH_TRACEZ_INFO(ME, "Successfully changed intf object %s state to %d", info->obj->name, info->state);
exit:
    when_failed_trace(status, exit, ERROR, "Failed to update the state for object");
}

static void client_changed_state_cb(UNUSED const char* const sig_name,
                                    const amxc_var_t* const data,
                                    void* const priv) {
    client_info_t* info = (client_info_t*) priv;
    amxd_object_t* time_object = time_dm_get_object("Time");

    when_null(info, exit);
    when_null(info->obj, exit);

    info->state = amxc_var_dyncast(bool, data);

    when_null(time_object, exit);
    time_config_update(time_object);
    update_time_and_clients_status(time_object);

exit:
    return;
}

static char* to_intf(const char* address, uint32_t prefix) {
    amxc_string_t buf;
    char* network = NULL;

    amxc_string_init(&buf, 0);
    when_str_empty(address, exit);

    amxc_string_setf(&buf, "%s/%d", address, prefix);
    network = amxc_string_take_buffer(&buf);

exit:
    amxc_string_clean(&buf);
    return network;
}
static void interface_ip_cb(UNUSED const char* sig_name,
                            const amxc_var_t* data,
                            UNUSED void* priv) {
    intf_info_t* info = (intf_info_t*) priv;
    amxc_var_t* var = NULL;
    const char* intf_addr = NULL;
    char* interface = NULL;
    uint32_t intf_prefix;
    amxd_status_t status = amxd_status_unknown_error;
    var = GETI_ARG(data, 0);

    intf_addr = GETP_CHAR(var, "Address");
    intf_prefix = GETP_UINT32(var, "PrefixLen");

    free(info->intf_interface);
    info->intf_interface = NULL;

    interface = to_intf(intf_addr, intf_prefix);

    info->intf_interface = interface;
    interface = NULL;

    status = time_server_intf_refresh(info->obj);
    when_failed_trace(status, exit, ERROR, "Failed to update the interface object");
exit:
    free(interface);
    return;
}

static void open_interface_nm_queries(cstring_t ip_path, intf_info_t* info) {
    info->query = netmodel_openQuery_isUp(ip_path, "time-manager", NULL, netmodel_traverse_this,
                                          interface_changed_state_cb, (void*) info);
    info->addr_query = netmodel_openQuery_getAddrs(ip_path, "time-manager", "ipv4", netmodel_traverse_down,
                                                   interface_ip_cb, (void*) info);
}
//todo change callback
static void open_client_nm_queries(cstring_t ip_path, client_info_t* info) {
    info->query = netmodel_openQuery_isUp(ip_path, "time-manager", NULL, netmodel_traverse_this,
                                          client_changed_state_cb, (void*) info);
}

static void close_interface_nm_queries(intf_info_t* info) {
    if(info->query != NULL) {
        netmodel_closeQuery(info->query);
        info->query = NULL;
    }
    if(info->addr_query != NULL) {
        netmodel_closeQuery(info->addr_query);
        info->addr_query = NULL;
    }
}

static void close_client_nm_queries(client_info_t* info) {
    if(info->query != NULL) {
        netmodel_closeQuery(info->query);
        info->query = NULL;
    }
}

amxd_status_t create_client_info(amxd_object_t* obj) {
    client_info_t* info = NULL;
    cstring_t ip_path = NULL;
    amxd_status_t status = amxd_status_object_not_found;

    when_null_trace(obj, exit, ERROR, "Failed to subscribe on netmodel, object was not found");
    when_false_trace(obj->priv == NULL, exit, ERROR, "Failed to subscribe on netmodel, priv was not null. For object: %s", obj->name);

    info = (client_info_t*) calloc(1, sizeof(client_info_t));
    obj->priv = info;
    info->obj = obj;
    info->state = false;

    ip_path = amxd_object_get_value(cstring_t, obj, "Interface", NULL);
    open_client_nm_queries(ip_path, info);
    free(ip_path);

    if(info->query != NULL) {
        status = amxd_status_ok;
        SAH_TRACEZ_INFO(ME, "Successfully added a query from netmodel for client %s", obj->name);
    } else {
        SAH_TRACEZ_ERROR(ME, "Failed to add a query from netmodel");
        clear_client_info((client_info_t*) obj->priv);
        status = amxd_status_unknown_error;
        //put client in error and update the time status accordingly (if needed)

    }
exit:
    return status;
}

amxd_status_t update_client_info(amxd_object_t* obj) {
    client_info_t* info = NULL;
    amxd_status_t status = amxd_status_object_not_found;
    cstring_t ip_path = NULL;

    when_null(obj, exit);

    if(obj->priv == NULL) {
        status = create_client_info(obj);
    } else {
        info = (client_info_t*) obj->priv;
        close_client_nm_queries(info);
        info->state = false;

        ip_path = amxd_object_get_value(cstring_t, obj, "Interface", NULL);
        open_client_nm_queries(ip_path, info);
        free(ip_path);

        if(info->query != NULL) {
            status = amxd_status_ok;
            SAH_TRACEZ_INFO(ME, "Successfully updated a query from netmodel for intf %s", obj->name);
        } else {
            SAH_TRACEZ_ERROR(ME, "Failed to update a query form netmodel");
            clear_client_info((client_info_t*) info);
            status = amxd_status_unknown_error;
        }
    }
exit:
    return status;
}

amxd_status_t create_intf_info(amxd_object_t* obj, amxd_object_t* server_object, amxd_object_t* time_object) {
    intf_info_t* info = NULL;
    cstring_t ip_path = NULL;
    amxd_status_t status = amxd_status_object_not_found;

    when_null_trace(obj, exit, ERROR, "Failed to subscribe on netmodel, object was not found");
    when_false_trace(obj->priv == NULL, exit, ERROR, "Failed to subscribe on netmodel, priv was not null. For object: %s", obj->name);

    info = (intf_info_t*) calloc(1, sizeof(intf_info_t));
    obj->priv = info;
    info->obj = obj;
    info->server_object = server_object;
    info->time_object = time_object;

    ip_path = amxd_object_get_value(cstring_t, obj, "Interface", NULL);
    open_interface_nm_queries(ip_path, info);
    free(ip_path);
    if((info->query != NULL) && (info->addr_query != NULL)) {
        status = amxd_status_ok;
        SAH_TRACEZ_INFO(ME, "Successfully added a query from netmodel for intf %s", obj->name);
    } else {
        SAH_TRACEZ_ERROR(ME, "Failed to add a query from netmodel");
        clear_intf_info((intf_info_t*) obj->priv);
        status = amxd_status_unknown_error;

        time_server_intf_refresh(obj);
    }
exit:

    return status;
}

amxd_status_t update_intf_info(amxd_object_t* obj, amxd_object_t* server_object, amxd_object_t* time_object) {
    intf_info_t* info = NULL;
    amxd_status_t status = amxd_status_object_not_found;
    cstring_t ip_path = NULL;

    when_null(obj, exit);
    when_null(server_object, exit);
    when_null(time_object, exit);

    if(obj->priv == NULL) {
        status = create_intf_info(obj, server_object, time_object);
    } else {
        info = (intf_info_t*) obj->priv;
        close_interface_nm_queries(info);

        ip_path = amxd_object_get_value(cstring_t, obj, "Interface", NULL);
        open_interface_nm_queries(ip_path, info);
        free(ip_path);
        if((info->query != NULL) && (info->addr_query != NULL)) {
            status = amxd_status_ok;
            SAH_TRACEZ_INFO(ME, "Successfully updated a query from netmodel for intf %s", obj->name);
        } else {
            SAH_TRACEZ_ERROR(ME, "Failed to update a query from netmodel");
            clear_intf_info((intf_info_t*) info);
            status = amxd_status_unknown_error;

            when_failed(time_server_intf_refresh(obj), exit);
        }
    }
exit:
    return status;
}


void clear_client_info(client_info_t* info) {
    when_null(info, exit);

    close_client_nm_queries(info);
    if(info->obj != NULL) {
        info->obj->priv = NULL;
        info->obj = NULL;
    }

    free(info);

exit:
    return;
}

void clear_intf_info(intf_info_t* info) {
    when_null(info, exit);

    close_interface_nm_queries(info);
    free(info->intf_interface);
    info->intf_interface = NULL;

    if(info->obj != NULL) {
        info->obj->priv = NULL;
        info->obj = NULL;
    }
    info->server_object = NULL;
    info->time_object = NULL;
    free(info);
exit:
    return;
}

bool get_state_client(client_info_t* info) {
    bool ret = false;
    when_null(info, exit);
    ret = info->state;
exit:
    return ret;
}

bool PRIVATE get_state_intf(intf_info_t* info) {
    bool ret = false;
    when_null(info, exit);
    ret = info->state;
exit:
    return ret;
}

void time_netmodel_init(void) {
    amxd_object_t* time_object = amxd_dm_findf(time_get_dm(), "Time.");
    const char* prefix = time_get_prefix();
    amxc_string_t server_path;

    when_failed(amxc_string_init(&server_path, 128), exit);
    when_null(time_object, exit);
    amxd_object_t* server_object = NULL;

    when_failed(amxc_string_appendf(&server_path, "%s%s", prefix, "TimeServer"), exit);
    server_object = amxd_object_get_child(time_object, amxc_string_get(&server_path, 0));
    when_null(server_object, exit);

    netmodel_initialize();
    subscribe_all_netmodel(server_object, time_object);
exit:
    amxc_string_clean(&server_path);
    return;
}

void time_netmodel_cleanup(void) {
    unsubscribe_all_netmodel();// unsubscribe needed because _del_interface is only called after netmodel_cleanup
    netmodel_cleanup();
}
