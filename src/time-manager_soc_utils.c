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

#include "time-manager_soc_utils.h"
#include <debug/sahtrace.h>
#include <amxc/amxc_variant.h>
#include <amxc/amxc_macros.h>
#include <amxm/amxm.h>

#define ME "time-manager_soc_utils"

static amxc_var_t* build_variant(amxd_object_t* object) {
    amxc_var_t* var = NULL;
    amxc_var_t* params = NULL;

    when_null(object, exit);
    when_failed(amxc_var_new(&var), exit);

    amxc_var_set_type(var, AMXC_VAR_ID_HTABLE);
    params = amxc_var_add_key(amxc_htable_t, var, "parameters", NULL);
    amxd_object_get_params(object, params, amxd_dm_access_protected);

exit:
    return var;
}

amxc_var_t* time_build_dm_variant(amxd_object_t* time) {
    amxc_var_t* var = NULL;

    when_null(time, exit);
    var = build_variant(time);

exit:
    return var;
}

amxc_var_t* time_dm_variant_append(amxd_object_t* object, amxc_var_t* var, const char* name) {
    amxc_var_t* params = NULL;

    when_str_empty(name, exit);
    when_null(object, exit);
    params = build_variant(object);
    amxc_var_add_key(amxc_htable_t, var, name, amxc_var_constcast(amxc_htable_t, params));

exit:
    amxc_var_delete(&params);
    return var;
}

amxc_var_t* time_append_custom_variant(amxc_var_t* data, amxc_var_t* var, const char* name) {
    when_str_empty(name, exit);
    amxc_var_add_key(amxc_htable_t, var, name, amxc_var_constcast(amxc_htable_t, data));

exit:
    return var;
}

int mod_time_config_execute_function(const char* function_name, const char* module, amxd_object_t* time) {
    return mod_time_execute_function(function_name, module, time, "mod-config-dummy");
}

int mod_time_ntp_execute_function(const char* function_name, const char* module, amxd_object_t* time) {
    return mod_time_execute_function(function_name, module, time, "mod-time-dummy");
}

int mod_time_execute_function(const char* function_name, const char* module, amxd_object_t* time, const char* dummy_module) {
    amxc_var_t* data = NULL;
    amxc_var_t ret;
    int retval = -1;

    amxc_var_init(&ret);

    when_str_empty(function_name, exit);
    data = time_build_dm_variant(time);

    retval = mod_time_execute(function_name, module, data, &ret, dummy_module);

exit:
    amxc_var_clean(&ret);
    amxc_var_delete(&data);
    return retval;
}

int mod_time_config_execute_custom_variant(const char* function_name, const char* module, amxc_var_t* data) {
    int retval = -1;
    when_str_empty(function_name, exit);
    when_null(data, exit);

    amxc_var_t ret;
    amxc_var_init(&ret);

    retval = mod_time_execute(function_name, module, data, &ret, "mod-config-dummy");

exit:
    amxc_var_clean(&ret);
    return retval;
}

int mod_time_execute(const char* function_name, const char* module, amxc_var_t* data, amxc_var_t* ret, const char* dummy) {
    int retval = -1;
    when_str_empty(module, dummy);

    retval = amxm_execute_function(module, MOD_TIME_CONFIG_CTRL, function_name, data, ret);
    goto exit;

dummy:
    retval = amxm_execute_function(dummy, MOD_TIME_CONFIG_CTRL, function_name, data, ret);
    if(retval != 0) {
        SAH_TRACEZ_ERROR(ME, "executing %s failed", function_name);
    }
    goto exit;

exit:
    return retval;
}
