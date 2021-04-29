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

#include "utils.h"
#include "ntp_daemon/configuration.h"
#include "configuration/tr_181.h"

typedef struct {
    amxc_string_t option;
    amxc_string_t value;
    amxc_llist_it_t ll_it;
} chrony_config_option_t;

typedef struct {
    amxc_llist_t options;
    amxc_string_t name;
} chrony_config_section_t;

static const char* chrony_config_file = "/etc/config/chrony";

static bool chrony_config_option_init(chrony_config_option_t*, const char*, const char*);
static void chrony_config_option_cleanup(chrony_config_option_t*);
static bool chrony_config_section_init(chrony_config_section_t*, const char*);
static void chrony_config_section_cleanup(chrony_config_section_t*);
static void chrony_config_option_deleter(amxc_llist_it_t*);

static bool pool_section_for_tr_181_ntp_server_x(chrony_config_section_t*, const char*);
static bool write_static_content(FILE*);
static bool write_dynamic_content(FILE*);
static bool add_config_section(FILE*, const char*, amxc_llist_t*);
static bool add_config_option(FILE*, chrony_config_option_t*);

static bool chronyd_uci_configuration_reload(void);

bool ntp_daemon_write_config_file(void) {
    FILE* config = fopen(chrony_config_file, "w");
    bool rc = (NULL != config);
    when_null(config, exit);

    rc = write_dynamic_content(config);
    when_failed(rc, cleanup);

    rc = write_static_content(config);
    when_failed(rc, cleanup);

cleanup:
    fclose(config);
    rc = chronyd_uci_configuration_reload();
exit:
    return rc;
}

static bool add_config_section(FILE* config, const char* name, amxc_llist_t* options) {
    when_null(name, error);
    when_failed_l(0 < fprintf(config, "\nconfig %s\n", name), error, "Cannot add config section %s \n", name);

    amxc_llist_for_each(iter, options) {
        chrony_config_option_t* option = amxc_llist_it_get_data(iter, chrony_config_option_t, ll_it);
        when_null(option, error);
        when_failed((true == add_config_option(config, option)), error);
    }
    return true;
error:
    return false;
}

static bool add_config_option(FILE* config, chrony_config_option_t* item) {
    bool rc = false;
    const char* option = amxc_string_get(&item->option, 0);
    const char* value = amxc_string_get(&item->value, 0);

    when_null(option, exit);
    when_null(value, exit);

    rc = (0 < fprintf(config, "\toption %s '%s'\n", option, value));

exit:
    return rc;
}

static bool write_static_content(FILE* config) {
    const char* static_configuration = "\nconfig dhcp_ntp_server \n"
        "\toption iburst 'yes'\n"
        "\nconfig allow \n"
        "\toption interface 'lan'\n"
        "\nconfig makestep\n"
        "\toption threshold '1.0'\n"
        "\toption limit '3'";
    return (0 < fprintf(config, "%s\n", static_configuration));
}

static bool write_dynamic_content(FILE* config) {
    bool rc = true;
    for(int i = Tr_181_NTPServer1; i <= Tr_181_NTPServer5; ++i) {
        const char* host = tr_181_get_str_parameter((tr_181_config_item_t) i);
        chrony_config_section_t section;
        if(NULL == host) {
            continue;
        }
        if((rc = pool_section_for_tr_181_ntp_server_x(&section, host)) == true) {
            const char* section_name = amxc_string_get(&section.name, 0);
            rc = add_config_section(config, section_name, &section.options);
        }
        chrony_config_section_cleanup(&section);
        if(false == rc) {
            break;
        }
    }
    return rc;
}

static bool pool_section_for_tr_181_ntp_server_x(chrony_config_section_t* section, const char* host) {
    chrony_config_option_t* hostname = NULL;
    chrony_config_option_t* maxpoll = NULL;
    chrony_config_option_t* iburst = NULL;

    when_null(section, error);

    hostname = (chrony_config_option_t*) calloc(1, sizeof(chrony_config_option_t));
    maxpoll = (chrony_config_option_t*) calloc(1, sizeof(chrony_config_option_t));
    iburst = (chrony_config_option_t*) calloc(1, sizeof(chrony_config_option_t));

    when_null(hostname, error);
    when_null(maxpoll, error);
    when_null(iburst, error);

    (void) chrony_config_section_init(section, "pool");
    (void) chrony_config_option_init(hostname, "hostname", host);
    (void) chrony_config_option_init(maxpoll, "maxpoll", "12");
    (void) chrony_config_option_init(iburst, "iburst", "yes");

    amxc_llist_append(&section->options, &hostname->ll_it);
    amxc_llist_append(&section->options, &maxpoll->ll_it);
    amxc_llist_append(&section->options, &iburst->ll_it);


    return true;
error:

    free(hostname);
    free(maxpoll);
    free(iburst);
    return false;
}


static bool chrony_config_option_init(chrony_config_option_t* item, const char* option, const char* value) {
    bool rc = false;

    when_null(item, exit);
    when_null(option, exit);
    when_null(value, exit);
    rc = true;

    (void) amxc_string_init(&item->option, 0);
    (void) amxc_string_init(&item->value, 0);
    (void) amxc_string_set(&item->option, option);
    (void) amxc_string_set(&item->value, value);

exit:
    return rc;
}

static void chrony_config_option_cleanup(chrony_config_option_t* item) {
    if(NULL != item) {
        amxc_string_clean(&item->option);
        amxc_string_clean(&item->value);
    }
}

static bool chrony_config_section_init(chrony_config_section_t* section, const char* name) {
    bool rc = false;

    when_null(section, exit);
    when_null(name, exit);
    rc = true;

    (void) amxc_string_init(&section->name, 0);
    (void) amxc_string_set(&section->name, name);

    (void) amxc_llist_init(&section->options);

exit:
    return rc;
}

static void chrony_config_section_cleanup(chrony_config_section_t* section) {
    if(NULL != section) {
        amxc_string_clean(&section->name);
        amxc_llist_clean(&section->options, chrony_config_option_deleter);
    }
}

static void chrony_config_option_deleter(amxc_llist_it_t* it) {
    chrony_config_option_t* opt = amxc_llist_it_get_data(it, chrony_config_option_t, ll_it);
    if(NULL != opt) {
        chrony_config_option_cleanup(opt);
        free(opt);
    }
}

static bool chronyd_uci_configuration_reload(void) {
    return  (0 == system("/usr/bin/time-plugin_uci chronyd_uci_reload"));
}