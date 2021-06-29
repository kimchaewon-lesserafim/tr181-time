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
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <amxc/amxc.h>

#include "timezone.h"
#include "utils.h"
#include "configuration/uci_config_handler.h"

#ifndef UNIT_TEST
static const char* timezones = "/etc/amx/time-manager/timezone.dat";
static const char* system_uci_config = "/etc/config/system";
#else
static const char* timezones = "../../data/timezone.dat";
static const char* system_uci_config = "system.conf";
#endif


bool is_posix_timezone(const char* tz) {
    FILE* input;
    size_t len = 0;
    bool rc = false;
    char* line = NULL;
    ssize_t nread;

    when_null(tz, exit);

    input = fopen(timezones, "r");
    when_null(input, exit);
    while((nread = getline(&line, &len, input)) != -1) {
        if(line[nread - 1] == '\n') {
            line[nread - 1] = '\0';
        }
        if(0 == strcmp(line, tz)) {
            rc = true;
            break;
        }
    }

    fclose(input);
exit:
    free(line);
    return rc;
}


bool set_timezone(const char* tz) {
    uci_config_t systemconf;
    bool rc = uci_config_init(&systemconf, system_uci_config);

    when_failed(rc, exit);

    if(false == uci_config_load(&systemconf)) {
        SAH_TRACEZ_ERROR(ME, "Cannot parse config %s", system_uci_config);
        goto exit;
    }

    rc = uci_config_set_option(&systemconf, "system", "timezone", tz);
    when_failed(rc, exit);

    rc = uci_config_write(&systemconf);
    when_failed(rc, exit);

    rc = uci_service_reload("/etc/init.d/system", "reload");

exit:
    uci_config_cleanup(&systemconf);
    return rc;
}
