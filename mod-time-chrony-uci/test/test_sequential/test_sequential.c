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
#include "test_sequential.h"
#include "mock.h"

int test_sequential_setup(UNUSED void** state) {
    sequential_init();
    return 0;
}

int test_sequential_teardown(UNUSED void** state) {
    sequential_exit();
    return 0;
}

void test_sequential_mode_disable(UNUSED void** state) {
    sequential_stop();

    amxc_var_t data;
    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);

    amxc_var_t* Time = NULL;
    Time = amxc_var_add_key(amxc_htable_t, &data, "Time", NULL);
    amxc_var_add_key(bool, Time, "sequential_mode", false);
    amxc_var_add_key(uint32_t, Time, "sequential_mode_timeout", 10000);
    amxc_var_add_key(uint32_t, Time, "ntp_sync_interval", 64);
    amxc_var_add_key(uint32_t, Time, "ntp_retry_interval", 30);

    sequential_configure(&data);
    amxc_var_clean(&data);

    sequential_start();
    /* sequential mode disabled, source shouldn't exit */
    uti_assert_source_doesnt_exist();
}

void test_sequential_mode_with_empty_client_servers(UNUSED void** state) {
    sequential_stop();

    amxc_var_t data;
    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);

    amxc_var_t* Time = NULL;
    Time = amxc_var_add_key(amxc_htable_t, &data, "Time", NULL);
    amxc_var_add_key(bool, Time, "sequential_mode", true);
    amxc_var_add_key(uint32_t, Time, "sequential_mode_timeout", 10000);
    amxc_var_add_key(uint32_t, Time, "ntp_sync_interval", 0);
    amxc_var_add_key(uint32_t, Time, "ntp_retry_interval", 30);

    sequential_configure(&data);
    amxc_var_clean(&data);

    sequential_start();
    /* first reload */
    amxut_timer_go_to_future_ms(5000);
    /* sequential mode enabled but there is no client's servers, source shouldn't exit */
    uti_assert_source_doesnt_exist();
}

void test_sequential_mode_simple_reload(UNUSED void** state) {
    sequential_stop();

    amxc_var_t data;
    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);

    amxc_var_t* Time = NULL;
    Time = amxc_var_add_key(amxc_htable_t, &data, "Time", NULL);
    amxc_var_add_key(bool, Time, "sequential_mode", true);
    amxc_var_add_key(uint32_t, Time, "sequential_mode_timeout", 10000);
    amxc_var_add_key(uint32_t, Time, "ntp_sync_interval", 150000);
    amxc_var_add_key(uint32_t, Time, "ntp_retry_interval", 30);

    amxc_var_t* Clients = amxc_var_add_key(amxc_htable_t, &data, "Clients", NULL);
    amxc_var_t* client1 = amxc_var_add_key(amxc_htable_t, Clients, "client1", NULL);
    amxc_var_add_key(bool, client1, "enable", true);
    amxc_var_add_key(bool, client1, "iburst", false);
    amxc_var_t* servers = amxc_var_add_key(amxc_llist_t, client1, "servers", NULL);
    amxc_var_add(cstring_t, servers, "0.server.com");

    sequential_configure(&data);
    amxc_var_clean(&data);

    sequential_start();
    /* first reload */

    expect_string(__wrap_command_exec, argv[i], "chronyc");
    expect_string(__wrap_command_exec, argv[i], "reload");
    expect_string(__wrap_command_exec, argv[i], "sources");

    will_return(__wrap_command_exec, NULL);
    will_return(__wrap_command_exec, NULL);
    will_return(__wrap_command_exec, 0);

    amxut_timer_go_to_future_ms(5000);

    uti_assert_source_correct("server 0.server.com minpoll 17 maxpoll 17");
}

