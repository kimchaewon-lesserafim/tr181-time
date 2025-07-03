/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2025 SoftAtHome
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
#include <amxc/amxc_macros.h>

#include "common.h"
#include "mock_amxb_uci.h"
#include "test_module.h"

void test_init_daemon(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t* data;
    amxc_var_init(&ret);
    amxc_var_new(&data);

    time_create_dummy_variant(data);

    assert_int_equal(amxm_execute_function("target_module", "time-ctrl", "init-daemon", data, &ret), -1);
    handle_events();

    amxc_var_delete(&data);
    amxc_var_clean(&ret);

}

void test_service_running(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t* data;
    amxc_var_init(&ret);
    amxc_var_new(&data);

    time_create_dummy_variant(data);

    assert_int_equal(amxm_execute_function("target_module", "time-ctrl", "service-running", data, &ret), -1);
    handle_events();

    amxc_var_delete(&data);
    amxc_var_clean(&ret);
}

void test_service_terminate(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t* data;
    amxc_var_init(&ret);
    amxc_var_new(&data);

    time_create_dummy_variant(data);

    assert_int_equal(amxm_execute_function("target_module", "time-ctrl", "service-terminate", data, &ret), 0);
    handle_events();

    amxc_var_delete(&data);
    amxc_var_clean(&ret);
}

void test_service_state(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t* data;
    amxc_var_init(&ret);
    amxc_var_set_type(&ret, AMXC_VAR_ID_HTABLE);
    amxc_var_new(&data);

    time_create_dummy_variant(data);

    assert_int_equal(amxm_execute_function("target_module", "time-ctrl", "service-state", data, &ret), -1);
    uint16_t sync_state = amxc_var_dyncast(uint16_t, GET_ARG(&ret, "state"));
    assert_int_equal(sync_state, 3);
    handle_events();

    amxc_var_delete(&data);
    amxc_var_clean(&ret);
}

void test_update_ntp_config(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t* data;
    amxc_var_init(&ret);
    amxc_var_new(&data);

    time_create_dummy_variant(data);
    assert_int_equal(amxm_execute_function("target_module", "time-ctrl", "update-ntp-config", data, &ret), -1);
    handle_events();

    amxc_var_delete(&data);
    amxc_var_clean(&ret);
}


void test_get_closest_supported_ntp_sync_interval_value_default(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t data;

    amxc_var_init(&ret);

    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);

    assert_int_equal(amxm_execute_function("target_module", "time-ctrl",
                                           "get-closest-supported-ntp_sync-interval",
                                           &data, &ret), 0);
    handle_events();

    assert_int_equal(GETP_UINT32(&ret, "closest_interval"), 64);

    amxc_var_clean(&data);
    amxc_var_clean(&ret);
}

void test_get_closest_supported_ntp_sync_interval_value_match(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t data;

    amxc_var_init(&ret);

    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(int32_t, &data, "interval", 8192);

    assert_int_equal(amxm_execute_function("target_module", "time-ctrl",
                                           "get-closest-supported-ntp_sync-interval",
                                           &data, &ret), 0);
    handle_events();

    assert_int_equal(GETP_UINT32(&ret, "closest_interval"), 8192);

    amxc_var_clean(&data);
    amxc_var_clean(&ret);
}

void test_get_closest_supported_ntp_sync_interval_value_prefers_below(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t data;

    amxc_var_init(&ret);

    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(int32_t, &data, "interval", 620);

    assert_int_equal(amxm_execute_function("target_module", "time-ctrl",
                                           "get-closest-supported-ntp_sync-interval",
                                           &data, &ret), 0);
    handle_events();

    assert_int_equal(GETP_UINT32(&ret, "closest_interval"), 512);

    amxc_var_clean(&data);
    amxc_var_clean(&ret);
}

void test_get_closest_supported_ntp_sync_interval_value_prefers_above(UNUSED void** state) {
    amxc_var_t ret;
    amxc_var_t data;

    amxc_var_init(&ret);

    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(int32_t, &data, "interval", 120000);

    assert_int_equal(amxm_execute_function("target_module", "time-ctrl",
                                           "get-closest-supported-ntp_sync-interval",
                                           &data, &ret), 0);
    handle_events();

    assert_int_equal(GETP_UINT32(&ret, "closest_interval"), 131072);

    amxc_var_clean(&data);
    amxc_var_clean(&ret);
}
