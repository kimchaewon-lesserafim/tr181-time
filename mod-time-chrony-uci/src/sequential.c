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

#include "sequential.h"
#include "chronyc.h"
#include <math.h>

#define ME "sequential"
#define MAX_LINE_LENGTH 2048
#define POLL_MINVALUE 64
#define POLL_MAXVALUE 131072
#define UNSYNCHRONISED 3

#define SERVER_POLICY "Server"
#define IPV4_POLICY "IPv4"
#define IPV6_POLICY "IPv6"

typedef struct _ntp_sync_interval_t {
    uint32_t value;
    uint8_t log2value;
} ntp_sync_interval_t;

static bool _sequential_mode = false;
static bool _sequential_is_running = false;
static uint32_t _sequential_mode_timeout = 0;
static uint32_t _retry_interval = 0;
static uint32_t _ntp_retry_min_interval = 0;
static uint32_t _ntp_retry_max_interval = 0;
static uint32_t _ntp_retry_interval_multiplier = 0;
static ntp_sync_interval_t _ntp_sync_interval = {.value = 64, .log2value = 6};
static amxp_timer_t* _ntp_retry_timer = NULL;
static amxp_timer_t* _reload_delay_timer = NULL;
static amxp_timer_t* _sync_check_timer = NULL;
static amxc_llist_t _sources;
static amxc_llist_it_t* _source_in_use_it = NULL; // iterator of the source currently used
static amxc_llist_t _policies;
static amxc_llist_it_t* _policy_in_use_it = NULL;

static void sync_check(uint32_t value) {
    SAH_TRACEZ_INFO(ME, "Sync check within [%ums]", value);
    amxp_timer_start(_sync_check_timer, value);
}

static void update_ntp_sync_interval(uint32_t value) {
    if(value < POLL_MINVALUE) {
        SAH_TRACEZ_ERROR(ME, "%u lower than min value %u", value, POLL_MINVALUE);
        value = POLL_MINVALUE;
    } else if(value > POLL_MAXVALUE) {
        SAH_TRACEZ_ERROR(ME, "%u higher than max value %u", value, POLL_MAXVALUE);
        value = POLL_MAXVALUE;
    }

    _ntp_sync_interval.value = value;
    _ntp_sync_interval.log2value = log2(value);

    SAH_TRACEZ_INFO(ME, "ntp sync interval set to %u(%u)", _ntp_sync_interval.value, _ntp_sync_interval.log2value);
}

static void reset_sequential_policy(void) {
    SAH_TRACEZ_IN(ME);
    const char* first_policy = NULL;
    amxc_llist_it_t* first_source_it = amxc_llist_get_first(&_sources);
    amxc_llist_it_t* first_policy_it = amxc_llist_get_first(&_policies);

    // if we are not on the highest priority source then reset the sequential mode
    when_false(_source_in_use_it == first_source_it, reset);

    // if we are on the highest priority source and policy then don't reset the sequential mode
    when_true(_policy_in_use_it == first_policy_it, exit);

    first_policy = amxc_string_get(amxc_llist_it_get_data(first_policy_it, amxc_string_t, it), 0);
    when_true_trace(first_policy == NULL, exit, ERROR, "First policy element null");
    when_true((strcmp(first_policy, SERVER_POLICY) == 0) && (_policy_in_use_it == amxc_llist_it_get_next(first_policy_it)), exit);

reset:
    SAH_TRACEZ_INFO(ME, "Reset the sequential mode");
    _source_in_use_it = NULL;
    _policy_in_use_it = NULL;
exit:
    SAH_TRACEZ_OUT(ME);
}

static bool is_ntp_synchronised(void) {
    bool is_sync = false;
    amxc_var_t tracking_result;
    amxc_var_t sources_result;
    uint32_t leap_status = 0;
    bool all_sources_timeout = true;

    amxc_var_init(&tracking_result);
    amxc_var_set_type(&tracking_result, AMXC_VAR_ID_HTABLE);

    amxc_var_init(&sources_result);
    amxc_var_set_type(&sources_result, AMXC_VAR_ID_LIST);

    when_failed_trace(chronyc_cmd_tracking(&tracking_result), exit, ERROR, "Failed to get tracking result");
    when_failed_trace(chronyc_cmd_sources(&sources_result), exit, ERROR, "Failed to get tracking result");

    leap_status = GET_UINT32(&tracking_result, "leap_status");

    amxc_var_for_each(source, &sources_result) {
        if(GET_UINT32(source, "timeout_counter") == 0) {
            SAH_TRACEZ_INFO(ME, "at least one source %s is still valid", GET_CHAR(source, "address"));
            all_sources_timeout = false;
            break;
        }
    }

    SAH_TRACEZ_INFO(ME, "leap status [%u] - all sources timeout [%s]", leap_status, all_sources_timeout ? "yes" : "no");
    if((leap_status != UNSYNCHRONISED) && (all_sources_timeout == false)) {
        is_sync = true;
        _retry_interval = 0;
        reset_sequential_policy();
    }

exit:
    amxc_var_clean(&tracking_result);
    amxc_var_clean(&sources_result);
    return is_sync;
}

