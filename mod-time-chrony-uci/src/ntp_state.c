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
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#include "mod_time_chrony.h"
#include "chronyc.h"

#define ME "mod-chrony-ntpd"

int ntp_state_get_sync_params(amxc_var_t* ret) {
    int res = -1;
    double offset = 0;
    uint16_t leap_status = 0;
    const char* address = NULL;
    amxc_ts_t* ref_time = {0};
    ntp_sync_state_t state = Error;
    amxc_var_t result;
    amxc_var_init(&result);
    amxc_var_set_type(&result, AMXC_VAR_ID_HTABLE);

    when_failed_trace(chronyc_cmd_tracking(&result), exit, ERROR,
                      "Failed to get tracking command reply");
    res = 0;
    leap_status = amxc_var_dyncast(uint16_t, GET_ARG(&result, "leap_status"));
    SAH_TRACEZ_INFO(ME, "leap_status %u", leap_status);

    state = (leap_status == LEAP_Unsynchronised) ? Unsynchronized : Synchronized;
    when_true(state == Unsynchronized, exit);

    address = GET_CHAR(&result, "address");
    when_str_empty(address, exit);

    amxc_var_add_key(cstring_t, ret, "address", address);

    offset = amxc_var_dyncast(double, GET_ARG(&result, "offset"));
    amxc_var_add_key(double, ret, "offset", offset);

    ref_time = amxc_var_dyncast(amxc_ts_t, GET_ARG(&result, "ref_time"));
    amxc_var_add_key(amxc_ts_t, ret, "ref_time", ref_time);

exit:
    amxc_var_add_key(uint16_t, ret, "state", state);
    amxc_var_clean(&result);
    free(ref_time);
    return res;
}

int ntp_state_get_sync_server(amxc_var_t* ret, const char* address) {
    int res = -1;
    const char* server = NULL;
    amxc_var_t result;
    amxc_var_init(&result);
    amxc_var_set_type(&result, AMXC_VAR_ID_HTABLE);

    when_null(ret, cleanup);
    when_str_empty(address, exit);

    when_failed_trace(chronyc_cmd_ntp_source_name(&result, address), exit, ERROR,
                      "Failed to get ntp_source_name command reply");

    server = GET_CHAR(&result, "source");
    res = 0;

exit:
    amxc_var_add_key(cstring_t, ret, "server", server ? server : "");
cleanup:
    amxc_var_clean(&result);
    return res;
}

