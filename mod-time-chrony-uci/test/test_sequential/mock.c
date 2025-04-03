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
#include "mock.h"

//#define DEBUG_COMMAND_EXEC_WRAP

void uti_assert_source_correct(const char* source) {
    char ch[1000];
    FILE* fptr = fopen(ACTIVE_SOURCES_FILE, "r");
    if(fptr == NULL) {
        fail_msg("Error: %s does not exist", ACTIVE_SOURCES_FILE);
        return;
    }

    fscanf(fptr, "%[^\n]", ch);
    fclose(fptr);

    assert_string_equal(source, ch);
}

void uti_assert_source_doesnt_exist(void) {
    assert_null(fopen(ACTIVE_SOURCES_FILE, "r"));
}

int __wrap_command_exec(UNUSED int timeout_msec, amxc_var_t* const stdout_var, amxc_var_t* const stderr_var, UNUSED char* command, ...) {

#ifdef DEBUG_COMMAND_EXEC_WRAP
    fprintf(stdout, "-----------------------------------\n");
    fprintf(stdout, "In mock %s called with:\n", __FUNCTION__);
#endif
    va_list ap;
    int argc = 0;
    char** argv = NULL;
    amxc_var_t* stdout_var_out = NULL;
    amxc_var_t* stderr_var_out = NULL;
    char** expected_argv_list = NULL;

    va_start(ap, command);
    while(va_arg(ap, char*)) {
        argc++;
    }
    va_end(ap);

    argv = (char**) calloc(argc + 2, sizeof(char*));
    expected_argv_list = (char**) calloc(argc + 2, sizeof(char*));

    va_start(ap, command);
    argv[0] = command;
    for(int i = 1; i <= argc; i++) {
        argv[i] = va_arg(ap, char*);

    }
    va_end(ap);


#ifdef DEBUG_COMMAND_EXEC_WRAP
    for(int i = 0; i <= argc; i++) {
        fprintf(stdout, "    %s\n", argv[i]);
    }
#endif

    for(int i = 0; i <= argc; i++) {
        check_expected(argv[i]);
    }

    // Output parameters
    stdout_var_out = (amxc_var_t*) mock();
    stderr_var_out = (amxc_var_t*) mock();

    // Output value
    int retval = (int) mock();

    amxc_var_copy(stdout_var, stdout_var_out);
    amxc_var_copy(stderr_var, stderr_var_out);

    free(argv);
    free(expected_argv_list);

    return retval;
}


