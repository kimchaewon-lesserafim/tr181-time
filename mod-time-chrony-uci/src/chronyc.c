/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2025 SoftAtHome
**
** Redistribution and use in source and binary forms, with or without modification,
** are permitted provided that the following conditions are met:
**
** 1. Redistributions of source code must retain the above copyright notice,
** this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above copyright notice,
** this list of conditions and the following disclaimer in the documentation
** and/or other materials provided with the distribution.
**
** Subject to the terms and conditions of this license, each copyright holder
** and contributor hereby grants to those receiving rights under this license
** a perpetual, worldwide, non-exclusive, no-charge, royalty-free, irrevocable
** (except for failure to satisfy the conditions of this license) patent license
** to make, have made, use, offer to sell, sell, import, and otherwise transfer
** this software, where such license applies only to those patent claims, already
** acquired or hereafter acquired, licensable by such copyright holder or contributor
** that are necessarily infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright holders and
** non-copyrightable additions of contributors, in source or binary form) alone;
** or
**
** (b) combination of their Contribution(s) with the work of authorship to which
** such Contribution(s) was added by such copyright holder or contributor, if,
** at the time the Contribution is added, such addition causes such combination
** to be necessarily infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any copyright
** holder or contributor is granted under this license, whether expressly, by
** implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
** AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
** IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
** ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE
** LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
** DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
** SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
** CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
** OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
** USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/

#include <string.h>
#include <unistd.h>
#include <errno.h>

#include <amxc/amxc.h>
#include <amxp/amxp.h>
#include <amxc/amxc_macros.h>

#include "utils.h"

#include "chronyc.h"
#include "command_exec.h"

#define ME "chronyc"

#define CHRONYC_TIMEOUT_MS 80

#define CMD_TRACKING_REFERENCE_ID_CSV_LIST_INDEX             0  // C38DBEBE,
#define CMD_TRACKING_IP_ADDRESS_CSV_LIST_INDEX               1  // 195.141.190.190,
#define CMD_TRACKING_STRATUM_CSV_LIST_INDEX                  2  // 2,
#define CMD_TRACKING_REF_TIME_UTC_CSV_LIST_INDEX             3  // 1743064419.747487069,
#define CMD_TRACKING_SYSTEM_TIME_UTC_CSV_LIST_INDEX          4  // 0.004181222,
#define CMD_TRACKING_LAST_OFFSET_UTC_CSV_LIST_INDEX          5  // 0.000121544,
#define CMD_TRACKING_RMS_OFFSET_UTC_CSV_LIST_INDEX           6  // 0.000121544,
#define CMD_TRACKING_FREQUENCY_UTC_CSV_LIST_INDEX            7  // 0.000,
#define CMD_TRACKING_RESIDUAL_FREQ_TIME_UTC_CSV_LIST_INDEX   8  // 0.000,
#define CMD_TRACKING_SKEW_CSV_LIST_INDEX                     9  // 998.695,
#define CMD_TRACKING_ROOT_DELAY_CSV_LIST_INDEX               10 // 0.013458989,
#define CMD_TRACKING_ROOT_DISPERTION_UTC_CSV_LIST_INDEX      11 // 4.022757053,
#define CMD_TRACKING_UPDATE_INTERVAL_CSV_LIST_INDEX          12 // 2.0,
#define CMD_TRACKING_LEAP_STATUS_CSV_LIST_INDEX              13 // Normal

#define CMD_SOURCES_SOURCE_MODE_CSV_LIST_INDEX               0  // ^
#define CMD_SOURCES_SOURCE_STATE_CSV_LIST_INDEX              1  // -
#define CMD_SOURCES_SOURCE_IP_ADDRESS_CSV_LIST_INDEX         2  // 95.81.173.74
#define CMD_SOURCES_SOURCE_STRATUM_CSV_LIST_INDEX            3  // 2
#define CMD_SOURCES_SOURCE_POLL_CSV_LIST_INDEX               4  // 6
#define CMD_SOURCES_SOURCE_REACHABILITY_CSV_LIST_INDEX       6  // 3
#define CMD_SOURCES_SOURCE_LAST_RX_CSV_LIST_INDEX            7  // 1
#define CMD_SOURCES_SOURCE_LAST_CSV_LIST_INDEX               8  // 0.002565564
#define CMD_SOURCES_SOURCE_SAMPLE_CSV_LIST_INDEX             9  // 0.002991189
#define CMD_SOURCES_SOURCE_TIMEOUT_CSV_LIST_INDEX            10 // 0.028021285

static const char* variant_list_get_value_at(const amxc_var_t* const list, uint8_t index) {
    const char* value_str = NULL;
    uint8_t position = 0;

    when_null_trace(list, exit, ERROR, "Input variant list is null");
    amxc_var_for_each(value, list) {
        if(position == index) {
            value_str = GET_CHAR(value, NULL);
            break;
        }
        position++;
    }
exit:
    return value_str;
}

