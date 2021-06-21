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

#include "test_utils.h"

#include "time-manager.h"
#include "client/time-manager_client.h"
#include "utils.h"
#include "configuration/time_configuration.h"
#include "configuration/tr_181.h"
#include "configuration/uci.h"
#include "test_time_configuration.h"

#define DEFAULT_HOST_LIST_SIZE (4)
static const char* default_host_list = "0.openwrt.pool.ntp.org 1.openwrt.pool.ntp.org 2.openwrt.pool.ntp.org 3.openwrt.pool.ntp.org";

void test_time_config_uci_hosts_update(UNUSED void** state) {
    const char* uci_parameter = "system.ntp.server";
    assert_true(time_config_uci_update(uci_parameter, default_host_list));
    test_time_handle_events();
    for(int i = 0; i < DEFAULT_HOST_LIST_SIZE; ++i) {
        char* pool = tr_181_get_ntp_pool_item(i + 1);
        assert_non_null(uci_get_server_item(i));
        assert_non_null(pool);

        assert_int_equal(strcmp(uci_get_server_item(i), pool), 0);
        free(pool);
    }
}


void test_time_config_tr_181_ntp_server_1_update(UNUSED void** state) {
    const char* tr_181_parameter = "NTPServer2";
    const char* uci_parameter = "system.ntp.server";
    const char* ntp_server = "44.openwrt.pool.ntp.org";
    char* pool = NULL;
    tr_181_config_item_t item = tr_181_from_string(tr_181_parameter);

    assert_int_equal(Tr_181_NTPServer2, item);
    assert_true(time_config_uci_update(uci_parameter, default_host_list));
    test_time_handle_events();
    pool = tr_181_get_ntp_pool_item(item);
    assert_non_null(pool);
    free(pool);
    assert_non_null(uci_get_server_item(item - 1));

    test_time_set_ntp_server(tr_181_parameter, ntp_server);
    test_time_handle_events();

    pool = tr_181_get_ntp_pool_item(item);
    assert_int_equal(strcmp(uci_get_server_item(item - 1), pool), 0);
    assert_int_equal(strcmp(uci_get_server_item(item - 1), ntp_server), 0);
    free(pool);
}

void test_time_enable_parameter(UNUSED void** state) {
    assert_true(uci_get_enable());
    assert_true(tr_181_get_enable());

    test_time_set_enable(false);

    assert_false(uci_get_enable());
    assert_false(tr_181_get_enable());

    test_time_set_enable(true);
    assert_true(uci_get_enable());
    assert_true(tr_181_get_enable());
}

void test_time_uci_incorrect_param(UNUSED void** state) {
    const char* uci_parameter_dummy = "system.ntp.invalid";
    const char* uci_parameter = "system.ntp.server";
    const char* dummy_value = "Dummy";
    assert_false(time_config_uci_update(uci_parameter_dummy, dummy_value));
    assert_false(time_config_uci_update(NULL, dummy_value));
    assert_false(time_config_uci_update(uci_parameter, NULL));
}