static const char* get_source_type(const char* source) {
    return strstr(source, ".pool.") != NULL ? "pool" : "server";
}

/**
 * @brief Enables or disables the sequential mode.
 *
 * Sets the internal state that tracks whether sequential mode is enabled or not.
 *
 * @param state Set to `true` to enable sequential mode, or `false` to disable it.
 */
void sequential_enable(bool state) {
    _sequential_mode = state;
}

/**
 * @brief Configures the sequential mode using the provided variant data.
 *
 * This function updates the sequentiall mode time server configuration based on the values
 * contained in the given variant.
 *
 * @param data Pointer to a amxc_var_t holding the configuration data.
 */
void sequential_configure(amxc_var_t* data) {
    SAH_TRACEZ_IN(ME);
    _retry_interval = 0;
    amxc_var_t* time_clients = NULL;

    amxc_llist_clean(&_sources, amxc_string_list_it_free);
    _source_in_use_it = NULL;
    amxc_llist_init(&_sources);

    amxc_llist_clean(&_policies, amxc_string_list_it_free);
    _policy_in_use_it = NULL;
    amxc_llist_init(&_policies);

    amxc_string_t sequential_mode_policy;
    amxc_string_init(&sequential_mode_policy, 0);
    amxc_string_set(&sequential_mode_policy, GETP_CHAR(data, "Time.sequential_mode_policy"));
    amxc_string_split_to_llist(&sequential_mode_policy, &_policies, ',');
    amxc_string_clean(&sequential_mode_policy);

    _sequential_mode = GETP_BOOL(data, "Time.sequential_mode");
    _sequential_mode_timeout = GETP_UINT32(data, "Time.sequential_mode_timeout");
    update_ntp_sync_interval(GETP_UINT32(data, "Time.ntp_sync_interval"));
    _ntp_retry_min_interval = GETP_UINT32(data, "Time.ntp_retry_min_interval");
    _ntp_retry_max_interval = GETP_UINT32(data, "Time.ntp_retry_max_interval");
    _ntp_retry_interval_multiplier = GETP_UINT32(data, "Time.ntp_retry_interval_multiplier");

    time_clients = GET_ARG(data, "Clients");
    amxc_var_for_each(client, time_clients) {
        bool enable = GET_BOOL(client, "enable");
        if(enable == true) {
            bool iburst = GET_BOOL(client, "iburst");
            int32_t ipversion = GET_INT32(client, "ipversion");
            amxc_var_t* client_sources = GET_ARG(client, "servers");
            amxc_var_for_each(source, client_sources) {
                amxc_string_t tmp;
                amxc_string_init(&tmp, 64);
                amxc_string_appendf(&tmp, "%s %s", get_source_type(GET_CHAR(source, NULL)), GET_CHAR(source, NULL));
                if(iburst == true) {
                    amxc_string_appendf(&tmp, " %s", "iburst");
                }
                if(ipversion == 4) {
                    amxc_string_appendf(&tmp, " %s", "ipv4");
                } else if(ipversion == 6) {
                    amxc_string_appendf(&tmp, " %s", "ipv6");
                }
                amxc_string_appendf(&tmp, " minpoll %d", _ntp_sync_interval.log2value);
                amxc_string_appendf(&tmp, " maxpoll %d", _ntp_sync_interval.log2value);
                amxc_llist_add_string(&_sources, amxc_string_get(&tmp, 0));
                amxc_string_clean(&tmp);
            }
        }
    }

    SAH_TRACEZ_OUT(ME);
}

