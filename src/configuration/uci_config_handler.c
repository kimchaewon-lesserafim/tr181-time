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
#include <amxp/amxp.h>

#include "utils.h"
#include "configuration/uci_config_handler.h"

#define CONFIG_RELOAD_TIMEOUT (200)

static uci_config_section_t* tmp_section = NULL;

static void uci_config_section_deleter(amxc_llist_it_t*);
static void uci_config_section_lists_deleter(const char*, amxc_htable_it_t*);
static void uci_config_section_option_deleter(amxc_llist_it_t*);

static bool uci_config_write_options(FILE*, amxc_llist_t*);
static bool uci_config_write_lists(FILE*, amxc_htable_t*);
static bool uci_config_write_list(FILE*, uci_config_list_t*, const char*);
static bool uci_config_write_stream(FILE*, const uci_config_t*);

static bool uci_config_parse_line(uci_config_t*, amxc_string_t*);
static int is_quotation(int c);

static bool uci_config_section_tmp_init(const char*, const char*);
static void uci_config_append_tmp_section(uci_config_t*);


bool uci_config_init(uci_config_t* config, const char* config_file) {
    bool rc = false;
    when_null(config, exit);
    (void) amxc_string_init(&config->config_file, 0);
    (void) amxc_llist_init(&config->sections);
    rc = (0 < amxc_string_set(&config->config_file, config_file));
exit:
    return rc;
}

bool uci_config_section_init(uci_config_section_t* section, const char* type, const char* name) {
    bool rc = false;

    when_null(section, exit);
    when_null(type, exit);

    (void) amxc_llist_init(&section->options);
    (void) amxc_htable_init(&section->lists, 0);
    (void) amxc_string_init(&section->type, 0);
    (void) amxc_string_init(&section->name, 0);

    rc = (0 < amxc_string_set(&section->type, type));
    when_failed(rc, exit);

    if(NULL != name) {
        rc = (0 < amxc_string_set(&section->name, name));
    }

exit:
    return rc;
}

bool uci_config_option_init(uci_config_option_t* item, const char* option, const char* value) {
    bool rc = false;

    when_null(item, exit);
    when_null(option, exit);
    when_null(value, exit);

    (void) amxc_string_init(&item->option, 0);
    (void) amxc_string_init(&item->value, 0);

    rc = (0 < amxc_string_set(&item->option, option));
    when_failed(rc, exit)

    rc = (0 < amxc_string_set(&item->value, value));

exit:
    return rc;
}

bool uci_config_list_init(uci_config_list_t* list, const char* key) {
    bool rc = false;

    when_null(list, exit);
    when_null(key, exit);

    (void) amxc_llist_init(&list->items);
    (void) amxc_string_init(&list->key, 0);

    rc = (0 < amxc_string_set(&list->key, key));

exit:
    return rc;
}


void uci_config_cleanup(uci_config_t* config) {
    if(NULL != config) {
        amxc_string_clean(&config->config_file);
        amxc_llist_clean(&config->sections, uci_config_section_deleter);
    }
}

void uci_config_section_cleanup(uci_config_section_t* section) {
    if(NULL != section) {
        amxc_string_clean(&section->name);
        amxc_string_clean(&section->type);
        amxc_htable_clean(&section->lists, uci_config_section_lists_deleter);
        amxc_llist_clean(&section->options, uci_config_section_option_deleter);
    }
}

void uci_config_list_cleanup(uci_config_list_t* list) {
    if(NULL != list) {
        amxc_llist_clean(&list->items, amxc_string_list_it_free);
        amxc_string_clean(&list->key);
    }
}

void uci_config_option_cleanup(uci_config_option_t* item) {
    if(NULL != item) {
        amxc_string_clean(&item->option);
        amxc_string_clean(&item->value);
    }
}

bool uci_config_add_section(uci_config_t* config, uci_config_section_t* section) {
    bool rc = false;

    when_null(section, exit);
    when_null(config, exit);

    rc = (0 == amxc_llist_append(&config->sections, &section->li_it));

exit:
    return rc;
}


