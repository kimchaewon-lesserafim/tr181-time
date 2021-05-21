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

#include "utils.h"
#include "ntp_daemon/configuration.h"
#include "configuration/tr_181.h"
#include "configuration/uci_config_handler.h"
#include "server/time_server.h"

#define CONFIG_RELOAD_TIMEOUT (200)

#ifndef UNIT_TEST
static const char* chrony_config_file = "/etc/config/chrony";
#else
static const char* chrony_config_file = "chrony.conf";
#endif

static bool add_static_sections(uci_config_t* config);
static bool add_pools(uci_config_t* config);
static bool add_allowed(uci_config_t* config);

static bool chronyd_uci_configuration_reload(void);

bool ntp_daemon_write_config_file(void) {
    uci_config_t chronyd_conf;
    bool rc = uci_config_init(&chronyd_conf, chrony_config_file);

    when_failed(rc, exit);
    if(false == uci_config_load(&chronyd_conf)) {
        SAH_TRACEZ_INFO(ME, "Chronyd configuration file not exist generate default one");
        rc = add_static_sections(&chronyd_conf);
        when_failed_l(rc, exit, "Unable to add static sections");
        rc = add_pools(&chronyd_conf);
        when_failed_l(rc, exit, "Cannot add pools");
        rc = add_allowed(&chronyd_conf);
        when_failed_l(rc, exit, "Cannot add allowed server interfaces");
    } else {
        uci_config_drop_sections(&chronyd_conf, "pool");
        uci_config_drop_sections(&chronyd_conf, "allow");

        rc = add_pools(&chronyd_conf);
        when_failed(rc, exit)

        rc = add_allowed(&chronyd_conf);
        when_failed(rc, exit);
    }
    rc = uci_config_write(&chronyd_conf);
    when_failed(rc, exit);

    rc = chronyd_uci_configuration_reload();

exit:
    uci_config_cleanup(&chronyd_conf);
    return rc;
}

static bool add_static_sections(uci_config_t* config) {
    bool rc = false;
    amxc_var_t options;

    amxc_var_init(&options);
    amxc_var_set_type(&options, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, &options, "iburst", "yes");
    rc = uci_config_construct_section(config, "dhcp_ntp_server", NULL, &options);
    when_failed(rc, exit);

    amxc_var_clean(&options);
    amxc_var_set_type(&options, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, &options, "threshold", "1.0");
    amxc_var_add_key(cstring_t, &options, "limit", "3");
    rc = uci_config_construct_section(config, "makestep", NULL, &options);

exit:
    amxc_var_clean(&options);
    return rc;
}

static bool add_pools(uci_config_t* config) {
    bool rc = true;
    amxc_var_t options;
    amxc_var_init(&options);
    for(int i = Tr_181_NTPServer1; i <= Tr_181_NTPServer5; ++i) {
        const char* host = tr_181_get_str_parameter((tr_181_config_item_t) i);

        if(NULL == host) {
            continue;
        }
        amxc_var_clean(&options);
        amxc_var_set_type(&options, AMXC_VAR_ID_HTABLE);
        amxc_var_add_key(cstring_t, &options, "hostname", host);
        amxc_var_add_key(cstring_t, &options, "maxpoll", "12");
        amxc_var_add_key(cstring_t, &options, "iburst", "yes");
        rc = uci_config_construct_section(config, "pool", NULL, &options);
        when_failed(rc, exit);
    }
exit:
    amxc_var_clean(&options);
    return rc;
}

static bool add_allowed(uci_config_t* config) {
    bool rc = true;
    amxc_llist_t* interfaces = time_server_get_allowed_interfaces();
    amxc_var_t options;

    amxc_var_init(&options);
    when_null(interfaces, exit);

    amxc_llist_for_each(iter, interfaces) {
        amxc_string_t* intf = amxc_llist_it_get_data(iter, amxc_string_t, it);
        if(NULL != intf) {
            const char* data = amxc_string_get(intf, 0);
            if(NULL != data) {
                amxc_var_clean(&options);
                amxc_var_set_type(&options, AMXC_VAR_ID_HTABLE);
                amxc_var_add_key(cstring_t, &options, "interface", data);
                rc = uci_config_construct_section(config, "allow", NULL, &options);
                when_failed(rc, exit);
            }
        }
    }

exit:
    amxc_llist_delete(&interfaces, amxc_string_list_it_free);
    amxc_var_clean(&options);
    return rc;
}

static bool chronyd_uci_configuration_reload(void) {
    amxp_subproc_t* reload_config = NULL;
    bool rc = false;
    const char* args[] = {
        "/usr/bin/time-manager_uci",
        "chronyd_uci_reload",
        NULL
    };
    amxp_subproc_new(&reload_config);

    switch(amxp_subproc_vstart_wait(reload_config, CONFIG_RELOAD_TIMEOUT, (char**) args)) {
    case -1:
    {
        SAH_TRACEZ_ERROR(ME, "Reload config script execution error");
    }
    break;
    case 0: {
        rc = true;
    }
    break;
    case 1: {
        SAH_TRACEZ_ERROR(ME, "Reload config script stuck. Kill it");
        amxp_subproc_kill(reload_config, SIGKILL);
    }
    break;
    }

    amxp_subproc_delete(&reload_config);
    return rc;

}
