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

#include <string.h>

#include "time-manager.h"
#include "client/ntp_object.h"
#include "client/ntp_state.h"
#include "ntp_daemon/service.h"

#include <amxc/amxc.h>
#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <malloc.h>

typedef struct {
    amxd_object_t* object;
    uint32_t polling_interval;
    amxp_timer_t* polling_timer;
    amxp_slot_fn_t daemon_termination_event;
} ntp_object_state_t;

static ntp_object_state_t instance = {
    .object = NULL,
    .polling_interval = SYNC_NOT_REACHED_POLL_INTERVAL,
    .polling_timer = NULL,
    .daemon_termination_event = NULL
};

static void update_timer_interval(void);


void ntp_init(amxp_slot_fn_t callback) {
    instance.object = amxd_dm_findf(time_get_dm(), "Time.");
    instance.daemon_termination_event = callback;
}

void ntp_cleanup(void) {
    instance.daemon_termination_event = NULL;
    ntp_daemon_service_terminate();
}

bool ntp_set_enable(const bool state) {
    bool rc = false;

    if((true == state) && (false == ntp_daemon_service_running())) {
        rc = true;
        (void) ntp_daemon_service_start(instance.daemon_termination_event);
    } else if(false == state) {
        rc = true;
        ntp_daemon_service_terminate();
    }
    return rc;
}

bool ntp_sync_state(ntp_sync_state_t* state) {
    uint32_t polling_interval = 0u;
    bool changed = false;
    bool is_enabled = amxd_object_get_value(bool, instance.object, "Enable", NULL);
    char* current_status_str = amxd_object_get_value(cstring_t, instance.object, "Status", NULL);
    const ntp_sync_state_t current_state = sync_state_from_string(current_status_str);

    if(true == is_enabled) {
        if(ntp_daemon_service_running()) {
            *state = get_sync_state();
        } else {
            *state = Error;
        }
    }

    if(current_state != *state) {
        polling_interval = (Synchronized == *state) ? SYNC_REACHED_POLL_INTERVAL : SYNC_NOT_REACHED_POLL_INTERVAL;
        if(polling_interval != instance.polling_interval) {
            instance.polling_interval = polling_interval;
            update_timer_interval();
        }
        changed = true;
    }
    free(current_status_str);
    return changed;
}

uint32_t ntp_sync_state_polling_interval(void) {
    return instance.polling_interval;
}

void ntp_sync_state_register_timer(amxp_timer_t* timer) {
    instance.polling_timer = timer;
}

bool ntp_get_enable(void) {
    return amxd_object_get_value(bool, instance.object, "Enable", NULL);
}

static void update_timer_interval(void) {
    if(NULL != instance.polling_timer) {
        amxp_timer_set_interval(instance.polling_timer, instance.polling_interval);
    }
}