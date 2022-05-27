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
#include <debug/sahtrace.h>
#include "mod_config_uci.h"
#include "uci.h"

#define ME "mod-config-uci"
#include <amxp/amxp.h>
#include <amxd/amxd_types.h>
#include <amxb/amxb.h>

static int set_enable(UNUSED const char* function_name,
                      amxc_var_t* args,
                      amxc_var_t* ret) {
    int retval = 0;
    bool enable = GETP_BOOL(args, "parameters.Enable");

    if(enable != uci_enable_get(false, ret)) {
        retval = uci_enable_set(false, enable, ret);
    }

    return retval;
}

static int set_server_enable(UNUSED const char* function_name,
                             amxc_var_t* args,
                             amxc_var_t* ret) {

    int retval = 0;
    bool enable = GETP_BOOL(args, "parameters.Enable");

    if(enable != uci_enable_get(true, ret)) {
        retval = uci_enable_set(true, enable, ret);
    }

    return retval;
}


static int set_timezone(UNUSED const char* function_name,
                        amxc_var_t* args,
                        amxc_var_t* ret) {
    int retval = -1;
    const char* timezone = GETP_CHAR(args, "parameters.LocalTimeZone");
    when_str_empty(timezone, exit);

    retval = uci_timezone_set(timezone, ret);

exit:
    return retval;
}

static int align_tr181_with_config(UNUSED const char* function_name,
                                   UNUSED amxc_var_t* args,
                                   amxc_var_t* ret) {
    amxc_var_t temp;
    amxc_var_init(&temp);
    bool enable = uci_enable_get(false, &temp);
    bool server_enable = uci_enable_get(true, &temp);
    const char* timezone = uci_timezone_get(&temp);
    const char* servers = uci_servers_get(&temp);

    amxc_var_set_type(ret, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(bool, ret, "enable", enable);
    amxc_var_add_key(bool, ret, "enable_server", server_enable);
    amxc_var_add_key(cstring_t, ret, "timezone", timezone);
    amxc_var_add_key(cstring_t, ret, "servers", servers);

    amxc_var_clean(&temp);
    return -1;
}

static int align_with_tr181(UNUSED const char* function_name,
                            amxc_var_t* args,
                            amxc_var_t* ret) {
    int retval = -1;
    bool enable = GETP_BOOL(args, "parameters.Enable");
    const char* timezone = GETP_CHAR(args, "parameters.LocalTimeZone");
    amxc_string_t servers;
    amxc_string_t parameter;
    //amxc_string_appendf will increase the buffer
    amxc_string_init(&servers, 0);

    for(int i = 1; i < 6; i++) {
        amxc_string_init(&parameter, 0);
        when_failed(amxc_string_appendf(&parameter, "%s%d", "parameters.NTPServer", i), failed);
        when_failed(amxc_string_appendf(&servers, "%s ", GETP_CHAR(args, amxc_string_get(&parameter, 0))), failed);
        amxc_string_clean(&parameter);
    }

    //set uci values
    uci_timezone_set(timezone, ret);
    if(enable != uci_enable_get(false, ret)) {
        uci_enable_set(false, enable, ret);
    }

    retval = uci_servers_set(&servers, ret);
    amxc_string_clean(&servers);
    return retval;

failed:
    amxc_string_clean(&parameter);
    amxc_string_clean(&servers);
    return retval;
}

static int write_chrony_config(UNUSED const char* function_name,
                               amxc_var_t* args,
                               amxc_var_t* ret) {

    int retval = -1;
    retval = uci_write_chrony_config(args, ret);
    return retval;
}

static int apply_chrony_config(UNUSED const char* function_name,
                               UNUSED amxc_var_t* args,
                               UNUSED amxc_var_t* ret) {
    int retval = -1;
    retval = uci_apply_chorny_config();
    return retval;
}

static int write_ntpd_config(UNUSED const char* function_name,
                             UNUSED amxc_var_t* args,
                             UNUSED amxc_var_t* ret) {
    uci_write_chrony_config(args, ret);
    return 0;
}
static AMXM_CONSTRUCTOR uci_module_start(void) {
    amxm_shared_object_t* so = amxm_so_get_current();
    amxm_module_t* mod = NULL;

    amxm_module_register(&mod, so, MOD_TIME_CTRL);
    amxm_module_add_function(mod, "set-enable", set_enable);
    amxm_module_add_function(mod, "set-server-enable", set_server_enable);
    amxm_module_add_function(mod, "set-timezone", set_timezone);
    amxm_module_add_function(mod, "align-tr181-with-config", align_tr181_with_config);
    amxm_module_add_function(mod, "align-with-tr181", align_with_tr181);
    amxm_module_add_function(mod, "write-chrony-config-file", write_chrony_config);
    amxm_module_add_function(mod, "write-ntpd-config-file", write_ntpd_config);
    amxm_module_add_function(mod, "apply-chrony-config", apply_chrony_config);

    return 0;
}

static AMXM_DESTRUCTOR uci_module_stop(void) {

    return 0;
}