bool uci_config_section_append_list(uci_config_section_t* section, uci_config_list_t* list) {
    bool rc = false;

    when_null(section, exit);
    when_null(list, exit);

    rc = (0 == amxc_htable_insert(&section->lists, amxc_string_get(&list->key, 0), &list->ht_it));

exit:
    return rc;
}
bool uci_config_section_append_option(uci_config_section_t* section, uci_config_option_t* option) {
    bool rc = false;

    when_null(section, exit);
    when_null(option, exit);

    rc = (0 == amxc_llist_append(&section->options, &option->li_it));

exit:
    return rc;
}
bool uci_config_section_add_list(uci_config_section_t* section, const char* list_item, const char* value) {
    uci_config_list_t* list = uci_config_get_list(section, list_item);
    bool rc = false;
    if(NULL == list) {
        list = (uci_config_list_t*) calloc(1, sizeof(uci_config_list_t));
        when_null(list, error);

        rc = uci_config_list_init(list, list_item);
        when_failed(rc, error);
        rc = uci_config_list_add_item(list, value);
        when_failed(rc, error);

        rc = uci_config_section_append_list(section, list);
        when_failed(rc, error);
    } else {
        rc = uci_config_list_add_item(list, value);
        when_failed(rc, exit);
    }
exit:
    return rc;
error:

    uci_config_list_cleanup(list);
    free(list);
    return false;
}

bool uci_config_section_add_option(uci_config_section_t* section, const char* option, const char* value) {
    uci_config_option_t* item = (uci_config_option_t*) calloc(1, sizeof(uci_config_option_t));

    when_null(item, error);
    when_failed(uci_config_option_init(item, option, value), cleanup);
    when_failed(uci_config_section_append_option(section, item), cleanup);

    return true;

cleanup:
    uci_config_option_cleanup(item);
error:
    free(item);
    return false;
}



bool uci_config_list_add_item(uci_config_list_t* list, const char* item) {
    bool rc = false;

    when_null(list, exit);
    when_null(item, exit);

    rc = (NULL != amxc_llist_add_string(&list->items, item));

exit:
    return rc;
}

bool uci_config_write(const uci_config_t* config) {
    FILE* output = NULL;
    bool rc = false;

    when_null(config, exit);

    output = fopen(amxc_string_get(&config->config_file, 0), "w");
    when_null(output, exit);

    rc = uci_config_write_stream(output, config);

exit:
    if(NULL != output) {
        fclose(output);
    }
    return rc;
}

bool uci_config_load(uci_config_t* config) {
    FILE* input = NULL;
    bool rc = false;
    size_t len = 0;
    ssize_t nread;
    char* line = NULL;

    when_null(config, exit);

    input = fopen(amxc_string_get(&config->config_file, 0), "r");
    when_null(input, exit);
    rc = true;
    while((nread = getline(&line, &len, input)) != -1) {
        amxc_string_t s_line;
        (void) amxc_string_init(&s_line, 0);
        (void) amxc_string_set(&s_line, line);

        amxc_string_trim(&s_line, NULL);
        if(true == amxc_string_is_empty(&s_line)) {
            amxc_string_clean(&s_line);
            continue;
        }
        if('#' == amxc_string_get(&s_line, 0)[0]) {
            amxc_string_clean(&s_line);
            continue;
        }
        rc = uci_config_parse_line(config, &s_line);
        if(false == rc) {
            SAH_TRACEZ_ERROR(ME, "Cannot parse  %s", amxc_string_get(&s_line, 0));
        }
        amxc_string_clean(&s_line);
        when_failed(rc, cleanup);
    }

cleanup:
    fclose(input);

exit:
    uci_config_append_tmp_section(config);
    free(line);
    return rc;
}

void uci_config_drop_sections(uci_config_t* config, const char* section) {
    when_null(config, exit);
    when_null(section, exit);

    amxc_llist_for_each(iter, &config->sections) {
        uci_config_section_t* item = amxc_llist_it_get_data(iter, uci_config_section_t, li_it);
        if(NULL != section) {
            const char* section_type = amxc_string_get(&item->type, 0);
            if((NULL != section_type) && (0 == strcmp(section, section_type))) {
                amxc_llist_it_take(iter);
                uci_config_section_deleter(iter);
            }
        }
    }
exit:
    return;
}

bool uci_config_construct_section(uci_config_t* config,
                                  const char* type,
                                  const char* name,
                                  amxc_var_t* options) {
    bool rc = false;
    uci_config_section_t* section = NULL;
    if(NULL != options) {
        section = (uci_config_section_t*) calloc(1, sizeof(uci_config_section_t));
        const amxc_htable_t* options_ht = amxc_var_constcast(amxc_htable_t, options);

        when_null(options_ht, error);
        when_failed(uci_config_section_init(section, type, name), error);

        amxc_htable_for_each(iter, options_ht) {
            const char* key = amxc_htable_it_get_key(iter);
            amxc_var_t* value = amxc_htable_it_get_data(iter, amxc_var_t, hit);
            when_null(key, error);
            when_null(value, error);

            const char* option_value = amxc_var_constcast(cstring_t, value);
            when_null(option_value, exit);
            rc = uci_config_section_add_option(section, key, option_value);
            when_failed_l(rc, exit, "Cannot add option:[OPT=%s, VAL=%s]", key, option_value);
        }

        when_failed(uci_config_add_section(config, section), error);
    }
exit:
    return rc;

error:
    uci_config_section_cleanup(section);
    free(section);
    return false;
}

