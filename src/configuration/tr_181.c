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
#include "configuration/tr_181.h"

#define NTP_SERVER_ITEMS_COUNT (5)

typedef struct {
    bool enable;
    amxc_string_t local_time_zone;
    amxc_string_t ntp_servers[NTP_SERVER_ITEMS_COUNT];
} tr_181_config_t;

static tr_181_config_t configuration;
static const int ntp_server_item_offset = Tr_181_NTPServer1;

static const char* tr_181_config_item_string[] = {
    "Enable",
    "NTPServer1",
    "NTPServer2",
    "NTPServer3",
    "NTPServer4",
    "NTPServer5",
    "LocalTimeZone",
    "Undefined"
};

static amxc_string_t* tr_181_ntp_server_item(tr_181_config_item_t);

static amxc_string_t* tr_181_get_str_config_item(tr_181_config_item_t item);

void tr_181_init(void) {
    configuration.enable = false;
    (void) amxc_string_init(&configuration.local_time_zone, 0);
    for(int i = 0; i < NTP_SERVER_ITEMS_COUNT; ++i) {
        (void) amxc_string_init(&configuration.ntp_servers[i], 0);
    }
}

void tr_181_cleanup(void) {
    amxc_string_clean(&configuration.local_time_zone);
    for(int i = 0; i < NTP_SERVER_ITEMS_COUNT; ++i) {
        amxc_string_clean(&configuration.ntp_servers[i]);
    }
}


const char* tr_181_to_string(tr_181_config_item_t item) {
    return Tr_181_Enable <= item && Tr_181_Undefined >= item ? tr_181_config_item_string[item]
           : tr_181_config_item_string[Tr_181_Undefined];
}

tr_181_config_item_t tr_181_from_string(const char* item_str) {
    tr_181_config_item_t item = Tr_181_Undefined;
    when_null(item_str, exit);
    for(int i = Tr_181_Enable; i <= Tr_181_Undefined; ++i) {
        if(strcmp(item_str, tr_181_config_item_string[i]) == 0) {
            item = (tr_181_config_item_t) i;
            break;
        }
    }
exit:
    return item;
}

bool tr_181_set_enable(const bool value) {
    bool updated = false;
    if(value != configuration.enable) {
        configuration.enable = value;
        updated = true;
    }
    return updated;
}

bool tr_181_get_enable(void) {
    return configuration.enable;
}


const char* tr_181_get_str_parameter(tr_181_config_item_t item) {
    amxc_string_t* config_item = tr_181_get_str_config_item(item);
    return (NULL == config_item) ? NULL : amxc_string_get(config_item, 0);
}

bool tr_181_set_str_parameter(tr_181_config_item_t item, const char* value) {
    bool updated = false;
    amxc_string_t* config_item = tr_181_get_str_config_item(item);

    if(NULL != config_item) {
        if(amxc_string_is_empty(config_item) || (strcmp(value, amxc_string_get(config_item, 0)) != 0)) {
            (void) amxc_string_set(config_item, value);
            updated = true;
        }
    }
    return updated;
}

static amxc_string_t* tr_181_ntp_server_item(tr_181_config_item_t item) {
    const int ntp_server_item = (int) item - ntp_server_item_offset;
    return (ntp_server_item >= NTP_SERVER_ITEMS_COUNT) ? NULL : &configuration.ntp_servers[ntp_server_item];
}

static amxc_string_t* tr_181_get_str_config_item(tr_181_config_item_t item) {
    amxc_string_t* config_item = NULL;
    switch(item) {
    case Tr_181_LocalTimeZone: {
        config_item = &configuration.local_time_zone;
    }
    break;
    case Tr_181_NTPServer1:
    case Tr_181_NTPServer2:
    case Tr_181_NTPServer3:
    case Tr_181_NTPServer4:
    case Tr_181_NTPServer5: {
        config_item = tr_181_ntp_server_item(item);
    }
    break;
    default:
        break;
    }
    return config_item;
}