static NTP_Leap convert_leap_status(const char* leap_status_str) {
    NTP_Leap leap_status = LEAP_Unsynchronised;

    when_str_empty(leap_status_str, exit);
    if(strcmp("Normal", leap_status_str) == 0) {
        leap_status = LEAP_Normal;
    } else if(strcmp("Insert second", leap_status_str) == 0) {
        leap_status = LEAP_InsertSecond;
    } else if(strcmp("Delete second", leap_status_str) == 0) {
        leap_status = LEAP_DeleteSecond;
    }

exit:
    return leap_status;
}

static uint32_t string_to_uint32(const char* str) {
    char* endptr = NULL;
    unsigned long value = UINT32_MAX;
    errno = 0;

    when_str_empty(str, exit);
    value = strtoul(str, &endptr, 10);
    if(endptr == str) {
        SAH_TRACEZ_ERROR(ME, "No digits were found.");
        return UINT32_MAX;
    }

    if((errno == ERANGE) || (value > UINT32_MAX)) {
        SAH_TRACEZ_ERROR(ME, "Value exceeds uint32_t range.");
        return UINT32_MAX;
    }

exit:
    return (uint32_t) value;
}

static int chronyc_cmd_reset(void) {
    int retval = -1;
    amxc_var_t stderr_var;

    SAH_TRACEZ_IN(ME);

    amxc_var_init(&stderr_var);
    retval = command_exec(CHRONYC_TIMEOUT_MS, NULL, &stderr_var, (char*) "chronyc", "reset", "sources", NULL);
    when_failed_trace(retval, exit, ERROR, "Command: chronyc reset sources - failed: %s", amxc_var_constcast(cstring_t, &stderr_var));
    retval = 0;

exit:
    amxc_var_clean(&stderr_var);
    return retval;
}

int chronyc_cmd_ntp_source_name(amxc_var_t* result, const char* ip_address) {
    int retval = -1;
    amxc_var_t stout_var;
    amxc_var_t stderr_var;
    amxc_string_t* source_name = NULL;

    SAH_TRACEZ_IN(ME);

    amxc_var_init(&stout_var);
    amxc_var_init(&stderr_var);

    when_null_trace(result, exit, ERROR, "Input parameter is null");
    when_null_trace(ip_address, exit, ERROR, "Input ip address is null");

    retval = command_exec(CHRONYC_TIMEOUT_MS, &stout_var, &stderr_var, (char*) "chronyc", "-c", "sourcename", ip_address, NULL);
    when_failed_trace(retval, exit, ERROR, "Command: chronyc -c sourcename (%s)- failed: %s", ip_address, amxc_var_constcast(cstring_t, &stderr_var));

    source_name = amxc_var_take_amxc_string_t(&stout_var);
    amxc_string_trim(source_name, NULL);

    amxc_var_add_key(cstring_t, result, "source", amxc_string_get(source_name, 0));
    retval = 0;

exit:
    SAH_TRACEZ_INFO(ME, "Command source name of %s is: %s", ip_address != NULL ? ip_address:"", source_name != NULL ? amxc_string_get(source_name, 0):"");

    amxc_var_clean(&stout_var);
    amxc_var_clean(&stderr_var);
    free(source_name);
    SAH_TRACEZ_OUT(ME);
    return retval;
}

static int parse_chrony_time_str(const char* time_str, amxc_ts_t* time) {
    int status = -1;
    int64_t seconds = 0;
    unsigned long nanoseconds = 0;

    when_str_empty(time_str, exit);
    when_null(time, exit);

    if(sscanf(time_str, "%" SCNd64 ".%09lu", &seconds, &nanoseconds) != 2) {
        goto exit;
    }

    time->sec = seconds;
    time->nsec = (int32_t) nanoseconds;
    time->offset = 0;

    status = 0;

exit:
    return status;
}

