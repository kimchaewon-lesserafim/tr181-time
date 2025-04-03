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
#include <debug/sahtrace.h>

#include "chrony.h"
#include "command_exec.h"

#define ME "chronyexec"

#define STDOUT_BUFFER_SIZE 2048 // That should be enough since we only use csv output for the chronyc.
                                // For "sources" command, We have an output of 292 bytes for 4 sources,
                                // so it should be more than enough.


static int string_variant_read_from_fd(const int fd, amxc_var_t* const output) {
    int ret = -1;
    static char buffer[STDOUT_BUFFER_SIZE];
    ssize_t bytes = 0;

    buffer[0] = '\0';
    when_false_trace(fd > 0, exit, ERROR, "File descriptor is not bigger than 0.");
    when_null_trace(output, exit, ERROR, "Output variant is not initialised.");

    bytes = read(fd, buffer, STDOUT_BUFFER_SIZE);
    when_true(bytes <= 0, exit);
    when_true_trace(bytes >= STDOUT_BUFFER_SIZE, exit, WARNING, "Output read on fd (%d) is truncated buffer not large enough (%zu)", fd, (size_t) STDOUT_BUFFER_SIZE);
    when_true(buffer[0] == '\0', exit);

    buffer[bytes] = 0;
    amxc_var_set_cstring_t(output, buffer);
    ret = 0;
exit:
    return ret;
}

int command_exec(int timeout_msec, amxc_var_t* const stdout_var, amxc_var_t* const stderr_var, char* cmd, ...) {
    int rv = -1;
    int retval = -1;
    int fd_stdout = 0;
    int fd_stderr = 0;
    int argc = 0;
    char** argv = NULL;
    va_list ap;
    amxp_subproc_t* subproc = NULL;

    SAH_TRACEZ_IN(ME);

    retval = amxp_subproc_new(&subproc);
    when_failed_trace(retval, exit, ERROR, "Failed to create the subprocess.");

    when_null(cmd, exit);

    va_start(ap, cmd);
    while(va_arg(ap, char*)) {
        argc++;
    }
    va_end(ap);

    argv = (char**) calloc(argc + 2, sizeof(char*));
    when_null(argv, exit);

    fd_stdout = amxp_subproc_open_fd(subproc, STDOUT_FILENO);
    fd_stderr = amxp_subproc_open_fd(subproc, STDERR_FILENO);

    va_start(ap, cmd);
    argv[0] = cmd;
    for(int i = 1; i <= argc; i++) {
        argv[i] = va_arg(ap, char*);
    }
    va_end(ap);

    rv = amxp_subproc_vstart_wait(subproc, timeout_msec, argv);
    when_failed_trace(rv, exit, ERROR, "Failed to start or wait or error for the subprocess");

    rv = amxp_subproc_get_exitstatus(subproc);
    if(rv != 0) {
        if((fd_stderr != 0) && (stderr_var != NULL)) {
            string_variant_read_from_fd(fd_stderr, stderr_var);
        }
        goto exit;
    }

    if((fd_stdout != 0) && (stdout_var != NULL)) {
        string_variant_read_from_fd(fd_stdout, stdout_var);
    }

    retval = 0;

exit:
    amxp_subproc_delete(&subproc);
    free(argv);
    return retval;
}
