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
#include <debug/sahtrace.h>
#include "uci.h"

#include <amxp/amxp.h>
#include <amxd/amxd_types.h>
#include <amxb/amxb.h>
#include <stdio.h>
#include <stdlib.h>
#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>
#include "mod_time_chrony.h"
#include "mod_time_uci.h"
#include "chrony.h"
#include "chronyc.h"
#include "service.h"
#include "utils.h"
#include "sequential.h"

#define ME "mod-chrony-ntpd"

static int service_terminate(UNUSED const char* function_name,
                             UNUSED amxc_var_t* args,
                             UNUSED amxc_var_t* ret) {
    ntp_daemon_service_terminate();
    return 0;
}

static int service_state(UNUSED const char* function_name,
                         UNUSED amxc_var_t* args,
                         amxc_var_t* ret) {
    return ntp_state_get_sync_params(ret);
}

static int daemon_init(UNUSED const char* function_name,
                       UNUSED amxc_var_t* args,
                       UNUSED amxc_var_t* ret) {
    return chrony_init();
}
static int service_running(UNUSED const char* function_name,
                           UNUSED amxc_var_t* args,
                           UNUSED amxc_var_t* ret) {
    return ntp_daemon_service_running() ? 0 : -1;
}


/**
 * @brief Updates the NTP configuration and manages service restarts if needed.
 *
 * This function checks whether the NTP daemon is running, determines if the
 * configuration has changed, and decides whether to restart the daemon or
 * the sequential mode accordingly.
 *
 * @param[in] function_name Name of the function (unused).
 * @param[in] args Input arguments, expected at least to contain "Time.sequential_mode" and "Time.enable" as booleans.
 * @param[out] ret Output variable, may be used to store results of config alignment.
 *
 * @retval  0 Success.
 * @retval -1 Failure (e.g., config alignment or apply failed).
 */
static int update_ntp_config(UNUSED const char* function_name,
                             amxc_var_t* args,
                             amxc_var_t* ret) {
    int retval = 0;
    int config_changed = 0;
    bool update_needed = false;
    // Fetch whether sequential mode is enabled or disabled, and enable it.
    bool sequential_mode_enable = GETP_BOOL(args, "Time.sequential_mode");

    // Enable or disable it. Note that the sequential configuration itself will be updated in align_config().
    sequential_enable(sequential_mode_enable);

    if(sequential_is_running()) {
        // Stop sequential mode if it's currently running.
        // It will be restarted after its configuration is updated, if enabled.
        SAH_TRACEZ_INFO(ME, "Sequential mode running, stop it (mode will need a res-tarted = %s)",
                        sequential_mode_enable ? "true":"false");
        sequential_stop();
        update_needed = true;
    }

    if(!ntp_daemon_service_running()) {
        SAH_TRACEZ_INFO(ME, "Daemon not running: forcing, restart is needed");
        update_needed = true;
    }

    config_changed = align_config(args, ret);
    SAH_TRACEZ_INFO(ME, "Align config <- %d", config_changed);
    if(config_changed < 0) {
        SAH_TRACEZ_ERROR(ME, "Align chrony config failed");
        retval = -1;
    } else if(config_changed > 0) {
        SAH_TRACEZ_INFO(ME, "Align config changedm, restart is needed");
        update_needed = true;
    }

    if(update_needed == true) {
        SAH_TRACEZ_INFO(ME, "Restart needed, apply config (start or restart deamon)u");
        if(!apply_config(GETP_BOOL(args, "Time.enable"))) {
            SAH_TRACEZ_ERROR(ME, "apply_config config failed");
            // Update retval only on failure to preserve the original error.
            retval = -1;
        }
    }

    if(sequential_is_enabled()) {
        /* Although config changes are not expected in sequential mode, a restart is still required */
        SAH_TRACEZ_INFO(ME, "Sequential mode has been enable, start it");
        sequential_start();
    }

    return retval;
}

static int reload_sources(UNUSED const char* function_name,
                          amxc_var_t* args,
                          UNUSED amxc_var_t* ret) {
    bool onoff = GET_BOOL(args, "onoff");
    bool sequential_mode_enable = GETP_BOOL(args, "Time.sequential_mode");

    if(sequential_mode_enable) {
        sequential_enable(true);
        apply_config(GETP_BOOL(args, "Time.enable"));
        sequential_start();
    } else {
        uint32_t sources = 0;
        when_false(ntp_daemon_service_running(), exit);

        chronyc_cmd_onoffline(onoff);
        when_false(onoff, exit);
        if((chronyc_cmd_nsources(&sources) != 0) || (sources == 0)) {
            SAH_TRACEZ_INFO(ME, "(Re)applying the chronyd config");
            apply_config(true);
        } else {
            chronyc_cmd_reload();
            chronyc_cmd_refresh();
        }
    }

exit:
    return 0;
}