int chronyc_cmd_tracking(amxc_var_t* result) {
    int retval = -1;
    amxc_var_t stout_var;
    amxc_var_t stderr_var;
    double offset = 0;
    NTP_Leap leap_status = LEAP_Unsynchronised;
    const char* leap_status_str = NULL;
    const char* ref_time_utc_str = NULL;
    const char* offset_str = NULL;
    amxc_ts_t time_ref = {0};

    SAH_TRACEZ_IN(ME);

    amxc_var_init(&stout_var);
    amxc_var_init(&stderr_var);
    when_null_trace(result, exit, ERROR, "Input parameter is null");

    retval = command_exec(CHRONYC_TIMEOUT_MS, &stout_var, &stderr_var, (char*) "chronyc", "-c", "tracking", NULL);
    when_failed_trace(retval, exit, ERROR, "Command: chronyc -c tracking - failed: %s", amxc_var_constcast(cstring_t, &stderr_var));

    retval = -1;
    when_true_trace(amxc_var_is_null(&stout_var) || STR_EMPTY(amxc_var_constcast(cstring_t, &stout_var)),
                    exit, ERROR, "Command tracking return a empty result");

    amxc_var_cast(&stout_var, AMXC_VAR_ID_LIST);

    leap_status_str = variant_list_get_value_at(&stout_var, CMD_TRACKING_LEAP_STATUS_CSV_LIST_INDEX);
    leap_status = convert_leap_status(leap_status_str);

    amxc_var_add_key(uint16_t, result, "leap_status", leap_status);
    if(leap_status != LEAP_Unsynchronised) {
        const char* ip_addr = variant_list_get_value_at(&stout_var, CMD_TRACKING_IP_ADDRESS_CSV_LIST_INDEX);

        if(!STR_EMPTY(ip_addr)) {
            amxc_var_add_key(cstring_t, result, "address", ip_addr);
        }

        offset_str = variant_list_get_value_at(&stout_var, CMD_TRACKING_LAST_OFFSET_UTC_CSV_LIST_INDEX);
        if(!STR_EMPTY(offset_str)) {
            offset = strtod(offset_str, NULL);
            amxc_var_add_key(double, result, "offset", offset);
        }

        ref_time_utc_str = variant_list_get_value_at(&stout_var, CMD_TRACKING_REF_TIME_UTC_CSV_LIST_INDEX);
        if(parse_chrony_time_str(ref_time_utc_str, &time_ref) == 0) {
            amxc_var_add_key(amxc_ts_t, result, "ref_time", &time_ref);
        }
    }

    retval = 0;

exit:
    if((retval != 0) && (result != NULL)) {
        amxc_var_add_key(uint16_t, result, "leap_status", LEAP_Unsynchronised);
    }

    SAH_TRACEZ_INFO(ME, "Command tracking result is:");
    if(TRACE_LEVEL_INFO <= sahTraceZoneLevel(sahTraceGetZone(ME))) {
        amxc_var_log(result);
    }

    amxc_var_clean(&stout_var);
    amxc_var_clean(&stderr_var);
    SAH_TRACEZ_OUT(ME);
    return retval;
}

int chronyc_cmd_reload(void) {
    int retval = -1;
    amxc_var_t stderr_var;

    SAH_TRACEZ_IN(ME);

    amxc_var_init(&stderr_var);

    retval = command_exec(CHRONYC_TIMEOUT_MS, NULL, &stderr_var, (char*) "chronyc", "reload", "sources", NULL);
    when_failed_trace(retval, exit, ERROR, "Command: chronyc reload sources - failed: %s", amxc_var_constcast(cstring_t, &stderr_var));

    retval = 0;
exit:
    amxc_var_clean(&stderr_var);
    SAH_TRACEZ_OUT(ME);
    return retval;
}

int chronyc_cmd_refresh(void) {
    int retval = -1;
    amxc_var_t stderr_var;

    SAH_TRACEZ_IN(ME);

    amxc_var_init(&stderr_var);
    retval = command_exec(CHRONYC_TIMEOUT_MS, NULL, &stderr_var, (char*) "chronyc", "refresh", NULL);
    when_failed_trace(retval, exit, ERROR, "Command: chronyc refresh - failed: %s", amxc_var_constcast(cstring_t, &stderr_var));
    retval = 0;

exit:
    amxc_var_clean(&stderr_var);
    SAH_TRACEZ_OUT(ME);
    return retval;
}

int chronyc_cmd_onoffline(bool online) {
    int retval = -1;
    amxc_var_t stderr_var;

    SAH_TRACEZ_IN(ME);

    amxc_var_init(&stderr_var);
    retval = command_exec(CHRONYC_TIMEOUT_MS, NULL, &stderr_var, (char*) "chronyc", online ? "online":"offline", NULL);
    when_failed_trace(retval, exit, ERROR, "Command: chronyc %s - failed: %s", online ? "online":"offline", amxc_var_constcast(cstring_t, &stderr_var));

    if(!online) {
        retval = chronyc_cmd_reset();
        when_failed_trace(retval, exit, ERROR, "Failed to set chronyd offline, command reset error");
    }

    retval = 0;

exit:
    amxc_var_clean(&stderr_var);
    SAH_TRACEZ_OUT(ME);
    return retval;
}

