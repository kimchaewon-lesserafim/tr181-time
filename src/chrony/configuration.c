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

#include "utils.h"
#include "ntp_daemon/configuration.h"
#include "configuration/tr_181.h"
#include "configuration/uci_config_handler.h"

static const char* chrony_config_file = "/etc/config/chrony";

static bool add_static_sections(uci_config_t* config);
static bool add_pools(uci_config_t* config);
static bool add_section(uci_config_t* config,
                        const char* section_name,
                        const char* options[][2],
                        int option_count);

static bool chronyd_uci_configuration_reload(void);

bool ntp_daemon_write_config_file(void) {
    uci_config_t chronyd_conf;
    bool rc = uci_config_init(&chronyd_conf, chrony_config_file);

    when_failed(rc, exit);
    if(false == uci_config_load(&chronyd_conf)) {
        fprintf(stdout, "Chronyd configuration file not exist generate default one\n");
        rc = add_static_sections(&chronyd_conf);
        when_failed_l(rc, exit, "Unable to add static sections\n");
        rc = add_pools(&chronyd_conf);
        when_failed_l(rc, exit, "Cannot add pools\n");
    } else {
        uci_config_dump_stdout(&chronyd_conf);
        uci_config_drop_sections(&chronyd_conf, "pool");

        rc = add_pools(&chronyd_conf);
        when_failed(rc, exit)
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
    const char* dhcp_ntp_server_options[][2] = {
        {"iburst", "yes"}
    };
    const char* allow_options[][2] = {
        {"interface", "lan"}
    };
    const char* makestep_options[][2] = {
        {"threshold", "1.0"},
        {"limit", "3"}
    };

    rc = add_section(config, "dhcp_ntp_server", dhcp_ntp_server_options, 1);
    when_failed(rc, exit);

    rc = add_section(config, "allow", allow_options, 1);
    when_failed(rc, exit);

    rc = add_section(config, "makestep", makestep_options, 2);

exit:
    return rc;
}

static bool add_pools(uci_config_t* config) {
    bool rc = true;
    for(int i = Tr_181_NTPServer1; i <= Tr_181_NTPServer5; ++i) {
        const char* host = tr_181_get_str_parameter((tr_181_config_item_t) i);
        const char* pool_params[][2] = {
            {"hostname", host},
            {"maxpoll", "12"},
            {"iburst", "yes"}
        };
        if(NULL == host) {
            continue;
        }
        rc = add_section(config, "pool", pool_params, 3);
        when_failed(rc, exit);
    }
exit:
    return rc;
}

//TODO: move to uci_config_handler.h
static bool add_section(uci_config_t* config,
                        const char* section_name,
                        const char* options[][2],
                        int option_count) {
    uci_config_section_t* section = (uci_config_section_t*) calloc(1, sizeof(uci_config_section_t));
    bool rc = false;

    when_failed(uci_config_section_init(section, section_name, NULL), error);
    when_failed(uci_config_add_section(config, section), error);

    for(int i = 0; i < option_count; ++i) {
        rc = uci_config_section_add_option(section, options[i][0], options[i][1]);
        when_failed_l(rc, exit, "Cannot add option:[i=%d, OPT=%s, VAL=%s]\n", i, options[i][0], options[i][1]);
    }

exit:
    return rc;

error:
    free(section);
    return false;
}

static bool chronyd_uci_configuration_reload(void) {
    return  (0 == system("/usr/bin/time-plugin_uci chronyd_uci_reload"));
}
