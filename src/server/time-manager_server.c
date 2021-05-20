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
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include <amxc/amxc.h>

#include "time-manager.h"
#include "server/time-manager_server.h"
#include "server/time_server.h"
#include "utils.h"

#define OFFSET (2)

static time_app_t* app = NULL;

static char* interface_index_from_path(const char* value);

void server_init(time_app_t* time_app) {
    if(NULL != time_app) {
        app = time_app;
        (void) time_server_init();
    }
}

void server_cleanup(void) {
    if(NULL != app) {
        time_server_cleanup();
        app = NULL;
    }
}

void _server_toggle(UNUSED const char* const event_name,
                    const amxc_var_t* const event_data,
                    UNUSED void* const priv) {
    bool enable = GETP_BOOL(event_data, "parameters.Enable.to");
    time_server_set_enable(enable);
}

void _interface_added(UNUSED const char* const event_name,
                      const amxc_var_t* const event_data,
                      UNUSED void* const priv) {
    const char* name = GET_CHAR(event_data, "name");
    time_server_add_interface(name);

}

void _interface_removed(UNUSED const char* const event_name,
                        const amxc_var_t* const event_data,
                        UNUSED void* const priv) {
    const char* name = GET_CHAR(event_data, "name");
    time_server_remove_interface(name);
}

void _interface_toggle(UNUSED const char* const event_name,
                       const amxc_var_t* const event_data,
                       UNUSED void* const priv) {
    amxc_var_t* path = amxc_var_get_path(event_data, "path", AMXC_VAR_FLAG_DEFAULT);
    char* index = NULL;
    bool enable = GETP_BOOL(event_data, "parameters.Enable.to");

    when_null(path, exit);

    index = interface_index_from_path(amxc_var_constcast(cstring_t, path));
    when_null(index, exit);

    time_server_set_intf_enable(index, enable);

exit:
    free(index);
}

void _interface_update(UNUSED const char* const event_name,
                       const amxc_var_t* const event_data,
                       UNUSED void* const priv) {
    amxc_var_t* path = amxc_var_get_path(event_data, "path", AMXC_VAR_FLAG_DEFAULT);
    char* index = NULL;
    const char* interface = GETP_CHAR(event_data, "parameters.Interface.to");

    when_null(path, exit);
    when_null(interface, exit);

    index = interface_index_from_path(amxc_var_constcast(cstring_t, path));
    when_null(index, exit);

    time_server_update_intf(index, interface);

exit:
    free(index);
}


static char* interface_index_from_path(const char* value) {
    amxc_string_t path;
    amxc_llist_t items;
    char* index = NULL;

    when_null(value, exit);

    amxc_string_init(&path, 0);
    amxc_llist_init(&items);

    amxc_string_set(&path, value);

    if(AMXC_STRING_SPLIT_OK == amxc_string_split_to_llist(&path, &items, '.')) {
        const char* item = amxc_string_get_text_from_llist(&items, amxc_llist_size(&items) - OFFSET);
        if(NULL != item) {
            int len = strlen(item);
            index = (char*) calloc(len + 1, sizeof(char));
            strcpy(index, item);
        }
    }

    amxc_string_clean(&path);
    amxc_llist_clean(&items, amxc_string_list_it_free);

exit:
    return index;
}