int chronyc_cmd_nsources(uint32_t* n_sources) {
    int retval = -1;
    amxc_var_t stdout_var;
    amxc_var_t stderr_var;
    amxc_llist_t stdout_lines;
    amxc_string_t* stdout_str = NULL;
    amxc_string_split_status_t status = AMXC_STRING_SPLIT_OK;

    SAH_TRACEZ_IN(ME);

    amxc_var_init(&stdout_var);
    amxc_var_init(&stderr_var);
    amxc_llist_init(&stdout_lines);

    when_null_trace(n_sources, exit, ERROR, "Input parameter is null");

    retval = command_exec(CHRONYC_TIMEOUT_MS, &stdout_var, &stderr_var, (char*) "chronyc", "-c", "sources", NULL);
    when_failed_trace(retval, exit, ERROR, "Command: chronyc -c sources - failed: %s", amxc_var_constcast(cstring_t, &stderr_var));

    stdout_str = amxc_var_take(amxc_string_t, &stdout_var);
    status = amxc_string_split_to_llist(stdout_str, &stdout_lines, '\n');
    retval = (status == AMXC_STRING_SPLIT_OK) ? 0:-1;
    when_failed_trace(retval, exit, ERROR, "Failed to spit stdout string [%d]", status);

    *n_sources = amxc_llist_size(&stdout_lines);
    retval = 0;

exit:
    amxc_var_clean(&stdout_var);
    amxc_var_clean(&stderr_var);
    amxc_llist_clean(&stdout_lines, amxc_string_list_it_free);
    amxc_string_delete(&stdout_str);
    SAH_TRACEZ_OUT(ME);
    return retval;
}

static int extract_result_from_sources_command_csv_line(amxc_string_t* line, amxc_var_t* const result) {
    int retval = -1;
    amxc_var_t* source = NULL;
    amxc_var_t csv_line;
    const char* address = NULL;
    const char* timeout_counter = NULL;

    amxc_var_init(&csv_line);

    when_null(line, exit);
    when_null(result, exit);

    amxc_var_set(cstring_t, &csv_line, amxc_string_get(line, 0));
    amxc_var_cast(&csv_line, AMXC_VAR_ID_LIST);

    address = variant_list_get_value_at(&csv_line, CMD_SOURCES_SOURCE_IP_ADDRESS_CSV_LIST_INDEX);
    timeout_counter = variant_list_get_value_at(&csv_line, CMD_SOURCES_SOURCE_TIMEOUT_CSV_LIST_INDEX);

    source = amxc_var_add(amxc_htable_t, result, NULL);
    amxc_var_add_key(cstring_t, source, "address", address);
    amxc_var_add_key(uint32_t, source, "timeout_counter", string_to_uint32(timeout_counter));
    retval = 0;

exit:
    amxc_var_clean(&csv_line);
    return retval;
}

int chronyc_cmd_sources(amxc_var_t* result) {
    int retval = -1;
    amxc_var_t stdout_var;
    amxc_var_t stderr_var;
    amxc_llist_t stdout_lines;
    amxc_string_t* stdout_str = NULL;
    amxc_string_split_status_t status = AMXC_STRING_SPLIT_OK;

    SAH_TRACEZ_IN(ME);

    amxc_var_init(&stdout_var);
    amxc_var_init(&stderr_var);
    amxc_llist_init(&stdout_lines);

    when_null_trace(result, exit, ERROR, "Input parameter is null");

    amxc_var_set_type(result, AMXC_VAR_ID_LIST);

    retval = command_exec(CHRONYC_TIMEOUT_MS, &stdout_var, &stderr_var, (char*) "chronyc", "-c", "sources", NULL);
    when_failed_trace(retval, exit, ERROR, "Command: chronyc -c sources - failed: %s", amxc_var_constcast(cstring_t, &stderr_var));

    stdout_str = amxc_var_take(amxc_string_t, &stdout_var);
    status = amxc_string_split_to_llist(stdout_str, &stdout_lines, '\n');
    retval = (status == AMXC_STRING_SPLIT_OK) ? 0:-1;
    when_failed_trace(retval, exit, ERROR, "Failed to spit stdout string [%d]", status);

    amxc_llist_for_each(it, (&stdout_lines)) {
        when_failed_trace(extract_result_from_sources_command_csv_line(amxc_string_from_llist_it(it),
                                                                       result),
                          exit, ERROR, "Failed to parse stdout");
    }

    retval = 0;

exit:
    SAH_TRACEZ_INFO(ME, "Command sources result is:");
    if(TRACE_LEVEL_INFO <= sahTraceZoneLevel(sahTraceGetZone(ME))) {
        amxc_var_log(result);
    }

    amxc_llist_clean(&stdout_lines, amxc_string_list_it_free);
    amxc_var_clean(&stdout_var);
    amxc_var_clean(&stderr_var);
    amxc_llist_clean(&stdout_lines, amxc_string_list_it_free);
    amxc_string_delete(&stdout_str);
    SAH_TRACEZ_OUT(ME);
    return retval;
}
