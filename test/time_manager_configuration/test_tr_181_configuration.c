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

#include <stdlib.h>
#include <stdio.h>
#include <setjmp.h>
#include <stdarg.h>
#include <cmocka.h>
#include <string.h>

#include <amxc/amxc.h>
#include <amxp/amxp.h>

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_transaction.h>

#include <amxo/amxo.h>

#include "utils.h"
#include "configuration/tr_181.h"
#include "test_tr_181_configuration.h"

#define NTP_SERVER_ITEMS_COUNT (5)

static const char* test_ntp_servers[NTP_SERVER_ITEMS_COUNT] = {
    "0.openwrt.pool.ntp.org",
    "1.openwrt.pool.ntp.org",
    "2.openwrt.pool.ntp.org",
    "3.openwrt.pool.ntp.org",
    "4.openwrt.pool.ntp.org"
};

static const char* test_time_zone = "EST+5 EDT,M4.1.0/2,M10.5.0/2";

int test_tr_181_configuration_setup(UNUSED void** state) {
    tr_181_init();
    return 0;
}

int test_tr_181_configuration_teardown(UNUSED void** state) {
    tr_181_cleanup();
    return 0;
}

void test_tr_181_configuration_set_ntp_servers(UNUSED void** state) {

    for(int i = Tr_181_NTPServer1; i < Tr_181_LocalTimeZone; ++i) {
        assert_null(tr_181_get_str_parameter((tr_181_config_item_t) i));
        assert_true(tr_181_set_str_parameter((tr_181_config_item_t) i, test_ntp_servers[i - 1]));
    }

    for(int i = Tr_181_NTPServer1; i < Tr_181_LocalTimeZone; ++i) {
        const char* server = tr_181_get_str_parameter((tr_181_config_item_t) i);
        assert_non_null(server);
        assert_int_equal(strcmp(server, test_ntp_servers[i - 1]), 0);
    }
}

void test_tr_181_configuration_set_time_zone(UNUSED void** state) {
    const char* tr_181_config_item_key = "LocalTimeZone";
    tr_181_config_item_t item = tr_181_from_string(tr_181_config_item_key);

    assert_int_equal(item, Tr_181_LocalTimeZone);
    assert_null(tr_181_get_str_parameter(item));

    assert_true(tr_181_set_str_parameter(item, test_time_zone));
    assert_false(tr_181_set_str_parameter(item, test_time_zone));

    assert_int_equal(strcmp(test_time_zone, tr_181_get_str_parameter(item)), 0);
}