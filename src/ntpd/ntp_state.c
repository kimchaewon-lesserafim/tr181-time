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

#ifdef CHRONY_BACKEND
#error  "Cannot support two NTPD backend at same time. Disable Chrony to use  NTPD"
#endif

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#include "ntp_state.h"
#include "utils.h"
#include "socket.h"
#include "ntpd/ntp_control_msg.h"

#define LEAP_INDICATOR_OFFSET (6u)
#define LEAP_INDICATOR_UNSYNC (0x3u)


ntp_sync_state_t get_sync_state(void) {
    ntp_sync_state_t state = Error;
    int sock = ntp_default_socket();
    int n = 0;
    ntp_mode_6_cmd_t ntp_msg;

    when_false(-1 != sock, exit);

    memset(&ntp_msg, 0, sizeof(ntp_mode_6_cmd_t));

    ntp_msg.header.B.version_number = 2u;
    ntp_msg.header.B.mode = 6u;
    ntp_msg.cmd_state.B.operation_code = 2u;
    ntp_msg.sequence = htons(1);


    n = send(sock, &ntp_msg, sizeof(ntp_msg), 0);
    when_false_trace(0 <= n, clean_up, ERROR, "Unable to send command to NTP daemon");

    n = wait_for_response(sock);
    when_false_trace(0 < n, clean_up, ERROR, "Select return: %s", (n == -1 ? "error" : "timeout"));

    n = recv(sock, &ntp_msg, sizeof(ntp_msg), 0);
    when_false(0 < n, clean_up, "Unable to talk with NTP daemon");

    state = is_leap_indicator_unsynchronized(ntp_msg.status) ? Unsynchronized : Synchronized;

clean_up:
    close(sock);

exit:
    return state;
}

bool is_leap_indicator_unsynchronized(uint16_t state) {
    uint8_t lower = (uint8_t) state;
    return (lower >> LEAP_INDICATOR_OFFSET) == LEAP_INDICATOR_UNSYNC;
}