static bool is_current_source(const char* source) {

    bool res = false;
    char current[MAX_LINE_LENGTH + 1];
    FILE* fptr = fopen(ACTIVE_SOURCES_FILE, "r");
    when_true(fptr == NULL, exit);

    when_true(fgets(current, sizeof(current), fptr) == NULL, exit);

    current[MAX_LINE_LENGTH] = 0;
    unsigned int len = strlen(current);
    if(len && (current[len - 1] == '\n')) {
        current[len - 1] = 0;
    }

    res = (strcmp(source, current) == 0);

exit:
    if(fptr != NULL) {
        fclose(fptr);
    }
    return res;
}

static void chrony_reload_source(const char* source) {
    SAH_TRACEZ_IN(ME);
    FILE* fptr = NULL;

    when_str_empty_trace(source, exit, ERROR, "Source null or empty");

    SAH_TRACEZ_APP_INFO(ME, "Reload source: %s", source);

    /* if we want to reload the same source, we need first to reload an empty source file. */
    if(is_current_source(source) == true) {
        SAH_TRACEZ_APP_INFO(ME, "Reset source list before reloading the same source");
        remove(ACTIVE_SOURCES_FILE);
        if(chronyc_cmd_reload() != 0) {
            SAH_TRACEZ_ERROR(ME, "Failed to reload sources");
        }
    }

    fptr = fopen(ACTIVE_SOURCES_FILE, "w");
    when_null_trace(fptr, exit, ERROR, "Failed to open %s", ACTIVE_SOURCES_FILE);

    /* update *.sources file */
    fprintf(fptr, "%s\n", source);
    fclose(fptr);

    /* ask chrony daemon to Re-read *.sources files */
    if(chronyc_cmd_reload() != 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to reload sources");
    }

exit:
    SAH_TRACEZ_OUT(ME);
}

static void policy_server_get_next(void) {
    _source_in_use_it = amxc_llist_it_get_next(_source_in_use_it);
    if(_source_in_use_it == NULL) {
        _policy_in_use_it = NULL;
    }
}

static void policy_server_ip_get_next(void) {
    _policy_in_use_it = amxc_llist_it_get_next(_policy_in_use_it);
    if(_policy_in_use_it == NULL) {
        /* if it's the end of policy list then loop on sources */
        _source_in_use_it = amxc_llist_it_get_next(_source_in_use_it);
        if(_source_in_use_it) {
            _policy_in_use_it = amxc_llist_it_get_next(amxc_llist_get_first(&_policies));
        }
    }
}

static void policy_ip_get_next(void) {
    _source_in_use_it = amxc_llist_it_get_next(_source_in_use_it);
    if(_source_in_use_it == NULL) {
        /* if it's the end of sources list then loop on policies */
        _policy_in_use_it = amxc_llist_it_get_next(_policy_in_use_it);
        if(_policy_in_use_it) {
            _source_in_use_it = amxc_llist_get_first(&_sources);
        }
    }
}

static void policy_init(const amxc_string_t* first_policy) {
    _policy_in_use_it = amxc_llist_get_first(&_policies);
    _source_in_use_it = amxc_llist_get_first(&_sources);
    /* if the first priority element is "Server", we need to start from the next one if it exists */
    if((strcmp(amxc_string_get(first_policy, 0), SERVER_POLICY) == 0) && (amxc_llist_it_get_next(_policy_in_use_it) != NULL)) {
        _policy_in_use_it = amxc_llist_it_get_next(_policy_in_use_it);
    }
}

static int policy_get_next(void) {
    int ret = -1;
    amxc_string_t* first_policy = NULL;
    amxc_string_t* policy_in_use = NULL;

    if(amxc_llist_is_empty(&_policies) == true) {
        SAH_TRACEZ_APP_INFO(ME, "Policy's list empty, do nothing");
        goto exit;
    }

    if(amxc_llist_is_empty(&_sources) == true) {
        SAH_TRACEZ_APP_INFO(ME, "Source's list empty, do nothing");
        goto exit;
    }

    first_policy = amxc_llist_it_get_data(amxc_llist_get_first(&_policies), amxc_string_t, it);
    when_true_trace(amxc_string_is_empty(first_policy), exit, ERROR, "First policy element null or empty");

    if(_policy_in_use_it) {
        policy_in_use = amxc_llist_it_get_data(_policy_in_use_it, amxc_string_t, it);
        when_true_trace(amxc_string_is_empty(policy_in_use), exit, ERROR, "Policy element null or empty");

        /* if SequentialModePolicy="Server" */
        if(strcmp(amxc_string_get(policy_in_use, 0), SERVER_POLICY) == 0) {
            policy_server_get_next();
        } else if(strcmp(amxc_string_get(first_policy, 0), SERVER_POLICY) == 0) {
            /* if SequentialModePolicy="Server,IPvX,IPvY" */
            policy_server_ip_get_next();
        } else {
            /* if SequentialModePolicy="IPvX,IPvY" */
            policy_ip_get_next();
        }
    } else {
        policy_init(first_policy);
    }

    ret = 0;

exit:
    return ret;
}

