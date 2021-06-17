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

#include "time-manager.h"
#include "client/time-manager_client.h"
#include "utils.h"
#include "configuration/time_configuration.h"
#include "configuration/tr_181.h"
#include "configuration/uci.h"
#include "test_time_configuration.h"

#define DEFAULT_HOST_LIST_SIZE (4)
static const char* default_host_list = "0.openwrt.pool.ntp.org 1.openwrt.pool.ntp.org 2.openwrt.pool.ntp.org 3.openwrt.pool.ntp.org";

static amxd_dm_t dm;
static amxo_parser_t parser;
static const char* odl_defs = "time-manager_test.odl";

static void handle_events(void) {
    printf("Handling events ");
    while(amxp_signal_read() == 0) {
        printf(".");
    }
    printf("\n");
}


int test_time_configuration_setup(UNUSED void** state) {
    amxd_object_t* root_obj = NULL;
    amxp_signal_t* signal = NULL;

    assert_int_equal(amxd_dm_init(&dm), amxd_status_ok);
    assert_int_equal(amxo_parser_init(&parser), 0);

    assert_int_equal(amxp_signal_new(NULL, &signal, strsignal(SIGCHLD)), 0);

    root_obj = amxd_dm_get_root(&dm);
    assert_non_null(root_obj);

    assert_int_equal(amxo_resolver_ftab_add(&parser, "print_event", AMXO_FUNC(_print_event)), 0);
    assert_int_equal(amxo_resolver_ftab_add(&parser, "ntp_toggle", AMXO_FUNC(_ntp_toggle)), 0);
    assert_int_equal(amxo_resolver_ftab_add(&parser, "ntp_server_changed", AMXO_FUNC(_ntp_server_changed)), 0);
    assert_int_equal(amxo_resolver_ftab_add(&parser, "update_uci", AMXO_FUNC(_update_uci)), 0);
    assert_int_equal(amxo_resolver_ftab_add(&parser, "update_status", AMXO_FUNC(_update_status)), 0);
    assert_int_equal(amxo_resolver_ftab_add(&parser, "update_local_timezone", AMXO_FUNC(_update_local_timezone)), 0);
    assert_int_equal(amxo_resolver_ftab_add(&parser, "read_current_local_time", AMXO_FUNC(_read_current_local_time)), 0);
    assert_int_equal(
        amxo_resolver_ftab_add(&parser, "check_local_timezone", AMXO_FUNC(_LocalTimeZone_check_local_timezone)),
        0);


    assert_int_equal(amxo_parser_parse_file(&parser, odl_defs, root_obj), 0);
    amxc_var_add_key(amxc_htable_t, &parser.config, "time", NULL);

    _time_main(0, &dm, &parser);

    handle_events();
    return 0;
}

int test_time_configuration_teardown(UNUSED void** state) {
    _time_main(1, &dm, &parser);

    amxo_parser_clean(&parser);
    amxd_dm_clean(&dm);

    return 0;
}

void test_time_config_uci_hosts_update(UNUSED void** state) {
    const char* uci_parameter = "system.ntp.server";
    assert_true(time_config_uci_update(uci_parameter, default_host_list));
    handle_events();
    for(int i = 0; i < DEFAULT_HOST_LIST_SIZE; ++i) {
        assert_non_null(uci_get_server_item(i));
        assert_non_null(tr_181_get_str_parameter(i + 1));
        assert_int_equal(strcmp(uci_get_server_item(i), tr_181_get_str_parameter(i + 1)), 0);
    }
}


void test_time_config_tr_181_ntp_server_1_update(UNUSED void** state) {
    const char* tr_181_parameter = "NTPServer2";
    const char* uci_parameter = "system.ntp.server";
    const char* ntp_server = "44.openwrt.pool.ntp.org";
    tr_181_config_item_t item = tr_181_from_string(tr_181_parameter);

    assert_int_equal(Tr_181_NTPServer2, item);
    assert_true(time_config_uci_update(uci_parameter, default_host_list));
    handle_events();
    assert_non_null(tr_181_get_str_parameter(item));
    assert_non_null(uci_get_server_item(item - 1));

    time_config_tr_181_ntp_server_x_update(tr_181_parameter, ntp_server);
    assert_int_equal(strcmp(uci_get_server_item(item - 1), tr_181_get_str_parameter(item)), 0);
    assert_int_equal(strcmp(uci_get_server_item(item - 1), ntp_server), 0);
}

void test_time_set_enable(UNUSED void** state) {
    assert_true(uci_get_enable());
    assert_true(tr_181_get_enable());

    time_config_set_enable(false);

    assert_false(uci_get_enable());
    assert_false(tr_181_get_enable());

    time_config_set_enable(true);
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