static int get_ntp_server(UNUSED const char* function_name,
                          amxc_var_t* args,
                          amxc_var_t* ret) {
    const char* address = GET_CHAR(args, "address");
    return ntp_state_get_sync_server(ret, address);
}

/**
 * @brief Computes the absolute difference between two 32-bit unsigned integers.
 *
 * This function returns the non-negative difference between `a` and `b`.
 * It avoids integer underflow by comparing the values and subtracting the smaller from the larger.
 *
 * @param a First 32-bit unsigned integer.
 * @param b Second 32-bit unsigned integer.
 * @return The absolute difference between `a` and `b`.
 */
static inline uint32_t uint32_abs_diff(uint32_t a, uint32_t b) {
    return (a > b) ? (a - b) : (b - a);
}

/**
 * @brief Finds the closest supported NTP sync interval to a given value.
 *
 * This function takes an input interval value from the `args` parameter and
 * determines the closest supported interval from a predefined, ordered list of
 * intervals. If the input value is zero or not provided, the default interval
 * of 64 is used.
 *
 * The result is returned in the `ret` parameter as a hashtable with the key
 * `"closest_interval"` mapped to the selected value.
 *
 * @param[in] function_name Unused parameter (for compatibility or logging).
 * @param[in] args A variant containing the input interval under the key `"interval"`.
 *                 The type must be `uint32_t`.
 * @param[out] ret A variant that will be set to a hashtable containing the result
 *                 under the key `"closest_interval"`.
 *
 * @retval 0 if the closest interval was successfully determined and stored in `ret`.
 * @retval -1 if `ret` is NULL or the operation failed.
 *
 * @note The list of supported intervals is:
 *       64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536, 131072.
 *       see: see: https://chrony-project.org/doc/4.0/chrony.conf.html for more details
 *
 * @note The function rounds down in case the input value is exactly halfway
 * between two supported intervals (i.e., it chooses the lower interval).
 *
 * @warning The caller must ensure `ret` is a valid pointer.
 */
static int get_closest_supported_ntp_sync_interval(UNUSED const char* function_name,
                                                   amxc_var_t* args,
                                                   amxc_var_t* ret) {

    static const uint32_t supported_ordered_intervals[] = { 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536, 131072};
    static const size_t num_values = sizeof(supported_ordered_intervals) / sizeof(supported_ordered_intervals[0]);

    int retval = -1;
    uint32_t interval = 0;
    uint32_t closest_interval = 0;
    uint32_t min_diff = 0;

    when_null(ret, exit);

    interval = GET_UINT32(args, "interval");
    if(interval == 0) {
        closest_interval = supported_ordered_intervals[0]; // default value is 64
        retval = 0;
        goto exit;
    }

    closest_interval = supported_ordered_intervals[0];
    min_diff = uint32_abs_diff(interval, supported_ordered_intervals[0]);

    for(size_t i = 1; i < num_values; ++i) {
        uint32_t diff = uint32_abs_diff(interval, supported_ordered_intervals[i]);
        if(diff < min_diff) {
            min_diff = diff;
            closest_interval = supported_ordered_intervals[i];
        } else {
            break;
        }
    }

    retval = 0;

exit:
    if(retval == 0) {
        amxc_var_set_type(ret, AMXC_VAR_ID_HTABLE);
        amxc_var_add_key(uint32_t, ret, "closest_interval", closest_interval);
    }

    return retval;
}

static AMXM_CONSTRUCTOR chrony_uci_module_start(void) {
    amxm_shared_object_t* so = amxm_so_get_current();
    amxm_module_t* mod = NULL;

    amxm_module_register(&mod, so, MOD_TIME_CTRL);
    amxm_module_add_function(mod, "update-ntp-config", update_ntp_config);
    amxm_module_add_function(mod, "reload-sources", reload_sources);
    amxm_module_add_function(mod, "init-daemon", daemon_init);
    amxm_module_add_function(mod, "service-running", service_running);
    amxm_module_add_function(mod, "service-terminate", service_terminate);
    amxm_module_add_function(mod, "service-state", service_state);
    amxm_module_add_function(mod, "get-ntp-server", get_ntp_server);
    amxm_module_add_function(mod, "get-closest-supported-ntp_sync-interval", get_closest_supported_ntp_sync_interval);

    sequential_init();
    return 0;
}

static AMXM_DESTRUCTOR chrony_uci_module_stop(void) {
    sequential_exit();
    return 0;
}