static void policy_configure(const char* policy, amxc_string_t* source) {
    SAH_TRACEZ_IN(ME);
    const char* old = NULL;
    const char* new = NULL;

    when_str_empty_trace(policy, exit, ERROR, "policy null or empty");
    when_true_trace(amxc_string_is_empty(source), exit, ERROR, "source null or empty");

    SAH_TRACEZ_APP_INFO(ME, "Configure policy '%s'", policy);

    if(strcmp(policy, SERVER_POLICY) == 0) {
        goto exit;
    }

    old = (strcmp(policy, IPV4_POLICY) == 0) ? " ipv6" : " ipv4";
    new = (strcmp(policy, IPV4_POLICY) == 0) ? " ipv4" : " ipv6";

    SAH_TRACEZ_APP_INFO(ME, "Remove '%s' from source '%s'", old, amxc_string_get(source, 0));
    amxc_string_replace(source, old, "", UINT32_MAX);
    if(amxc_string_search(source, new, 0) == -1) {
        SAH_TRACEZ_APP_INFO(ME, "Add '%s' to source '%s'", new, amxc_string_get(source, 0));
        amxc_string_append(source, new, strlen(new));
    }

exit:
    SAH_TRACEZ_OUT(ME);
}

static void active_sources_reload(void) {
    SAH_TRACEZ_IN(ME);
    amxc_string_t* source_in_use = NULL;
    amxc_string_t* policy_in_use = NULL;

    /* stop timers that could trigger a reload */
    amxp_timer_stop(_reload_delay_timer);
    amxp_timer_stop(_sync_check_timer);
    amxp_timer_stop(_ntp_retry_timer);

    if(policy_get_next() != 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to find the sequential next step");
        _source_in_use_it = NULL;
        _policy_in_use_it = NULL;
        goto exit;
    }

    if(_policy_in_use_it == NULL) {
        remove(ACTIVE_SOURCES_FILE);
        if(chronyc_cmd_reload() != 0) {
            SAH_TRACEZ_ERROR(ME, "Failed to reload sources");
        }

        if(_retry_interval > 0) {
            _retry_interval = _retry_interval * _ntp_retry_interval_multiplier / 1000;
        } else {
            _retry_interval = _ntp_retry_min_interval;
        }

        if(_retry_interval > _ntp_retry_max_interval) {
            _retry_interval = _ntp_retry_max_interval;
        }

        SAH_TRACEZ_APP_INFO(ME, "Last policy has been used, retry within %u seconds", _retry_interval);
        amxp_timer_start(_ntp_retry_timer, _retry_interval * 1000);
        goto exit;
    }

    policy_in_use = amxc_llist_it_get_data(_policy_in_use_it, amxc_string_t, it);
    source_in_use = amxc_llist_it_get_data(_source_in_use_it, amxc_string_t, it);

    policy_configure(amxc_string_get(policy_in_use, 0), source_in_use);
    chrony_reload_source(amxc_string_get(source_in_use, 0));
    sync_check(_sequential_mode_timeout);
exit:
    SAH_TRACEZ_OUT(ME);
}

/**
 * @brief Checks whether the sequential mode is enabled.
 *
 * This function returns if sequential mode is enabled.
 *
 * @retval true  if sequential mode is enabled.
 * @retval false if sequential mode is disabled.
 */
bool sequential_is_enabled(void) {
    SAH_TRACEZ_IN(ME);
    SAH_TRACEZ_APP_INFO(ME, "Sequential mode is enabled: %s", _sequential_mode ? "true":"false");
    return _sequential_mode;
    SAH_TRACEZ_OUT(ME);
}

/**
 * @brief Checks whether the sequential mode is currently running.
 *
 * This function returns the current state of the sequential mode.
 *
 * @retval true  if sequential mode is running.
 * @retval false if sequential mode is not running.
 */