void test_sequential_mode_with_tracking_always_synchronized(UNUSED void** state) {

    amxc_var_t data;
    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);

    sequential_stop();

    amxc_var_t* Time = NULL;
    Time = amxc_var_add_key(amxc_htable_t, &data, "Time", NULL);
    amxc_var_add_key(bool, Time, "sequential_mode", true);
    amxc_var_add_key(uint32_t, Time, "sequential_mode_timeout", 10000);
    amxc_var_add_key(uint32_t, Time, "ntp_sync_interval", 64);
    amxc_var_add_key(uint32_t, Time, "ntp_retry_interval", 30);

    amxc_var_t* Clients = amxc_var_add_key(amxc_htable_t, &data, "Clients", NULL);
    amxc_var_t* client1 = amxc_var_add_key(amxc_htable_t, Clients, "client1", NULL);
    amxc_var_add_key(bool, client1, "enable", true);
    amxc_var_add_key(bool, client1, "iburst", true);
    amxc_var_t* servers = amxc_var_add_key(amxc_llist_t, client1, "servers", NULL);
    amxc_var_add(cstring_t, servers, "0.pool.com");
    amxc_var_add(cstring_t, servers, "0.server.com");
    amxc_var_add(cstring_t, servers, "1.server.com");

    sequential_configure(&data);
    amxc_var_clean(&data);

    {
        fprintf(stdout, " ** Prepare chrony reply: synchronized, source resolved to one ip, no timeout\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        sequential_start();

        /* first reload */
        amxut_timer_go_to_future_ms(5000);
        uti_assert_source_correct("pool 0.pool.com iburst minpoll 6 maxpoll 6");
    }
    {
        fprintf(stdout, " ** Check still sync with\n");

        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var,
                     "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Normal");
        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,0\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,0\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,0\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxut_timer_go_to_future_ms(10000);
        uti_assert_source_correct("pool 0.pool.com iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
    {
        fprintf(stdout, " ** Simulate a timeout -- \n");

        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Normal");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);


        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,1\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,1\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,1\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        /* sync check */
        amxut_timer_go_to_future_ms(10000);
        /* not synced anymore due to timeout, check if the next source is in use */
        uti_assert_source_correct("server 0.server.com iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
    {
        fprintf(stdout, " ** Next source is ok, no timeout\n");

        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Normal");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,0\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,0\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,0\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        /* sync check again */
        amxut_timer_go_to_future_ms(10000);
        /* check if the same source is still in use */
        uti_assert_source_correct("server 0.server.com iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
    {
        fprintf(stdout, " ** Chrony wasn't able to resolve dns, 0 resolved ip\n");
        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Normal");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        /* sync check */
        amxut_timer_go_to_future_ms(10000);
        /* source should be changed since the previous one couldn't be used */
        uti_assert_source_correct("server 1.server.com iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
}

void test_sequential_mode_with_tracking_always_unsynchronized(UNUSED void** state) {
    uint32_t nmbr_of_sources = 1;
    uint16_t timeout = 0;

    (void) timeout;
    (void) nmbr_of_sources;

    sequential_stop();

    amxc_var_t data;
    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);

    amxc_var_t* Time = NULL;
    Time = amxc_var_add_key(amxc_htable_t, &data, "Time", NULL);
    amxc_var_add_key(bool, Time, "sequential_mode", true);
    amxc_var_add_key(uint32_t, Time, "sequential_mode_timeout", 10000);
    amxc_var_add_key(uint32_t, Time, "ntp_sync_interval", 64);
    amxc_var_add_key(uint32_t, Time, "ntp_retry_interval", 30);

    amxc_var_t* Clients = amxc_var_add_key(amxc_htable_t, &data, "Clients", NULL);
    amxc_var_t* client1 = amxc_var_add_key(amxc_htable_t, Clients, "client1", NULL);
    amxc_var_add_key(bool, client1, "enable", true);
    amxc_var_add_key(bool, client1, "iburst", true);
    amxc_var_t* servers = amxc_var_add_key(amxc_llist_t, client1, "servers", NULL);
    amxc_var_add(cstring_t, servers, "0.pool.com");
    amxc_var_add(cstring_t, servers, "0.server.com");
    amxc_var_add(cstring_t, servers, "1.north-america.pool.ntp.org");

    sequential_configure(&data);
    amxc_var_clean(&data);

    {
        fprintf(stdout, " ** Prepare chrony reply: unsynchronized, for every source\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        sequential_start();
        /* first reload */
        amxut_timer_go_to_future_ms(5000);
        uti_assert_source_correct("pool 0.pool.com iburst minpoll 6 maxpoll 6");
    }
    {
        fprintf(stdout, " ** Chrony return un unsynchronized NTP leap status\n");

        /* sync check */
        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Not synchronised");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,0\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,0\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,0\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxut_timer_go_to_future_ms(10000);
        uti_assert_source_correct("server 0.server.com iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
    {
        fprintf(stdout, " ** chrony return un unsynchronized NTP leap status\n");
        /* sync check */
        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Not synchronised");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,0\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,0\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,0\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxut_timer_go_to_future_ms(10000);
        uti_assert_source_correct("pool 1.north-america.pool.ntp.org iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
    {
        /* sync check */
        fprintf(stdout, " ** Chrony return un unsynchronized NTP leap status\n");
        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Not synchronised");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,0\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,0\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,0\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxut_timer_go_to_future_ms(10000);
        uti_assert_source_doesnt_exist();

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
    {
        fprintf(stdout, " ** All sources aren't ok, retry with the first source in the list\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxut_timer_go_to_future_ms(30000);
        uti_assert_source_correct("pool 0.pool.com iburst minpoll 6 maxpoll 6");
    }
    {
        // /* sync check */
        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Not synchronised");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,0\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,0\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,0\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "reload");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxut_timer_go_to_future_ms(10000);
        uti_assert_source_correct("server 0.server.com iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
    {
        fprintf(stdout, " ** Let's say synchronization is ok now\n");

        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Normal");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,0\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,0\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,0\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        /* sync check */
        amxut_timer_go_to_future_ms(10000);
        uti_assert_source_correct("server 0.server.com iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
    {
        /* sync check */

        amxc_var_t tracking_stdout_var;
        amxc_var_init(&tracking_stdout_var);
        amxc_var_set(cstring_t, &tracking_stdout_var, "A7EB46F5,167.235.70.245,3,1743539338.014334422,-0.058305051,0.000861787,0.000990554,0.000,0.000,1000.000,0.024523674,4.052559853,64.6,Normal");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "tracking");
        will_return(__wrap_command_exec, &tracking_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);


        amxc_var_t sources_stdout_var;
        amxc_var_init(&sources_stdout_var);
        amxc_var_set(cstring_t, &sources_stdout_var, "^,-,98.128.230.186,2,6,377,52,-0.000672472,-0.000672472,0.048316516,0\n" \
                     "^,-,5.39.88.23,2,6,377,2,0.002271034,0.002271034,0.045543753,0\n" \
                     "^,*,167.235.70.245,2,6,377,53,0.000000000,0.000979521,0.013519005,0\n");

        expect_string(__wrap_command_exec, argv[i], "chronyc");
        expect_string(__wrap_command_exec, argv[i], "-c");
        expect_string(__wrap_command_exec, argv[i], "sources");
        will_return(__wrap_command_exec, &sources_stdout_var);
        will_return(__wrap_command_exec, NULL);
        will_return(__wrap_command_exec, 0);

        amxut_timer_go_to_future_ms(10000);
        uti_assert_source_correct("server 0.server.com iburst minpoll 6 maxpoll 6");

        amxc_var_clean(&tracking_stdout_var);
        amxc_var_clean(&sources_stdout_var);
    }
}
