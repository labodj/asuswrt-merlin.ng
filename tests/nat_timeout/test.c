#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { NAT_STATE_INITIALIZING, NAT_STATE_REDIRECT, NAT_STATE_NORMAL, NAT_STATE_UPDATE };
enum { FALSE, TRUE, SW_MODE_REPEATER };
#define NAT_RULES "/test/nat_rules"
#define REDIRECT_RULES "/test/redirect_rules"

static int state, configured, redirect_enabled;
#ifdef RTCONFIG_WIRELESSREPEATER
static int mode;
#endif
static int udp_writes, ct_calls, rule_calls, hooks, restore_error;
static unsigned int udp, stream;
static char timeouts[32], territory[16];

static const char *nvram_safe_get(const char *key)
{
    if (!strcmp(key, "ct_udp_timeout")) return timeouts;
    assert(!strcmp(key, "territory_code"));
    return territory;
}

static int nvram_get_int(const char *key)
{
    if (!strcmp(key, "nat_state")) return state;
    assert(!strcmp(key, "nat_redirect_enable"));
    return redirect_enabled;
}

static int nvram_match(const char *key, const char *value)
{
    assert(!strcmp(key, "x_Setting") && !strcmp(value, "0"));
    return !configured;
}

static void nvram_set_int(const char *key, int value)
{
    assert(!strcmp(key, "nat_state"));
    state = value;
}

static void nvram_set(const char *key, const char *value)
{
    assert(!strcmp(key, "ct_udp_timeout"));
    assert(strlen(value) < sizeof(timeouts));
    strcpy(timeouts, value);
}

static void write_udp_timeout(const char *name, unsigned int value)
{
    if (!name) udp = value;
    else { assert(!strcmp(name, "stream")); stream = value; }
    ++udp_writes;
}

static unsigned int read_udp_timeout(const char *name)
{
    return name ? stream : udp;
}

static void setup_ct_timeout(int enabled)
{
    (void)enabled;
    ++ct_calls;
}

static int fake_lstat(const char *path, struct stat *status)
{
    assert(!strcmp(path, NAT_RULES));
    memset(status, 0, sizeof(*status));
    status->st_mode = S_IFREG;
    status->st_size = 1;
    return 0;
}
#define lstat fake_lstat

static int eval(const char *command, const char *rules)
{
    assert(!strcmp(command, "iptables-restore"));
    assert(!strcmp(rules, NAT_RULES) || !strcmp(rules, REDIRECT_RULES));
    ++rule_calls;
    return restore_error;
}

static void rule_apply_checking(const char *file, int line, const char *rules, int result)
{
    (void)file; (void)line; (void)rules; (void)result;
}

static void run_custom_script(const char *name, int wait, void *a, void *b)
{
    assert(!strcmp(name, "nat-start") && !wait && !a && !b);
    ++hooks;
}

static void debug(const char *format, ...) { (void)format; }
#define _dprintf debug
#ifdef RTCONFIG_WIRELESSREPEATER
static int sw_mode(void) { return mode; }
#endif

/* SOURCE_FUNCTIONS */

static void reset(void)
{
    state = NAT_STATE_NORMAL;
    configured = redirect_enabled = TRUE;
#ifdef RTCONFIG_WIRELESSREPEATER
    mode = 0;
#endif
    udp = 1; stream = 6;
    udp_writes = ct_calls = rule_calls = hooks = restore_error = 0;
    strcpy(timeouts, "30 180");
    strcpy(territory, "US");
}

int main(void)
{
    reset();
    assert(start_nat_rules() == NAT_STATE_NORMAL);
#if defined(EXPECT_BASELINE) && !defined(RTCONFIG_QCA) && !defined(RTCONFIG_RALINK)
    assert(udp == 1 && stream == 6 && !udp_writes);
    puts("CONFIRMED: already-normal NAT leaves redirect UDP timeouts on baseline");
    return 0;
#else
    assert(udp == 30 && stream == 180 && udp_writes == 2);
#endif
    assert(!rule_calls && !hooks && state == NAT_STATE_NORMAL);
#if defined(RTCONFIG_QCA) || defined(RTCONFIG_RALINK)
    assert(ct_calls == 1);
#else
    assert(ct_calls == 0);
#endif
    strcpy(timeouts, "75 450");
    assert(start_nat_rules() == NAT_STATE_NORMAL);
    assert(udp == 75 && stream == 450 && udp_writes == 4);
    assert(start_nat_rules() == NAT_STATE_NORMAL);
    assert(udp == 75 && stream == 450 && udp_writes == 6);
    puts("PASS: normal-state defaults, custom values and repeated calls");

    const char *missing[] = {"0 0", "", "invalid"};
    for (unsigned int i = 0; i < sizeof(missing) / sizeof(missing[0]); ++i) {
        reset(); udp = 45; stream = 240;
        strcpy(timeouts, missing[i]);
        assert(start_nat_rules() == NAT_STATE_NORMAL);
        assert(udp == 45 && stream == 240 && !udp_writes);
        assert(!strcmp(timeouts, "45 240"));
    }
    puts("PASS: existing timeout auto-detection behavior");

    const int pending[] = {NAT_STATE_INITIALIZING, NAT_STATE_REDIRECT, NAT_STATE_UPDATE};
    for (unsigned int i = 0; i < sizeof(pending) / sizeof(pending[0]); ++i) {
        reset(); state = pending[i];
        assert(start_nat_rules() == NAT_STATE_NORMAL);
        assert(state == NAT_STATE_NORMAL && udp == 30 && stream == 180);
        assert(rule_calls == 1 && hooks == 1 && ct_calls == 1 && udp_writes == 2);
    }
    reset(); state = NAT_STATE_UPDATE; restore_error = 1;
    assert(start_nat_rules() == NAT_STATE_UPDATE);
    assert(state == NAT_STATE_UPDATE && !udp_writes && !ct_calls && !hooks);
    puts("PASS: non-normal transitions and restore failure unchanged");

    reset();
    assert(stop_nat_rules() == NAT_STATE_REDIRECT);
    assert(udp == 1 && stream == 6 && udp_writes == 2 && rule_calls == 1);
    assert(stop_nat_rules() == NAT_STATE_REDIRECT);
    assert(udp_writes == 2 && rule_calls == 1);
    reset(); configured = FALSE;
    assert(start_nat_rules() == NAT_STATE_REDIRECT);
    assert(udp == 1 && stream == 6 && rule_calls == 1 && !hooks);
    reset(); configured = FALSE; redirect_enabled = FALSE;
    assert(start_nat_rules() == NAT_STATE_NORMAL);
    assert(!udp_writes && !ct_calls && !rule_calls && !hooks);
    puts("PASS: redirect and unconfigured-router paths unchanged");

#ifdef RTCONFIG_WIRELESSREPEATER
    reset(); mode = SW_MODE_REPEATER;
    assert(start_nat_rules() == NAT_STATE_NORMAL);
    assert(udp == 1 && stream == 6 && udp_writes == 2);
    puts("PASS: repeater retains existing timeout policy");
#endif
#ifdef RTAX58U
    reset(); configured = FALSE; strcpy(territory, "CX/01");
    assert(start_nat_rules() == NAT_STATE_NORMAL);
    assert(udp == 30 && stream == 180 && !rule_calls);
    puts("PASS: existing territory exception");
#endif
    return 0;
}