bool sequential_is_running(void) {
    SAH_TRACEZ_IN(ME);
    SAH_TRACEZ_APP_INFO(ME, "Sequential mode is running: %s", _sequential_is_running ? "true":"false");
    return _sequential_is_running;
    SAH_TRACEZ_OUT(ME);
}

void sequential_start(void) {
    SAH_TRACEZ_IN(ME);
    SAH_TRACEZ_APP_INFO(ME, "Timeout[%u] SyncInterval [%us (%u)] - RetryMinimumWaitInterval [%us], RetryMaximumWaitInterval [%us], RetryIntervalMultiplier [%u]",
                        _sequential_mode_timeout, _ntp_sync_interval.value, _ntp_sync_interval.log2value, _ntp_retry_min_interval, _ntp_retry_max_interval, _ntp_retry_interval_multiplier);
    SAH_TRACEZ_APP_INFO(ME, "Sources List:");
    amxc_llist_iterate(it, &_sources) {
        amxc_string_t* source = amxc_llist_it_get_data(it, amxc_string_t, it);
        SAH_TRACEZ_APP_INFO(ME, "-> %s", amxc_string_get(source, 0));
    }
    SAH_TRACEZ_APP_INFO(ME, "Policy List:");
    amxc_llist_iterate(it, &_policies) {
        amxc_string_t* policy = amxc_llist_it_get_data(it, amxc_string_t, it);
        SAH_TRACEZ_APP_INFO(ME, "-> %s", amxc_string_get(policy, 0));
    }
    // wait for chrony daemon to be ready
    SAH_TRACEZ_APP_INFO(ME, "delay first reload for 5s");
    amxp_timer_start(_reload_delay_timer, 5000);

    _sequential_is_running = true;

    SAH_TRACEZ_OUT(ME);
}

void sequential_stop(void) {
    SAH_TRACEZ_IN(ME);
    amxp_timer_stop(_reload_delay_timer);
    amxp_timer_stop(_ntp_retry_timer);
    amxp_timer_stop(_sync_check_timer);

    _retry_interval = 0;
    _source_in_use_it = NULL;
    _policy_in_use_it = NULL;

    remove(ACTIVE_SOURCES_FILE);

    _sequential_is_running = false;

    SAH_TRACEZ_OUT(ME);
}

static void ntp_retry_timer_timeout(UNUSED amxp_timer_t* timer, UNUSED void* userdata) {
    SAH_TRACEZ_APP_INFO(ME, "NTP Retry timer expired");
    active_sources_reload();
}

static void _reload_delay_timer_timeout(UNUSED amxp_timer_t* timer, UNUSED void* userdata) {
    SAH_TRACEZ_APP_INFO(ME, "Reload delay timer expired");
    active_sources_reload();
}

static void _sync_check_timer_timeout(UNUSED amxp_timer_t* timer, UNUSED void* userdata) {
    if(is_ntp_synchronised() == false) {
        SAH_TRACEZ_APP_INFO(ME, "NTP unsynchronised");
        active_sources_reload();
    } else {
        SAH_TRACEZ_INFO(ME, "NTP synchronised");
        // check synchronisation state each _sequential_mode_timeout ms
        sync_check(_sequential_mode_timeout);
    }
}

void sequential_init(void) {
    SAH_TRACEZ_IN(ME);
    when_failed_trace(amxp_timer_new(&_ntp_retry_timer, ntp_retry_timer_timeout, NULL), exit, ERROR, "Failed to create ntp retry timer");
    when_failed_trace(amxp_timer_new(&_reload_delay_timer, _reload_delay_timer_timeout, NULL), exit, ERROR, "Failed to create reload delay timer");
    when_failed_trace(amxp_timer_new(&_sync_check_timer, _sync_check_timer_timeout, NULL), exit, ERROR, "Failed to create sync check timer");
    amxc_llist_init(&_sources);
    amxc_llist_init(&_policies);
exit:
    SAH_TRACEZ_OUT(ME);
}

void sequential_exit(void) {
    SAH_TRACEZ_IN(ME);
    amxp_timer_delete(&_ntp_retry_timer);
    amxp_timer_delete(&_reload_delay_timer);
    amxp_timer_delete(&_sync_check_timer);
    amxc_llist_clean(&_sources, amxc_string_list_it_free);
    amxc_llist_clean(&_policies, amxc_string_list_it_free);
    SAH_TRACEZ_OUT(ME);
}
