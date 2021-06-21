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

#include "utils.h"
#include "configuration/uci.h"
#include "configuration/uci_config_handler.h"

typedef struct {
    bool enable;
    bool enable_server;
    amxc_llist_t server;
    amxc_string_t server_uci_fmt;
} uci_timeserver_config_t;

static uci_timeserver_config_t configuration;
#ifndef UNIT_TEST
static const char* uci_config_file = "/etc/config/system";
#else
static const char* uci_config_file = "system.conf";
#endif

static const char* uci_config_item_string[] = {
    "system.ntp.enabled",
    "system.ntp.enable_server",
    "system.ntp.server",
    "undefined"
};

static bool uci_update_server_parameter(const char*);
static bool uci_update_boolean_parameter(bool*, const bool);
static void uci_rebuild_host_list(void);
static bool uci_update_system_config(void);
static bool uci_construct_config_section(uci_config_t* config);

void uci_time_config_init(void) {
    configuration.enable = true;
    configuration.enable_server = false;
    (void) amxc_llist_init(&configuration.server);
    (void) amxc_string_init(&configuration.server_uci_fmt, 0);
}

void uci_time_config_cleanup(void) {
    amxc_llist_clean(&configuration.server, amxc_string_list_it_free);
    amxc_string_clean(&configuration.server_uci_fmt);
}

const char* uci_config_item_to_string(uci_config_item_t item) {
    return System_ntp_enabled <= item && System_ntp_undefined >= item ? uci_config_item_string[item]
           : uci_config_item_string[System_ntp_undefined];
}

uci_config_item_t uci_config_item_from_string(const char* item_str) {
    uci_config_item_t item = System_ntp_undefined;
    when_null(item_str, exit);
    for(int i = System_ntp_enabled; i <= System_ntp_undefined; ++i) {
        if(strcmp(item_str, uci_config_item_string[i]) == 0) {
            item = (uci_config_item_t) i;
            break;
        }
    }
exit:
    return item;
}

bool uci_update_parameter(uci_config_item_t item, const char* value) {
    bool updated = false;
    bool* boolean_parameter = NULL;

    switch(item) {
    case System_ntp_enabled:
    case System_ntp_enable_server: {
        boolean_parameter = (System_ntp_enabled == item) ? &configuration.enable : &configuration.enable_server;
        updated = uci_update_boolean_parameter(boolean_parameter, (bool) atoi(value));
    }
    break;
    case System_ntp_server: {
        updated = uci_update_server_parameter(value);
    }
    break;
    default:
        break;
    }
    return updated;
}

const char* uci_host_list(void) {
    return amxc_string_get(&configuration.server_uci_fmt, 0);
}

void uci_set_enable(const bool value) {
    if(value != configuration.enable) {
        configuration.enable = value;
        (void) uci_update_system_config();
    }
}

void uci_set_server_enable(const bool value) {
    if(value != configuration.enable_server) {
        configuration.enable_server = value;
        (void) uci_update_system_config();
    }
}

bool uci_set_server_item(int index, const char* value) {
    amxc_llist_it_t* iter = amxc_llist_get_at(&configuration.server, index);
    amxc_string_t* item = NULL;
    bool changed = false;

    when_null(value, exit);

    if(NULL == iter) {
        (void) amxc_llist_add_string(&configuration.server, value);
        changed = true;
    } else {
        item = amxc_llist_it_get_data(iter, amxc_string_t, it);
        if((NULL != item) && (0 != strcmp(value, amxc_string_get(item, 0)))) {
            changed = (0 != amxc_string_set(item, value));
        }
    }
    if(changed) {
        uci_rebuild_host_list();
        (void) uci_update_system_config();
    }

exit:
    return changed;

}

bool uci_get_enable(void) {
    return configuration.enable;
}

bool uci_get_server_enable(void) {
    return configuration.enable_server;
}

const char* uci_get_server_item(int index) {
    amxc_llist_it_t* iter = amxc_llist_get_at(&configuration.server, index);
    if(NULL != iter) {
        amxc_string_t* item = amxc_llist_it_get_data(iter, amxc_string_t, it);
        return amxc_string_get(item, 0);
    }
    return NULL;
}

static bool uci_update_server_parameter(const char* server) {
    const char* current = amxc_string_get(&configuration.server_uci_fmt, 0);
    bool updated = false;
    amxc_string_split_status_t split_status = AMXC_STRING_SPLIT_OK;

    if((NULL == current) || (0 != strcmp(current, server))) {
        (void) amxc_string_set(&configuration.server_uci_fmt, server);

        if(false == amxc_llist_is_empty(&configuration.server)) {
            amxc_llist_clean(&configuration.server, amxc_string_list_it_free);
        }
        if(AMXC_STRING_SPLIT_OK !=
           (split_status = amxc_string_split_to_llist(&configuration.server_uci_fmt, &configuration.server, ' '))) {
            SAH_TRACEZ_ERROR(ME, "Cannot split uci host list. RC = %d", split_status);
            amxc_llist_clean(&configuration.server, amxc_string_list_it_free);
        } else {
            updated = true;
        }

    }
    return updated;
}

static bool uci_update_boolean_parameter(bool* parameter, const bool value) {
    bool updated = false;
    if((NULL != parameter) && (value != *parameter)) {
        updated = true;
        *parameter = value;
    }
    return updated;
}

static void uci_rebuild_host_list(void) {
    (void) amxc_string_reset(&configuration.server_uci_fmt);
    (void) amxc_string_join_llist(&configuration.server_uci_fmt, &configuration.server, ' ');
}

static bool uci_update_system_config(void) {
    uci_config_t systemconf;
    bool rc = false;

    rc = uci_config_init(&systemconf, uci_config_file);
    when_failed(rc, exit);

    if(false == uci_config_load(&systemconf)) {
        SAH_TRACEZ_ERROR(ME, "Cannot parse config %s", uci_config_file);
    } else {
        uci_config_drop_sections(&systemconf, "timeserver");
    }

    rc = uci_construct_config_section(&systemconf);
    when_failed(rc, exit);

    rc = uci_config_write(&systemconf);

exit:
    uci_config_cleanup(&systemconf);
    return rc;
}

static bool uci_construct_config_section(uci_config_t* config) {
    bool rc = false;
    uci_config_section_t* section = NULL;
    amxc_var_t options;
    amxc_var_init(&options);

    amxc_var_set_type(&options, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, &options, "enabled", uci_get_enable() ? "1" : "0");
    amxc_var_add_key(cstring_t, &options, "enable_server", uci_get_server_enable() ? "1" : "0");
    rc = uci_config_construct_section(config, "timeserver", "ntp", &options);
    when_failed(rc, exit);

    section = uci_config_get_section(config, "timeserver");
    if(NULL == section) {
        rc = false;
    } else {
        amxc_llist_for_each(it, &configuration.server) {
            amxc_string_t* host = amxc_llist_it_get_data(it, amxc_string_t, it);
            if(NULL != host) {
                rc = uci_config_section_add_list(section, "server", amxc_string_get(host, 0));
                when_failed(rc, exit);
            }
        }
    }

exit:
    amxc_var_clean(&options);
    return rc;
}