uci_config_section_t* uci_config_get_section(uci_config_t* config, const char* section_name) {
    uci_config_section_t* section = NULL;

    when_null(config, exit);
    when_null(section_name, exit);

    amxc_llist_for_each(iter, &config->sections) {
        uci_config_section_t* item = amxc_llist_it_get_data(iter, uci_config_section_t, li_it);
        if((NULL != item) && (0 == strcmp(section_name, amxc_string_get(&item->type, 0)))) {
            section = item;
            break;
        }
    }
exit:
    return section;
}

uci_config_option_t* uci_config_get_option(uci_config_section_t* section, const char* name) {
    uci_config_option_t* option = NULL;

    when_null(section, exit);
    when_null(name, exit);

    amxc_llist_for_each(iter, &section->options) {
        uci_config_option_t* item = amxc_llist_it_get_data(iter, uci_config_option_t, li_it);
        if((NULL != item) && (0 == strcmp(name, amxc_string_get(&item->option, 0)))) {
            option = item;
            break;
        }
    }


exit:
    return option;
}

void uci_config_dump_stdout(const uci_config_t* config) {
    if(NULL != config) {
        fprintf(stdout, "### UCI Config Dump Start [config = %s] ###\n", amxc_string_get(&config->config_file, 0));
        (void) uci_config_write_stream(stdout, config);
        fprintf(stdout, "### UCI Config Dump End ###\n");
    }

}

uci_config_list_t* uci_config_get_list(uci_config_section_t* section, const char* list_name) {
    uci_config_list_t* list = NULL;
    amxc_htable_it_t* iter = NULL;
    when_null(section, exit);
    when_null(list_name, exit);

    iter = amxc_htable_get(&section->lists, list_name);
    if(NULL != iter) {
        list = amxc_htable_it_get_data(iter, uci_config_list_t, ht_it);
    }
exit:
    return list;
}

bool uci_config_set_option(uci_config_t* config,
                           const char* section,
                           const char* option,
                           const char* value) {
    bool rc = false;
    uci_config_section_t* uci_section = NULL;
    uci_config_option_t* uci_option = NULL;
    when_null(config, exit);
    when_null(section, exit);
    when_null(option, exit);
    when_null(value, exit);

    uci_section = uci_config_get_section(config, section);
    when_null(uci_section, exit);

    uci_option = uci_config_get_option(uci_section, option);
    if(NULL == uci_option) {
        rc = uci_config_section_add_option(uci_section, option, value);
    } else {
        rc = (0 != amxc_string_set(&uci_option->value, value));
    }

exit:
    return rc;
}

bool uci_service_reload(const char* service, const char* command) {
    bool rc = false;
    amxp_subproc_t* reload_config = NULL;
    const char* args[] = {
        service,
        command,
        NULL
    };

    when_null(service, exit);
    when_null(command, exit);

    amxp_subproc_new(&reload_config);

    switch(amxp_subproc_vstart_wait(reload_config, CONFIG_RELOAD_TIMEOUT, (char**) args)) {
    case -1:
    {
        SAH_TRACEZ_ERROR(ME, "Reload config script execution error");
    }
    break;
    case 0: {
        rc = true;
    }
    break;
    case 1: {
        SAH_TRACEZ_ERROR(ME, "Reload config script stuck. Kill it");
        amxp_subproc_kill(reload_config, SIGKILL);
    }
    break;
    }

    amxp_subproc_delete(&reload_config);

exit:
    return rc;
}

static void uci_config_section_deleter(amxc_llist_it_t* it) {
    uci_config_section_t* section = amxc_llist_it_get_data(it, uci_config_section_t, li_it);
    if(NULL != section) {
        uci_config_section_cleanup(section);
        free(section);
    }
}

static void uci_config_section_lists_deleter(UNUSED const char* key, amxc_htable_it_t* iter) {
    uci_config_list_t* list = amxc_htable_it_get_data(iter, uci_config_list_t, ht_it);
    if(NULL != list) {
        uci_config_list_cleanup(list);
        free(list);
    }
}

static void uci_config_section_option_deleter(amxc_llist_it_t* items) {
    uci_config_option_t* opt = amxc_llist_it_get_data(items, uci_config_option_t, li_it);
    if(NULL != opt) {
        uci_config_option_cleanup(opt);
        free(opt);
    }
}

static bool uci_config_write_options(FILE* config, amxc_llist_t* options) {
    amxc_llist_for_each(iter, options) {
        uci_config_option_t* option = amxc_llist_it_get_data(iter, uci_config_option_t, li_it);
        when_null(option, error);
        when_failed(0 < fprintf(config, "\toption %s '%s'\n",
                                amxc_string_get(&option->option, 0),
                                amxc_string_get(&option->value, 0)),
                    error);

    }

    return true;
error:
    return false;
}

static bool uci_config_write_lists(FILE* config, amxc_htable_t* lists) {
    amxc_htable_for_each(iter, lists) {
        uci_config_list_t* list = amxc_htable_it_get_data(iter, uci_config_list_t, ht_it);
        const char* key = amxc_htable_it_get_key(iter);
        when_failed(uci_config_write_list(config, list, key), error);
    }


    return true;
error:
    return false;
}

static bool uci_config_write_list(FILE* config, uci_config_list_t* list, const char* key) {
    when_null(list, error);
    when_null(key, error);

    amxc_llist_for_each(it, &list->items) {
        amxc_string_t* item = amxc_llist_it_get_data(it, amxc_string_t, it);
        when_null(item, error);
        when_failed(0 < fprintf(config, "\tlist %s '%s'\n",
                                key,
                                amxc_string_get(item, 0)),
                    error);

    }
    return true;
error:
    return false;
}
static bool uci_config_write_stream(FILE* output, const uci_config_t* config) {
    bool rc = false;
    amxc_llist_for_each(iter, &config->sections) {
        uci_config_section_t* section = amxc_llist_it_get_data(iter, uci_config_section_t, li_it);
        if(NULL != section) {
            const char* type = amxc_string_get(&section->type, 0);
            const char* name = amxc_string_get(&section->name, 0);
            if(NULL != name) {
                rc = (0 < fprintf(output, "config %s '%s'\n", type, name));
            } else {
                rc = (0 < fprintf(output, "config %s\n", type));
            }

            when_failed(rc, exit);

            rc = uci_config_write_options(output, &section->options);
            when_failed(rc, exit);

            rc = uci_config_write_lists(output, &section->lists);
            when_failed(rc, exit);

            rc = (0 < fprintf(output, "\n"));
            when_failed(rc, exit);
        }
    }
exit:
    return rc;
}

static bool uci_config_parse_line(UNUSED uci_config_t* config, amxc_string_t* line) {
    amxc_llist_t sliced;
    bool rc = false;
    amxc_llist_init(&sliced);

    if(AMXC_STRING_SPLIT_OK == amxc_string_split_to_llist(line, &sliced, ' ')) {
        amxc_llist_for_each(it, &sliced) {
            amxc_string_t* item = amxc_llist_it_get_data(it, amxc_string_t, it);
            if(NULL != item) {
                amxc_string_trim(item, is_quotation);
            }
        }
        const char* action = amxc_string_get_text_from_llist(&sliced, 0);
        when_null(action, exit);
        if(0 == strcmp("config", action)) {
            uci_config_append_tmp_section(config);
            if(3 == amxc_llist_size(&sliced)) {
                rc = uci_config_section_tmp_init(
                    amxc_string_get_text_from_llist(&sliced, 1),
                    amxc_string_get_text_from_llist(&sliced, 2));
            } else {
                rc = uci_config_section_tmp_init(amxc_string_get_text_from_llist(&sliced, 1), NULL);
            }

        } else if(3 == amxc_llist_size(&sliced)) {
            if(0 == strcmp("option", action)) {
                rc = uci_config_section_add_option(tmp_section,
                                                   amxc_string_get_text_from_llist(&sliced, 1),
                                                   amxc_string_get_text_from_llist(&sliced, 2));
            } else if(0 == strcmp("list", action)) {
                rc = uci_config_section_add_list(tmp_section,
                                                 amxc_string_get_text_from_llist(&sliced, 1),
                                                 amxc_string_get_text_from_llist(&sliced, 2));
            }
        }
    }

exit:
    amxc_llist_clean(&sliced, amxc_string_list_it_free);
    return rc;
}

static int is_quotation(int c) {
    switch(c) {
    case '\'':
    case '\"':
        return 1;
    default:
        return 0;
    }
}

static bool uci_config_section_tmp_init(const char* type, const char* name) {
    bool rc = false;
    tmp_section = (uci_config_section_t*) calloc(1, sizeof(uci_config_section_t));
    when_null(tmp_section, exit);

    rc = uci_config_section_init(tmp_section, type, name);

exit:
    return rc;
}

static void uci_config_append_tmp_section(uci_config_t* config) {
    if(NULL != tmp_section) {
        if(false == uci_config_add_section(config, tmp_section)) {
            uci_config_section_cleanup(tmp_section);
        }
        tmp_section = NULL;
    }
}

