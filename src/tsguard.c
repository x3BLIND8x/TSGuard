#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#define strcasecmp _stricmp
#define strtok_r strtok_s
#else
#include <pthread.h>
#include <strings.h>
#endif

#include "teamspeak/public_definitions.h"
#include "teamspeak/public_rare_definitions.h"
#include "ts3_functions.h"
#include "ui.h"

#if defined(_WIN32)
#define TSG_EXPORT __declspec(dllexport)
#else
#define TSG_EXPORT __attribute__((visibility("default")))
#endif

#define TSG_PLUGIN_API_VERSION 26
#ifndef TSG_VERSION
#define TSG_VERSION "dev"
#endif
#define TSG_MAX_SERVERS 32
#define TSG_MSG_MAX 1400
#define TSG_COMMAND_MAX 512
#define TSG_CONNECT_MAX 512
#define TSG_NICK_MAX 128
#define TSG_GUARD_WINDOW_MS 5000ULL
#define TSG_GUARD_MAX_ACTIONS 3
#define TSG_ECHO_LOOP_WINDOW_MS 5000ULL
#define TSG_AUTO_AWAY_MS 300000ULL
#define TSG_RECONNECT_RETRY_MS 250ULL
#define TSG_HOST_MESSAGE_CLOSE_MS 5000ULL
#define TSG_RESTORE_CHANNEL_TIMEOUT_MS 30000ULL
#define TSG_CONFIG_NAME "tsguard.conf"
#define TSG_UID_MAX 128
#define TSG_CHANNEL_NAME_MAX (TS3_MAX_SIZE_CHANNEL_NAME * 4 + 1)
#define TSG_KICK_REASON "TSGuard auto-kick"

#define TSG_ON  "[b]ON[/b]"
#define TSG_OFF "[b]OFF[/b]"

enum {
    TSG_MENU_FOLLOW_CLIENT = 1,
    TSG_MENU_ADD_AUTO_KICK,
    TSG_MENU_OPEN_CONTROLS,
    TSG_MENU_GUARD_CHANNEL_NAME,

    TSG_MENU_TOGGLE_ANTIMOVE = 10,
    TSG_MENU_TOGGLE_SERVER_KICK = 11,
    TSG_MENU_TOGGLE_TEMP_BAN = 12,
    TSG_MENU_TOGGLE_ECHO_BACK = 13,
    TSG_MENU_TOGGLE_AUTO_AWAY = 14,
    TSG_MENU_TOGGLE_GROUP_GUARD = 15,
    TSG_MENU_RETURN_LAST = 16,
    TSG_MENU_TOGGLE_HOST_MESSAGE = 17,

    TSG_MENU_TOGGLE_LOGGING = 18,
    TSG_MENU_TOGGLE_KICK_BACK = 19,
    TSG_MENU_TOGGLE_KICK_GUARD = 20,
    TSG_MENU_REMOVE_AUTO_KICK = 100,
};

enum {
    TSG_RECONNECT_NONE = 0,
    TSG_RECONNECT_SERVER_KICK = 1,
    TSG_RECONNECT_TEMP_BAN = 2,
};

typedef struct {
    int used;
    uint64 schid;

    int anti_move;
    int anti_server_kick;
    int anti_temp_ban;
    int echo_back;
    int auto_away;
    int anti_group_removal;
    int auto_close_host_message;
    int logging;
    int kick_back;
    int kick_guard;

    anyID follow_client;
    anyID self_id;
    uint64 self_dbid;
    uint64 last_channel;

    uint64 default_channel_group;
    uint64 tracked_channel_group;
    uint64 tracked_channel_for_group;

    uint64 requested_channel;
    uint64_t group_guard_window_start_ms;
    unsigned int group_guard_actions;

    anyID last_text_echo_peer;
    uint64_t last_text_echo_hash;
    uint64_t last_text_echo_ms;
    anyID last_poke_echo_peer;
    uint64_t last_poke_echo_hash;
    uint64_t last_poke_echo_ms;

    int auto_away_owned;
    int is_talking;
    uint64_t host_message_close_until_ms;
    uint64_t restore_channel_until_ms;
    uint64 restore_channel;
    char restore_password[TSG_CONNECT_MAX];
    char restore_server_uid[TSG_UID_MAX];
    char kick_back_target[TSG_UID_MAX];
    uint64_t kick_back_until_ms;

    char bookmark_uuid[TSG_CONNECT_MAX];
    char server_uid[TSG_UID_MAX];
    char host[TSG_CONNECT_MAX];
    unsigned short port;
    char server_password[TSG_CONNECT_MAX];
    char nickname[TSG_NICK_MAX];
    uint64 channel_id;
    char channel_path[TSG_CONNECT_MAX];
    char channel_password[TSG_CONNECT_MAX];

    int reconnect_pending;
    int reconnect_kind;
    uint64_t reconnect_at_ms;
    char reconnect_kicker[TSG_UID_MAX];
} TSGServerState;

typedef struct {
    int valid;
    uint64 old_schid;
    int kind;
    char bookmark_uuid[TSG_CONNECT_MAX];
    char server_uid[TSG_UID_MAX];
    char kicker[TSG_UID_MAX];
    char address[TSG_CONNECT_MAX + 32];
    char server_password[TSG_CONNECT_MAX];
    char nickname[TSG_NICK_MAX];
    uint64 channel_id;
    char channel_path[TSG_CONNECT_MAX];
    char channel_password[TSG_CONNECT_MAX];
} TSGReconnectTask;

typedef struct {
    int anti_move;
    int anti_server_kick;
    int anti_temp_ban;
    int echo_back;
    int auto_away;
    int anti_group_removal;
    int auto_close_host_message;
    int logging;
    int kick_back;
    int kick_guard;
} TSGPreferences;

typedef struct {
    int id;
    const char* command;
    const char* label;
    const char* hotkey;
    size_t offset;
} TSGToggle;

static const TSGToggle toggles[] = {
    {TSG_MENU_TOGGLE_ANTIMOVE, "antimove", "AntiMove / AntiKick", "tsg_toggle_antimove", offsetof(TSGServerState, anti_move)},
    {TSG_MENU_TOGGLE_SERVER_KICK, "serverkick", "Anti Server Kick", "tsg_toggle_serverkick", offsetof(TSGServerState, anti_server_kick)},
    {TSG_MENU_TOGGLE_TEMP_BAN, "tempban", "Anti Server Temporary Ban", "tsg_toggle_tempban", offsetof(TSGServerState, anti_temp_ban)},
    {TSG_MENU_TOGGLE_ECHO_BACK, "echo", "Poke/Message Back", "tsg_toggle_echo", offsetof(TSGServerState, echo_back)},
    {TSG_MENU_TOGGLE_AUTO_AWAY, "autoaway", "Auto Away (5 min)", "tsg_toggle_autoaway", offsetof(TSGServerState, auto_away)},
    {TSG_MENU_TOGGLE_GROUP_GUARD, "groups", "Anti Group Removal", "tsg_toggle_groups", offsetof(TSGServerState, anti_group_removal)},
    {TSG_MENU_TOGGLE_HOST_MESSAGE, "hostmessage", "Auto Close Server Message", "tsg_toggle_hostmessage", offsetof(TSGServerState, auto_close_host_message)},
    {TSG_MENU_TOGGLE_LOGGING, "logging", "Event logging", NULL, offsetof(TSGServerState, logging)},
    {TSG_MENU_TOGGLE_KICK_BACK, "kickback", "Kick back after reconnect", NULL, offsetof(TSGServerState, kick_back)},
    {TSG_MENU_TOGGLE_KICK_GUARD, "kickguard", "Kick clients who server-kick others", NULL, offsetof(TSGServerState, kick_guard)},
};

typedef struct TSGAutoKick {
    struct TSGAutoKick* next;
    char server[TSG_UID_MAX];
    char client[TSG_UID_MAX];
    char nickname[TSG_NICK_MAX];
} TSGAutoKick;

typedef struct TSGChannelName {
    struct TSGChannelName* next;
    char server[TSG_UID_MAX];
    uint64 channel;
    char name[TSG_CHANNEL_NAME_MAX];
} TSGChannelName;

static struct TS3Functions ts3Functions;
static TSGPreferences preferences = {.anti_move = 1, .logging = 1};
static char preferences_path[TSG_CONNECT_MAX * 2 + sizeof(TSG_CONFIG_NAME)];
static TSGServerState states[TSG_MAX_SERVERS];
static TSGAutoKick* auto_kick_list;
static TSGChannelName* guarded_channel_names;
static uint64_t last_activity_ms;
static char* pluginID = NULL;
#ifdef _WIN32
static SRWLOCK state_mutex = SRWLOCK_INIT;
#else
static pthread_mutex_t state_mutex = PTHREAD_MUTEX_INITIALIZER;
#endif

static void state_lock(void)
{
#ifdef _WIN32
    AcquireSRWLockExclusive(&state_mutex);
#else
    pthread_mutex_lock(&state_mutex);
#endif
}

static void state_unlock(void)
{
#ifdef _WIN32
    ReleaseSRWLockExclusive(&state_mutex);
#else
    pthread_mutex_unlock(&state_mutex);
#endif
}

static uint64_t now_ms(void)
{
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return (uint64_t)time(NULL) * 1000ULL;
    }
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
#endif
}

static void note_activity(void)
{
    state_lock();
    last_activity_ms = now_ms();
    state_unlock();
}

static uint64_t hash_text(const char* s)
{
    uint64_t h = 1469598103934665603ULL;
    const unsigned char* p = (const unsigned char*)(s ? s : "");
    while (*p) {
        h ^= (uint64_t)*p++;
        h *= 1099511628211ULL;
    }
    return h;
}

static void build_preferences_path(void)
{
    char config_dir[TSG_CONNECT_MAX * 2] = {0};
    size_t len;

    preferences_path[0] = '\0';
    if (!ts3Functions.getConfigPath) {
        return;
    }

    ts3Functions.getConfigPath(config_dir, sizeof(config_dir));
    if (!config_dir[0]) {
        return;
    }

    len = strlen(config_dir);
    if (config_dir[len - 1] == '/' || config_dir[len - 1] == '\\') {
        snprintf(preferences_path, sizeof(preferences_path), "%s%s", config_dir, TSG_CONFIG_NAME);
    } else {
#ifdef _WIN32
        snprintf(preferences_path, sizeof(preferences_path), "%s\\%s", config_dir, TSG_CONFIG_NAME);
#else
        snprintf(preferences_path, sizeof(preferences_path), "%s/%s", config_dir, TSG_CONFIG_NAME);
#endif
    }
}

static int add_auto_kick(const char* server, const char* client, const char* nickname)
{
    TSGAutoKick** entry = &auto_kick_list;
    while (*entry) {
        if (!strcmp((*entry)->server, server) && !strcmp((*entry)->client, client)) return 0;
        entry = &(*entry)->next;
    }

    *entry = calloc(1, sizeof(**entry));
    if (!*entry) return 0;
    snprintf((*entry)->server, sizeof((*entry)->server), "%s", server);
    snprintf((*entry)->client, sizeof((*entry)->client), "%s", client);
    snprintf((*entry)->nickname, sizeof((*entry)->nickname), "%.*s",
             (int)strcspn(nickname, "\t\r\n"), nickname);
    return 1;
}

static TSGChannelName** find_channel_name_rule(const char* server, uint64 channel)
{
    TSGChannelName** rule = &guarded_channel_names;
    while (*rule && ((*rule)->channel != channel || strcmp((*rule)->server, server))) {
        rule = &(*rule)->next;
    }
    return rule;
}

static int add_channel_name_rule(const char* server, uint64 channel, const char* name)
{
    TSGChannelName** rule = find_channel_name_rule(server, channel);
    if (*rule || !channel || !*server || !*name || strlen(server) >= TSG_UID_MAX ||
        strlen(name) >= TSG_CHANNEL_NAME_MAX || strpbrk(name, "\r\n")) return 0;

    *rule = calloc(1, sizeof(**rule));
    if (!*rule) return 0;
    (*rule)->channel = channel;
    snprintf((*rule)->server, sizeof((*rule)->server), "%s", server);
    snprintf((*rule)->name, sizeof((*rule)->name), "%s", name);
    return 1;
}

static void load_preferences(void)
{
    FILE* f;
    char line[2 * TSG_UID_MAX + TSG_CHANNEL_NAME_MAX + 32];
    char key[64];
    int value;

    preferences = (TSGPreferences){.anti_move = 1, .logging = 1};
    build_preferences_path();
    if (!preferences_path[0]) {
        return;
    }

    f = fopen(preferences_path, "r");
    if (!f) {
        return;
    }

    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "channel_name=", 13)) {
            char* server = line + 13;
            char* channel_text = strchr(server, '\t');
            char* name = channel_text ? strchr(channel_text + 1, '\t') : NULL;
            if (name) {
                char* end;
                uint64 channel;
                *channel_text++ = '\0';
                *name++ = '\0';
                name[strcspn(name, "\r\n")] = '\0';
                channel = (uint64)strtoull(channel_text, &end, 10);
                if (!*end) add_channel_name_rule(server, channel, name);
            }
            continue;
        }
        if (!strncmp(line, "auto_kick=", 10)) {
            char server[TSG_UID_MAX], client[TSG_UID_MAX], nickname[TSG_NICK_MAX];
            if (sscanf(line + 10, "%127[^\t]\t%127[^\t]\t%127[^\r\n]", server, client, nickname) == 3) {
                add_auto_kick(server, client, nickname);
            }
            continue;
        }
        if (sscanf(line, "%63[^=]=%d", key, &value) != 2) {
            continue;
        }
        value = value ? 1 : 0;
        if (!strcmp(key, "anti_move")) preferences.anti_move = value;
        else if (!strcmp(key, "anti_server_kick")) preferences.anti_server_kick = value;
        else if (!strcmp(key, "anti_temp_ban")) preferences.anti_temp_ban = value;
        else if (!strcmp(key, "echo_back")) preferences.echo_back = value;
        else if (!strcmp(key, "auto_away")) preferences.auto_away = value;
        else if (!strcmp(key, "anti_group_removal")) preferences.anti_group_removal = value;
        else if (!strcmp(key, "auto_close_host_message")) preferences.auto_close_host_message = value;
        else if (!strcmp(key, "logging")) preferences.logging = value;
        else if (!strcmp(key, "kick_back")) preferences.kick_back = value;
        else if (!strcmp(key, "kick_guard")) preferences.kick_guard = value;
    }
    fclose(f);
}

static void save_preferences(void)
{
    FILE* f;
    const TSGAutoKick* entry;
    const TSGChannelName* rule;

    if (!preferences_path[0]) {
        build_preferences_path();
    }
    if (!preferences_path[0]) {
        return;
    }

    f = fopen(preferences_path, "w");
    if (!f) {
        return;
    }

    fprintf(f, "anti_move=%d\n", preferences.anti_move);
    fprintf(f, "anti_server_kick=%d\n", preferences.anti_server_kick);
    fprintf(f, "anti_temp_ban=%d\n", preferences.anti_temp_ban);
    fprintf(f, "echo_back=%d\n", preferences.echo_back);
    fprintf(f, "auto_away=%d\n", preferences.auto_away);
    fprintf(f, "anti_group_removal=%d\n", preferences.anti_group_removal);
    fprintf(f, "auto_close_host_message=%d\n", preferences.auto_close_host_message);
    fprintf(f, "logging=%d\n", preferences.logging);
    fprintf(f, "kick_back=%d\n", preferences.kick_back);
    fprintf(f, "kick_guard=%d\n", preferences.kick_guard);
    for (entry = auto_kick_list; entry; entry = entry->next) {
        fprintf(f, "auto_kick=%s\t%s\t%s\n", entry->server, entry->client, entry->nickname);
    }
    for (rule = guarded_channel_names; rule; rule = rule->next) {
        fprintf(f, "channel_name=%s\t%llu\t%s\n", rule->server, (unsigned long long)rule->channel, rule->name);
    }
    fclose(f);
}

static void persist_state_options(const TSGServerState* st)
{
    if (!st) {
        return;
    }

    preferences.anti_move = st->anti_move;
    preferences.anti_server_kick = st->anti_server_kick;
    preferences.anti_temp_ban = st->anti_temp_ban;
    preferences.echo_back = st->echo_back;
    preferences.auto_away = st->auto_away;
    preferences.anti_group_removal = st->anti_group_removal;
    preferences.auto_close_host_message = st->auto_close_host_message;
    preferences.logging = st->logging;
    preferences.kick_back = st->kick_back;
    preferences.kick_guard = st->kick_guard;
    save_preferences();
}

static TSGServerState* state_for(uint64 schid)
{
    size_t i;
    TSGServerState* found = NULL;
    TSGServerState* free_slot = NULL;

    state_lock();
    for (i = 0; i < TSG_MAX_SERVERS; ++i) {
        if (states[i].used && states[i].schid == schid) {
            found = &states[i];
            break;
        }
        if (!states[i].used && !free_slot) {
            free_slot = &states[i];
        }
    }

    if (!found && free_slot) {
        memset(free_slot, 0, sizeof(*free_slot));
        free_slot->used = 1;
        free_slot->schid = schid;
        free_slot->anti_move = preferences.anti_move;
        free_slot->anti_server_kick = preferences.anti_server_kick;
        free_slot->anti_temp_ban = preferences.anti_temp_ban;
        free_slot->echo_back = preferences.echo_back;
        free_slot->auto_away = preferences.auto_away;
        free_slot->anti_group_removal = preferences.anti_group_removal;
        free_slot->auto_close_host_message = preferences.auto_close_host_message;
        free_slot->logging = preferences.logging;
        free_slot->kick_back = preferences.kick_back;
        free_slot->kick_guard = preferences.kick_guard;
        found = free_slot;
    }
    state_unlock();
    return found;
}

static TSGServerState* find_state_unlocked(uint64 schid)
{
    size_t i;
    for (i = 0; i < TSG_MAX_SERVERS; ++i) {
        if (states[i].used && states[i].schid == schid) {
            return &states[i];
        }
    }
    return NULL;
}

static void tsg_log(uint64 schid, enum LogLevel level, const char* fmt, ...)
{
    char body[TSG_MSG_MAX];
    char msg[TSG_MSG_MAX + 32];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(body, sizeof(body), fmt, ap);
    va_end(ap);

    snprintf(msg, sizeof(msg), "[TSGuard] %s", body);
    if (ts3Functions.logMessage) {
        ts3Functions.logMessage(msg, level, "TSGuard", schid);
    }
}

static void tsg_print(uint64 schid, const char* fmt, ...)
{
    char body[TSG_MSG_MAX];
    char msg[TSG_MSG_MAX + 64];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(body, sizeof(body), fmt, ap);
    va_end(ap);

    snprintf(msg, sizeof(msg), "[color=#%06x][b][TSGuard][/b] %s[/color]",
             (unsigned int)tsg_ui_chat_color(), body);
    if (schid && ts3Functions.printMessage) {
        ts3Functions.printMessage(schid, msg, PLUGIN_MESSAGE_TARGET_SERVER);
    } else if (ts3Functions.printMessageToCurrentTab) {
        ts3Functions.printMessageToCurrentTab(msg);
    }
}

static int get_self_id(uint64 schid, anyID* out)
{
    TSGServerState* st = state_for(schid);
    anyID id = 0;

    if (!out) {
        return 0;
    }
    if (ts3Functions.getClientID && ts3Functions.getClientID(schid, &id) == 0 && id != 0) {
        *out = id;
        if (st) {
            st->self_id = id;
        }
        return 1;
    }
    if (st && st->self_id) {
        *out = st->self_id;
        return 1;
    }
    return 0;
}

static uint64 get_self_channel(uint64 schid)
{
    anyID me;
    uint64 channel = 0;
    if (!get_self_id(schid, &me) || !ts3Functions.getChannelOfClient) {
        return 0;
    }
    if (ts3Functions.getChannelOfClient(schid, me, &channel) != 0) {
        return 0;
    }
    return channel;
}

static char* get_server_uid(uint64 schid)
{
    char* uid = NULL;
    if (!ts3Functions.freeMemory || !ts3Functions.getServerVariableAsString ||
        ts3Functions.getServerVariableAsString(schid, VIRTUALSERVER_UNIQUE_IDENTIFIER, &uid) != 0) {
        return NULL;
    }
    return uid;
}

static int server_matches_uid(uint64 schid, const char* expected_uid)
{
    char* uid = get_server_uid(schid);
    int matches;
    if (!uid) return 0;
    matches = !strcmp(uid, expected_uid);
    ts3Functions.freeMemory(uid);
    return matches;
}

static void request_auto_kick(uint64 schid, anyID client, const char* nickname)
{
    unsigned int err;
    if (!ts3Functions.requestClientKickFromServer) return;
    err = ts3Functions.requestClientKickFromServer(schid, client, TSG_KICK_REASON, NULL);
    if (err != 0) {
        tsg_print(schid, "Auto-kick for %s failed (error %u).", nickname, err);
    }
}

static void auto_kick_on_entry(uint64 schid, anyID client)
{
    const TSGAutoKick* entry;
    char* server;
    char* uid = NULL;
    anyID me;

    if (!auto_kick_list || !ts3Functions.getClientVariableAsString ||
        !get_self_id(schid, &me) || client == me) return;
    server = get_server_uid(schid);
    if (!server) return;

    if (ts3Functions.getClientVariableAsString(schid, client, CLIENT_UNIQUE_IDENTIFIER, &uid) == 0 && uid) {
        for (entry = auto_kick_list; entry; entry = entry->next) {
            if (!strcmp(entry->server, server) && !strcmp(entry->client, uid)) {
                request_auto_kick(schid, client, entry->nickname);
                break;
            }
        }
        ts3Functions.freeMemory(uid);
    }
    ts3Functions.freeMemory(server);
}

static void add_auto_kick_target(uint64 schid, anyID client)
{
    char* server;
    char* uid = NULL;
    char* nickname = NULL;
    anyID me;

    if (!client || !get_self_id(schid, &me) || client == me ||
        !ts3Functions.getClientVariableAsString) return;
    server = get_server_uid(schid);
    if (!server) return;

    if (ts3Functions.getClientVariableAsString(schid, client, CLIENT_UNIQUE_IDENTIFIER, &uid) == 0 &&
        uid && *uid && strlen(uid) < TSG_UID_MAX && *server && strlen(server) < TSG_UID_MAX) {
        ts3Functions.getClientVariableAsString(schid, client, CLIENT_NICKNAME, &nickname);
        if (add_auto_kick(server, uid, nickname && *nickname ? nickname : uid)) {
            save_preferences();
            tsg_print(schid, "Added %s to auto-kick on this server.", nickname && *nickname ? nickname : uid);
            request_auto_kick(schid, client, nickname && *nickname ? nickname : uid);
        } else {
            tsg_print(schid, "No new auto-kick entry was added.");
        }
    }
    if (nickname) ts3Functions.freeMemory(nickname);
    if (uid) ts3Functions.freeMemory(uid);
    ts3Functions.freeMemory(server);
}

static void toggle_channel_name(uint64 schid, uint64 channel)
{
    char* server = get_server_uid(schid);
    char* name = NULL;
    TSGChannelName** rule;
    if (!server) return;

    rule = find_channel_name_rule(server, channel);
    if (*rule) {
        TSGChannelName* removed = *rule;
        *rule = removed->next;
        save_preferences();
        tsg_print(schid, "Stopped guarding the channel name %s.", removed->name);
        free(removed);
    } else if (ts3Functions.getChannelVariableAsString &&
               ts3Functions.getChannelVariableAsString(schid, channel, CHANNEL_NAME, &name) == 0 &&
               name && add_channel_name_rule(server, channel, name)) {
        save_preferences();
        tsg_print(schid, "Guarding the channel name %s.", name);
    }
    if (name) ts3Functions.freeMemory(name);
    ts3Functions.freeMemory(server);
}

static void restore_channel_name(uint64 schid, const TSGChannelName* rule)
{
    char* name = NULL;
    unsigned int err;
    if (!ts3Functions.getChannelVariableAsString || !ts3Functions.setChannelVariableAsString ||
        !ts3Functions.flushChannelUpdates ||
        ts3Functions.getChannelVariableAsString(schid, rule->channel, CHANNEL_NAME, &name) != 0 || !name) return;

    if (strcmp(rule->name, name)) {
        err = ts3Functions.setChannelVariableAsString(schid, rule->channel, CHANNEL_NAME, rule->name);
        if (!err) err = ts3Functions.flushChannelUpdates(schid, rule->channel, NULL);
        if (err) tsg_print(schid, "Could not restore channel name %s (error %u).", rule->name, err);
    }
    ts3Functions.freeMemory(name);
}

static void restore_guarded_channel_names(uint64 schid, const char* server)
{
    const TSGChannelName* rule;
    for (rule = guarded_channel_names; rule; rule = rule->next) {
        if (!strcmp(rule->server, server)) restore_channel_name(schid, rule);
    }
}

static uint64 get_self_dbid(uint64 schid)
{
    TSGServerState* st = state_for(schid);
    anyID me;
    uint64 dbid = 0;

    if (!st || !get_self_id(schid, &me)) {
        return 0;
    }
    if (ts3Functions.getClientVariableAsUInt64 &&
        ts3Functions.getClientVariableAsUInt64(schid, me, CLIENT_DATABASE_ID, &dbid) == 0 && dbid) {
        st->self_dbid = dbid;
        return dbid;
    }
    return st->self_dbid;
}

static int guard_allow_window(uint64_t* window_start, unsigned int* actions,
                              uint64_t window_ms, unsigned int max_actions)
{
    uint64_t now = now_ms();
    if (!*window_start || now - *window_start > window_ms) {
        *window_start = now;
        *actions = 0;
    }
    if (*actions >= max_actions) {
        return 0;
    }
    (*actions)++;
    return 1;
}

static int group_guard_allow(TSGServerState* st)
{
    if (!st) return 0;
    return guard_allow_window(&st->group_guard_window_start_ms, &st->group_guard_actions,
                              TSG_GUARD_WINDOW_MS, TSG_GUARD_MAX_ACTIONS);
}

static int move_self(uint64 schid, uint64 channel, const char* password, const char* why)
{
    anyID me;
    TSGServerState* st = state_for(schid);
    unsigned int err;

    if (!st || !channel || !get_self_id(schid, &me) || !ts3Functions.requestClientMove) {
        return 0;
    }

    st->requested_channel = channel;
    err = ts3Functions.requestClientMove(schid, me, channel, password ? password : "", NULL);
    if (err != 0) {
        st->requested_channel = 0;
        tsg_log(schid, LogLevel_WARNING, "%s request failed immediately (error %u)", why, err);
        tsg_print(schid, "%s request failed (error %u).", why, err);
        return 0;
    }

    tsg_log(schid, LogLevel_INFO, "%s -> channel %llu", why, (unsigned long long)channel);
    return 1;
}

static void follow_move(uint64 schid, anyID clientID, uint64 newChannelID)
{
    TSGServerState* st = state_for(schid);
    uint64 my_channel;

    if (!st || !st->follow_client || clientID != st->follow_client || !newChannelID) {
        return;
    }

    my_channel = get_self_channel(schid);
    if (my_channel == newChannelID) {
        return;
    }

    move_self(schid, newChannelID, "", "AutoFollow");
}

static int parse_toggle(const char* value, int current, int* ok)
{
    *ok = 1;
    if (!value || !*value || !strcasecmp(value, "toggle")) {
        return !current;
    }
    if (!strcasecmp(value, "on") || !strcasecmp(value, "1") || !strcasecmp(value, "true")) {
        return 1;
    }
    if (!strcasecmp(value, "off") || !strcasecmp(value, "0") || !strcasecmp(value, "false")) {
        return 0;
    }
    *ok = 0;
    return current;
}

static const char* onoff(int value)
{
    return value ? TSG_ON : TSG_OFF;
}

static void print_status(uint64 schid)
{
    TSGServerState* st = state_for(schid);
    if (!st) {
        tsg_print(schid, "No free state slot for this server tab.");
        return;
    }

    tsg_print(schid,
             "[b]STATUS[/b]  AntiMove/AntiKick=%s | ServerKick=%s | TempBan=%s | EchoBack=%s | AutoAway=%s | GroupGuard=%s | HostMessage=%s | KickBack=%s | KickGuard=%s | Follow=%u",
             onoff(st->anti_move), onoff(st->anti_server_kick), onoff(st->anti_temp_ban),
             onoff(st->echo_back), onoff(st->auto_away), onoff(st->anti_group_removal),
             onoff(st->auto_close_host_message), onoff(st->kick_back), onoff(st->kick_guard), (unsigned int)st->follow_client);
}

static void print_help(uint64 schid)
{
    tsg_print(schid,
             "Commands: /tsg status | /tsg antimove [on|off|toggle] | /tsg serverkick [...] | /tsg tempban [...] | "
             "/tsg echo [...] | /tsg autoaway [...] | /tsg groups [...] | /tsg hostmessage [...] | /tsg logging [...] | "
             "/tsg kickback [...] | /tsg kickguard [...] | /tsg back [channelPassword] | /tsg follow <clientID|off> | /tsg help");
}

static void capture_group_state(uint64 schid, TSGServerState* st)
{
    anyID me;
    uint64 value = 0;
    uint64 channel = 0;

    if (!st || !get_self_id(schid, &me)) {
        return;
    }

    if (ts3Functions.getClientVariableAsUInt64 &&
        ts3Functions.getClientVariableAsUInt64(schid, me, CLIENT_DATABASE_ID, &value) == 0) {
        st->self_dbid = value;
    }

    value = 0;
    if (ts3Functions.getClientVariableAsUInt64 &&
        ts3Functions.getClientVariableAsUInt64(schid, me, CLIENT_CHANNEL_GROUP_ID, &value) == 0) {
        channel = get_self_channel(schid);
        if (channel) {
            st->tracked_channel_group = value;
            st->tracked_channel_for_group = channel;
        }
    }

    value = 0;
    if (ts3Functions.getServerVariableAsUInt64 &&
        ts3Functions.getServerVariableAsUInt64(schid, VIRTUALSERVER_DEFAULT_CHANNEL_GROUP, &value) == 0) {
        st->default_channel_group = value;
    }
}

/* The SDK exposes bookmark names and UUIDs, but not their server addresses.
   Only select a unique, case-insensitive name matching the connection host. */
static void find_and_free_bookmark(struct PluginBookmarkList* list, const char* host,
                                   char* uuid, size_t uuid_size, unsigned int* matches)
{
    int i;
    if (!list) return;
    for (i = 0; i < list->itemcount; ++i) {
        struct PluginBookmarkItem* item = &list->items[i];
        if (item->isFolder) {
            find_and_free_bookmark(item->folder, host, uuid, uuid_size, matches);
        } else {
            if (item->name && item->uuid && item->uuid[0] &&
                !strcasecmp(item->name, host)) {
                ++*matches;
                snprintf(uuid, uuid_size, "%s", item->uuid);
            }
            if (item->uuid) ts3Functions.freeMemory(item->uuid);
        }
        if (item->name) ts3Functions.freeMemory(item->name);
    }
    ts3Functions.freeMemory(list);
}

static void capture_reconnect_bookmark(TSGServerState* st)
{
    struct PluginBookmarkList* list = NULL;
    unsigned int matches = 0;
    char uuid[TSG_CONNECT_MAX] = {0};
    if (!st->host[0] || !ts3Functions.getBookmarkList || !ts3Functions.freeMemory ||
        !ts3Functions.guiConnectBookmark) return;
    if (ts3Functions.getBookmarkList(&list) != 0 || !list) return;
    find_and_free_bookmark(list, st->host, uuid, sizeof(uuid), &matches);
    snprintf(st->bookmark_uuid, sizeof(st->bookmark_uuid), "%s", matches == 1 ? uuid : "");
}

static void capture_channel(uint64 schid, TSGServerState* st, uint64 channel)
{
    char path[TSG_CONNECT_MAX] = {0};
    char password[TSG_CONNECT_MAX] = {0};
    if (channel && ts3Functions.getChannelConnectInfo &&
        ts3Functions.getChannelConnectInfo(schid, channel, path, password, sizeof(path)) == 0) {
        snprintf(st->channel_path, sizeof(st->channel_path), "%s", path);
        snprintf(st->channel_password, sizeof(st->channel_password), "%s", password);
    } else if (channel != st->channel_id) {
        st->channel_path[0] = '\0';
        st->channel_password[0] = '\0';
    }
    st->channel_id = channel;
}

static void capture_connection_snapshot(uint64 schid, TSGServerState* st, uint64 channel)
{
    char* nick = NULL;
    char* uid;
    char host[TSG_CONNECT_MAX] = {0};
    char server_pw[TSG_CONNECT_MAX] = {0};
    unsigned short port = 0;

    if (!st) {
        return;
    }

    if (ts3Functions.getServerConnectInfo &&
        ts3Functions.getServerConnectInfo(schid, host, &port, server_pw, sizeof(host)) == 0) {
        snprintf(st->host, sizeof(st->host), "%s", host);
        snprintf(st->server_password, sizeof(st->server_password), "%s", server_pw);
        st->port = port;
    }
    uid = get_server_uid(schid);
    if (uid) {
        snprintf(st->server_uid, sizeof(st->server_uid), "%s", uid);
        ts3Functions.freeMemory(uid);
    }

    if (ts3Functions.getClientSelfVariableAsString &&
        ts3Functions.getClientSelfVariableAsString(schid, CLIENT_NICKNAME, &nick) == 0 && nick) {
        snprintf(st->nickname, sizeof(st->nickname), "%s", nick);
        if (ts3Functions.freeMemory) {
            ts3Functions.freeMemory(nick);
        }
    }

    if (!channel) channel = get_self_channel(schid);
    if (channel) capture_channel(schid, st, channel);

    capture_group_state(schid, st);
    capture_reconnect_bookmark(st);
}

static void make_server_address(const TSGServerState* st, char* out, size_t out_sz)
{
    if (!st || !out || out_sz == 0) {
        return;
    }
    out[0] = '\0';
    if (!st->host[0]) {
        return;
    }

    if (strchr(st->host, ':') && st->host[0] != '[') {
        snprintf(out, out_sz, "[%s]:%u", st->host, (unsigned int)st->port);
    } else if (st->port) {
        snprintf(out, out_sz, "%s:%u", st->host, (unsigned int)st->port);
    } else {
        snprintf(out, out_sz, "%s", st->host);
    }
}

static void schedule_reconnect(uint64 schid, TSGServerState* st, int kind, uint64 delay_seconds,
                               uint64 kicked_channel, const char* kicker)
{
    if (!st) {
        return;
    }

    capture_connection_snapshot(schid, st, kicked_channel);
    if (!st->host[0]) {
        tsg_log(schid, LogLevel_WARNING, "Reconnect not scheduled: server connection info unavailable.");
        return;
    }

    state_lock();
    st->reconnect_pending = 1;
    st->reconnect_kind = kind;
    st->reconnect_at_ms = now_ms() + delay_seconds * 1000ULL;
    snprintf(st->reconnect_kicker, sizeof(st->reconnect_kicker), "%s", kicker ? kicker : "");
    st->restore_channel_until_ms = 0;
    st->kick_back_until_ms = 0;
    state_unlock();

    if (kind == TSG_RECONNECT_TEMP_BAN) {
        tsg_log(schid, LogLevel_INFO, "Temporary ban: reconnect scheduled in %llu sec.",
               (unsigned long long)delay_seconds);
    } else {
        tsg_log(schid, LogLevel_INFO, "Server kick: reconnect scheduled in %llu sec.",
               (unsigned long long)delay_seconds);
    }
}

static void inherit_state(uint64 old_schid, uint64 new_schid)
{
    TSGServerState* oldst;
    TSGServerState* newst = state_for(new_schid);
    if (!newst) {
        return;
    }

    state_lock();
    oldst = find_state_unlocked(old_schid);
    if (oldst && oldst != newst) {
        newst->anti_move = oldst->anti_move;
        newst->anti_server_kick = oldst->anti_server_kick;
        newst->anti_temp_ban = oldst->anti_temp_ban;
        newst->echo_back = oldst->echo_back;
        newst->auto_away = oldst->auto_away;
        newst->anti_group_removal = oldst->anti_group_removal;
        newst->auto_close_host_message = oldst->auto_close_host_message;
        newst->logging = oldst->logging;
        newst->kick_back = oldst->kick_back;
        newst->kick_guard = oldst->kick_guard;
        snprintf(newst->bookmark_uuid, sizeof(newst->bookmark_uuid), "%s", oldst->bookmark_uuid);
        newst->last_channel = oldst->last_channel;
        snprintf(newst->host, sizeof(newst->host), "%s", oldst->host);
        newst->port = oldst->port;
        snprintf(newst->server_password, sizeof(newst->server_password), "%s", oldst->server_password);
        snprintf(newst->nickname, sizeof(newst->nickname), "%s", oldst->nickname);
        if (!newst->channel_id) {
            newst->channel_id = oldst->channel_id;
            snprintf(newst->channel_path, sizeof(newst->channel_path), "%s", oldst->channel_path);
            snprintf(newst->channel_password, sizeof(newst->channel_password), "%s", oldst->channel_password);
        }
    }
    state_unlock();
}

static int should_suppress_echo(TSGServerState* st, anyID peer, uint64_t hash, int is_poke)
{
    uint64_t now = now_ms();
    if (!st) return 1;

    if (is_poke) {
        if (st->last_poke_echo_peer == peer && st->last_poke_echo_hash == hash &&
            now - st->last_poke_echo_ms <= TSG_ECHO_LOOP_WINDOW_MS) {
            return 1;
        }
    } else {
        if (st->last_text_echo_peer == peer && st->last_text_echo_hash == hash &&
            now - st->last_text_echo_ms <= TSG_ECHO_LOOP_WINDOW_MS) {
            return 1;
        }
    }
    return 0;
}

static void remember_echo(TSGServerState* st, anyID peer, uint64_t hash, int is_poke)
{
    uint64_t now = now_ms();
    if (!st) return;
    if (is_poke) {
        st->last_poke_echo_peer = peer;
        st->last_poke_echo_hash = hash;
        st->last_poke_echo_ms = now;
    } else {
        st->last_text_echo_peer = peer;
        st->last_text_echo_hash = hash;
        st->last_text_echo_ms = now;
    }
}

static int set_auto_away_state(uint64 schid, int away)
{
    if (!ts3Functions.setClientSelfVariableAsInt || !ts3Functions.flushClientSelfUpdates ||
        ts3Functions.setClientSelfVariableAsInt(schid, CLIENT_AWAY, away ? AWAY_ZZZ : AWAY_NONE) != 0) {
        return 0;
    }

    if (ts3Functions.setClientSelfVariableAsString) {
        ts3Functions.setClientSelfVariableAsString(schid, CLIENT_AWAY_MESSAGE,
                                                    away ? "Auto Away - inactive for 5 minutes" : "");
    }
    return ts3Functions.flushClientSelfUpdates(schid, NULL) == 0;
}

static void update_auto_away(uint64 schid, int idle)
{
    TSGServerState* st;
    int enabled;
    int owned;
    anyID me;
    int current_away = AWAY_NONE;
    int conn = STATUS_DISCONNECTED;

    state_lock();
    st = find_state_unlocked(schid);
    if (!st) {
        state_unlock();
        return;
    }
    enabled = st->auto_away;
    owned = st->auto_away_owned;
    state_unlock();

    if ((!enabled && !owned) || !ts3Functions.getConnectionStatus ||
        ts3Functions.getConnectionStatus(schid, &conn) != 0 || conn != STATUS_CONNECTION_ESTABLISHED) {
        return;
    }
    if ((!ts3Functions.getClientSelfVariableAsInt ||
         ts3Functions.getClientSelfVariableAsInt(schid, CLIENT_AWAY, &current_away) != 0) &&
        (!ts3Functions.getClientVariableAsInt || !get_self_id(schid, &me) ||
         ts3Functions.getClientVariableAsInt(schid, me, CLIENT_AWAY, &current_away) != 0)) {
        return;
    }

    if (enabled && idle && current_away == AWAY_NONE) {
        owned = set_auto_away_state(schid, 1);
    } else if (owned && (!enabled || !idle || current_away == AWAY_NONE)) {
        owned = current_away != AWAY_NONE && !set_auto_away_state(schid, 0);
    }
    state_lock();
    st = find_state_unlocked(schid);
    if (st) st->auto_away_owned = owned;
    state_unlock();
}

static TSGReconnectTask pop_reconnect_task(uint64_t now)
{
    TSGReconnectTask task;
    size_t i;
    memset(&task, 0, sizeof(task));

    state_lock();
    for (i = 0; i < TSG_MAX_SERVERS; ++i) {
        TSGServerState* st = &states[i];
        if (!st->used || !st->reconnect_pending || now < st->reconnect_at_ms) {
            continue;
        }

        st->reconnect_pending = 0;
        task.valid = 1;
        task.old_schid = st->schid;
        task.kind = st->reconnect_kind;
        snprintf(task.bookmark_uuid, sizeof(task.bookmark_uuid), "%s", st->bookmark_uuid);
        snprintf(task.server_uid, sizeof(task.server_uid), "%s", st->server_uid);
        if (st->kick_back) snprintf(task.kicker, sizeof(task.kicker), "%s", st->reconnect_kicker);
        make_server_address(st, task.address, sizeof(task.address));
        snprintf(task.server_password, sizeof(task.server_password), "%s", st->server_password);
        snprintf(task.nickname, sizeof(task.nickname), "%s", st->nickname);
        task.channel_id = st->channel_id;
        snprintf(task.channel_path, sizeof(task.channel_path), "%s", st->channel_path);
        snprintf(task.channel_password, sizeof(task.channel_password), "%s", st->channel_password);
        break;
    }
    state_unlock();
    return task;
}

static void run_reconnect_task(const TSGReconnectTask* task)
{
    uint64 new_schid = 0;
    unsigned int err;

    if (!task || !task->valid || !task->address[0]) {
        return;
    }

    /* Disconnect callbacks can run before the client finishes teardown. Keep
       the task pending until the handler is ready, and never connect reentrantly
       from the disconnect callback. */
    if (ts3Functions.getConnectionStatus) {
        int status = STATUS_DISCONNECTED;
        if (ts3Functions.getConnectionStatus(task->old_schid, &status) == 0 &&
            status != STATUS_DISCONNECTED) {
            TSGServerState* st;
            state_lock();
            st = find_state_unlocked(task->old_schid);
            if (st && !st->reconnect_pending) {
                st->reconnect_pending = 1;
                st->reconnect_at_ms = now_ms() + TSG_RECONNECT_RETRY_MS;
            }
            state_unlock();
            return;
        }
    }

    if (task->bookmark_uuid[0]) {
        if (!ts3Functions.guiConnectBookmark) return;
        tsg_ui_keep_reconnect_in_background();
        err = ts3Functions.guiConnectBookmark(PLUGIN_CONNECT_TAB_NEW_IF_CURRENT_CONNECTED,
                                              task->bookmark_uuid, &new_schid);
    } else {
        if (!ts3Functions.guiConnect) return;
        tsg_ui_keep_reconnect_in_background();
        tsg_log(task->old_schid, LogLevel_WARNING,
                "No unique bookmark named after the server host; using default connection settings.");
        err = ts3Functions.guiConnect(
        PLUGIN_CONNECT_TAB_NEW_IF_CURRENT_CONNECTED,
        "TSGuard reconnect",
        task->address,
        task->server_password,
        task->nickname,
        task->channel_path,
        task->channel_password,
        "", "", "", "", "", "", "",
        &new_schid);
    }

    if (err != 0) {
        tsg_log(task->old_schid, LogLevel_WARNING, "Auto reconnect failed (error %u).", err);
        tsg_print(0, "Auto reconnect failed. Use your normal bookmark/connect action if this server uses a non-default identity/profile.");
        return;
    }

    {
        TSGServerState* st;
        if (new_schid) inherit_state(task->old_schid, new_schid);
        state_lock();
        st = find_state_unlocked(new_schid ? new_schid : task->old_schid);
        if (st) {
            st->restore_channel = task->channel_id;
            snprintf(st->restore_password, sizeof(st->restore_password), "%s", task->channel_password);
            snprintf(st->restore_server_uid, sizeof(st->restore_server_uid), "%s", task->server_uid);
            st->restore_channel_until_ms = now_ms() + TSG_RESTORE_CHANNEL_TIMEOUT_MS;
            snprintf(st->kick_back_target, sizeof(st->kick_back_target), "%s", task->kicker);
            st->kick_back_until_ms = task->kicker[0] && task->server_uid[0] ? st->restore_channel_until_ms : 0;
        }
        state_unlock();
    }
    tsg_log(new_schid ? new_schid : task->old_schid, LogLevel_INFO,
           "Auto reconnect requested after %s via %s.",
           task->kind == TSG_RECONNECT_TEMP_BAN ? "temporary ban expiry" : "server kick",
           task->bookmark_uuid[0] ? "saved bookmark" : "generic connection");
}

static void restore_reconnect_channel(uint64 schid, uint64_t now)
{
    TSGServerState* st;
    uint64 channel = 0;
    int pending = 0;
    uint64 current = 0;
    char password[TSG_CONNECT_MAX];
    char expected_uid[TSG_UID_MAX];
    char kicker[TSG_UID_MAX];
    int status;

    state_lock();
    st = find_state_unlocked(schid);
    if (st && st->restore_channel_until_ms) {
        if (now >= st->restore_channel_until_ms) st->restore_channel_until_ms = 0;
        else {
            pending = 1;
            channel = st->restore_channel;
        }
    }
    state_unlock();

    if (!pending || !ts3Functions.getConnectionStatus ||
        ts3Functions.getConnectionStatus(schid, &status) != 0 || status != STATUS_CONNECTION_ESTABLISHED ||
        (channel && !(current = get_self_channel(schid)))) return;

    state_lock();
    snprintf(password, sizeof(password), "%s", st->restore_password);
    snprintf(expected_uid, sizeof(expected_uid), "%s", st->restore_server_uid);
    snprintf(kicker, sizeof(kicker), "%s", st->kick_back_until_ms > now && st->kick_back ? st->kick_back_target : "");
    st->restore_channel_until_ms = 0;
    state_unlock();

    if (expected_uid[0] && !server_matches_uid(schid, expected_uid)) return;
    if (channel && current != channel) move_self(schid, channel, password, "Restore channel after reconnect");
    if (kicker[0] && ts3Functions.requestClientIDs) {
        ts3Functions.requestClientIDs(schid, kicker, NULL);
    }
}

static int auto_close_host_message(void)
{
    size_t i;
    uint64_t now;
    int enabled = 0;

    state_lock();
    now = now_ms();
    for (i = 0; i < TSG_MAX_SERVERS; ++i) {
        const TSGServerState* st = &states[i];
        if (st->used && st->auto_close_host_message && st->host_message_close_until_ms >= now &&
            st->host_message_close_until_ms) {
            enabled = 1;
            break;
        }
    }
    state_unlock();
    return enabled;
}

static void ui_tick(void)
{
    uint64 schids[TSG_MAX_SERVERS];
    size_t count = 0;
    size_t i;
    int check_dialogs = 0;
    int idle;
    uint64_t now;
    TSGReconnectTask task;

    state_lock();
    now = now_ms();
    for (i = 0; i < TSG_MAX_SERVERS; ++i) {
        TSGServerState* st = &states[i];
        if (!st->used || !st->schid) continue;
        schids[count++] = st->schid;
        if (st->is_talking) last_activity_ms = now;
        if (st->host_message_close_until_ms) {
            check_dialogs |= st->auto_close_host_message;
            if (now >= st->host_message_close_until_ms) st->host_message_close_until_ms = 0;
        }
    }
    idle = now - last_activity_ms >= TSG_AUTO_AWAY_MS;
    state_unlock();

    if (check_dialogs) tsg_ui_close_host_messages();
    for (i = 0; i < count; ++i) {
        update_auto_away(schids[i], idle);
        restore_reconnect_channel(schids[i], now);
    }
    task = pop_reconnect_task(now);
    if (task.valid) run_reconnect_task(&task);
}

static struct PluginHotkey* make_hotkey(const char* keyword, const char* description)
{
    struct PluginHotkey* hk = (struct PluginHotkey*)calloc(1, sizeof(*hk));
    if (!hk) return NULL;
    snprintf(hk->keyword, PLUGIN_HOTKEY_BUFSZ, "%s", keyword);
    snprintf(hk->description, PLUGIN_HOTKEY_BUFSZ, "%s", description);
    return hk;
}

static struct PluginMenuItem* make_menu(enum PluginMenuType type, int id, const char* text)
{
    struct PluginMenuItem* item = (struct PluginMenuItem*)calloc(1, sizeof(*item));
    if (!item) return NULL;
    item->type = type;
    item->id = id;
    snprintf(item->text, PLUGIN_MENU_BUFSZ, "%s", text);
    item->icon[0] = '\0';
    return item;
}

static uint64_t current_server(void)
{
    return ts3Functions.getCurrentServerConnectionHandlerID ? ts3Functions.getCurrentServerConnectionHandlerID() : 0;
}

static void populate_controls(uint64_t server, void* menu);
static void select_control(uint64_t server, int id);

TSG_EXPORT const char* ts3plugin_name(void) { return "TSGuard"; }
TSG_EXPORT const char* ts3plugin_version(void) { return TSG_VERSION; }
TSG_EXPORT int ts3plugin_apiVersion(void) { return TSG_PLUGIN_API_VERSION; }
TSG_EXPORT const char* ts3plugin_author(void) { return "Blond"; }
TSG_EXPORT const char* ts3plugin_description(void)
{
    return "TeamSpeak 3 QoL guard for Windows and Linux: AntiMove/AntiKick, optional reconnect-after-kick/expired-temp-ban, echo-back, Auto Away, group-removal restore, AutoFollow and logging.";
}

TSG_EXPORT void ts3plugin_setFunctionPointers(const struct TS3Functions funcs)
{
    ts3Functions = funcs;
}

TSG_EXPORT int ts3plugin_init(void)
{
    uint64* schids = NULL;
    size_t i;

    memset(states, 0, sizeof(states));
    load_preferences();
    if (ts3Functions.freeMemory && ts3Functions.getServerConnectionHandlerList &&
        ts3Functions.getServerConnectionHandlerList(&schids) == 0 && schids) {
        for (i = 0; schids[i]; ++i) {
            TSGServerState* st = state_for(schids[i]);
            int status;
            if (st && ts3Functions.getConnectionStatus &&
                ts3Functions.getConnectionStatus(schids[i], &status) == 0 &&
                status == STATUS_CONNECTION_ESTABLISHED) {
                capture_connection_snapshot(schids[i], st, 0);
                restore_guarded_channel_names(schids[i], st->server_uid);
            }
        }
        ts3Functions.freeMemory(schids);
    }
    note_activity();
    tsg_ui_start(ui_tick, note_activity, auto_close_host_message);
    tsg_ui_hook_controls(current_server, populate_controls, select_control);
    tsg_log(0, LogLevel_INFO, "Loaded");
    return 0;
}

TSG_EXPORT void ts3plugin_shutdown(void)
{
    tsg_ui_stop();
    while (auto_kick_list) {
        TSGAutoKick* next = auto_kick_list->next;
        free(auto_kick_list);
        auto_kick_list = next;
    }
    while (guarded_channel_names) {
        TSGChannelName* next = guarded_channel_names->next;
        free(guarded_channel_names);
        guarded_channel_names = next;
    }
    free(pluginID);
    pluginID = NULL;
    memset(states, 0, sizeof(states));
}

TSG_EXPORT int ts3plugin_requestAutoload(void) { return 0; }
TSG_EXPORT int ts3plugin_offersConfigure(void) { return PLUGIN_OFFERS_NO_CONFIGURE; }

TSG_EXPORT void ts3plugin_registerPluginID(const char* id)
{
    size_t n;
    free(pluginID);
    pluginID = NULL;
    if (!id) return;
    n = strlen(id) + 1;
    pluginID = (char*)malloc(n);
    if (pluginID) memcpy(pluginID, id, n);
}

TSG_EXPORT const char* ts3plugin_commandKeyword(void) { return "tsg"; }

TSG_EXPORT void ts3plugin_freeMemory(void* data)
{
    free(data);
}

TSG_EXPORT void ts3plugin_initHotkeys(struct PluginHotkey*** hotkeys)
{
    if (!hotkeys) return;
    *hotkeys = (struct PluginHotkey**)calloc(10, sizeof(struct PluginHotkey*));
    if (!*hotkeys) return;

    (*hotkeys)[0] = make_hotkey("tsg_toggle_antimove", "TSGuard: Toggle AntiMove / AntiKick");
    (*hotkeys)[1] = make_hotkey("tsg_toggle_serverkick", "TSGuard: Toggle Anti Server Kick");
    (*hotkeys)[2] = make_hotkey("tsg_toggle_tempban", "TSGuard: Toggle Anti Server Temporary Ban");
    (*hotkeys)[3] = make_hotkey("tsg_toggle_echo", "TSGuard: Toggle Poke/Message Back");
    (*hotkeys)[4] = make_hotkey("tsg_toggle_autoaway", "TSGuard: Toggle Auto Away");
    (*hotkeys)[5] = make_hotkey("tsg_toggle_groups", "TSGuard: Toggle Anti Group Removal");
    (*hotkeys)[6] = make_hotkey("tsg_toggle_hostmessage", "TSGuard: Toggle Auto Close Server Message");
    (*hotkeys)[7] = make_hotkey("tsg_return_last", "TSGuard: Return to last channel");
    (*hotkeys)[8] = make_hotkey("tsg_stop_follow", "TSGuard: Stop AutoFollow");
    (*hotkeys)[9] = NULL;
}

TSG_EXPORT void ts3plugin_initMenus(struct PluginMenuItem*** menuItems, char** menuIcon)
{
    size_t n = 0;
    if (menuIcon) *menuIcon = NULL;
    if (!menuItems) return;

    *menuItems = calloc(5, sizeof(**menuItems));
    if (!*menuItems) return;

    (*menuItems)[n++] = make_menu(PLUGIN_MENU_TYPE_CLIENT, TSG_MENU_FOLLOW_CLIENT, "Follow/unfollow client");
    (*menuItems)[n++] = make_menu(PLUGIN_MENU_TYPE_CLIENT, TSG_MENU_ADD_AUTO_KICK, "Add to auto-kick (this server)");
    (*menuItems)[n++] = make_menu(PLUGIN_MENU_TYPE_CHANNEL, TSG_MENU_GUARD_CHANNEL_NAME, "Guard / unguard channel name");
    (*menuItems)[n++] = make_menu(PLUGIN_MENU_TYPE_GLOBAL, TSG_MENU_OPEN_CONTROLS, "Controls");
}

static int* toggle_value(TSGServerState* st, const TSGToggle* toggle)
{
    return (int*)((char*)st + toggle->offset);
}

static void apply_toggle(uint64 schid, TSGServerState* st, const TSGToggle* toggle, const char* argument)
{
    int* current = toggle_value(st, toggle);
    int ok;
    int value;
    state_lock();
    value = parse_toggle(argument, *current, &ok);
    *current = value;
    state_unlock();
    if (!ok) {
        tsg_print(schid, "Usage: /tsg %s [on|off|toggle]", toggle->command);
        return;
    }
    persist_state_options(st);
    tsg_print(schid, "%s %s.", toggle->label, onoff(value));
    if (value && (toggle->id == TSG_MENU_TOGGLE_SERVER_KICK || toggle->id == TSG_MENU_TOGGLE_TEMP_BAN)) {
        capture_connection_snapshot(schid, st, 0);
    } else if (toggle->id == TSG_MENU_TOGGLE_GROUP_GUARD) {
        capture_group_state(schid, st);
    }
}

TSG_EXPORT int ts3plugin_processCommand(uint64 schid, const char* command)
{
    char buf[TSG_COMMAND_MAX];
    char* save = NULL;
    const char* cmd;
    char* arg;
    TSGServerState* st = state_for(schid);
    size_t i;

    if (!st) return 0;

    snprintf(buf, sizeof(buf), "%s", command ? command : "");
    cmd = strtok_r(buf, " \t", &save);
    arg = strtok_r(NULL, " \t", &save);

    if (!cmd || !strcasecmp(cmd, "status")) {
        print_status(schid);
        return 0;
    }
    if (!strcasecmp(cmd, "help")) {
        print_help(schid);
        return 0;
    }
    if (!strcasecmp(cmd, "antikick")) cmd = "antimove";
    if (!strcasecmp(cmd, "groupguard")) cmd = "groups";
    if (!strcasecmp(cmd, "servermessage")) cmd = "hostmessage";
    for (i = 0; i < sizeof(toggles) / sizeof(toggles[0]); ++i) {
        if (!strcasecmp(cmd, toggles[i].command)) {
            apply_toggle(schid, st, &toggles[i], arg);
            return 0;
        }
    }
    if (!strcasecmp(cmd, "back")) {
        if (!st->last_channel) tsg_print(schid, "No previous channel recorded yet.");
        else move_self(schid, st->last_channel, arg ? arg : "", "ReturnLast");
        return 0;
    }
    if (!strcasecmp(cmd, "follow")) {
        if (!arg) {
            tsg_print(schid, "Usage: /tsg follow <clientID|off>");
            return 0;
        }
        if (!strcasecmp(arg, "off") || !strcmp(arg, "0")) {
            st->follow_client = 0;
            tsg_print(schid, "AutoFollow %s.", TSG_OFF);
            return 0;
        }
        {
            unsigned long id = strtoul(arg, NULL, 10);
            uint64 channel = 0;
            if (id == 0 || id > 65535UL) {
                tsg_print(schid, "Invalid client ID: %s", arg);
                return 0;
            }
            st->follow_client = (anyID)id;
            if (ts3Functions.getChannelOfClient &&
                ts3Functions.getChannelOfClient(schid, st->follow_client, &channel) == 0 && channel) {
                tsg_print(schid, "AutoFollow client %u %s.", (unsigned int)st->follow_client, TSG_ON);
                follow_move(schid, st->follow_client, channel);
            } else {
                tsg_print(schid, "Following client %u; channel isn't resolved yet.", (unsigned int)st->follow_client);
            }
        }
        return 0;
    }

    print_help(schid);
    return 0;
}

TSG_EXPORT void ts3plugin_onHotkeyEvent(const char* keyword)
{
    uint64 schid = ts3Functions.getCurrentServerConnectionHandlerID ? ts3Functions.getCurrentServerConnectionHandlerID() : 0;
    TSGServerState* st = state_for(schid);
    if (!st || !keyword) return;

    for (size_t i = 0; i < sizeof(toggles) / sizeof(toggles[0]); ++i) {
        if (toggles[i].hotkey && !strcmp(keyword, toggles[i].hotkey)) {
            apply_toggle(schid, st, &toggles[i], NULL);
            return;
        }
    }
    if (!strcmp(keyword, "tsg_return_last")) ts3plugin_processCommand(schid, "back");
    else if (!strcmp(keyword, "tsg_stop_follow")) ts3plugin_processCommand(schid, "follow off");
}

static void populate_controls(uint64_t server, void* menu)
{
    uint64 schid = (uint64)server;
    TSGServerState* st = state_for(schid);
    const TSGAutoKick* entry;
    char* uid;
    int id = TSG_MENU_REMOVE_AUTO_KICK;
    int separator_added = 0;
    if (!st) return;

    for (size_t i = 0; i < sizeof(toggles) / sizeof(toggles[0]); ++i) {
        tsg_ui_add_action(menu, toggles[i].id, toggles[i].label, *toggle_value(st, &toggles[i]));
    }
    tsg_ui_add_separator(menu);
    tsg_ui_add_action(menu, TSG_MENU_RETURN_LAST, "Return to last channel", -1);

    if (!auto_kick_list || !(uid = get_server_uid(schid))) return;
    for (entry = auto_kick_list; entry; entry = entry->next, ++id) {
        char label[TSG_NICK_MAX + 32];
        if (strcmp(entry->server, uid)) continue;
        if (!separator_added) {
            tsg_ui_add_separator(menu);
            separator_added = 1;
        }
        snprintf(label, sizeof(label), "Remove from auto-kick: %s", entry->nickname);
        tsg_ui_add_action(menu, id, label, -1);
    }
    ts3Functions.freeMemory(uid);
}

static void select_control(uint64_t server, int id)
{
    uint64 schid = (uint64)server;
    TSGServerState* st = state_for(schid);
    if (!st) return;
    for (size_t i = 0; i < sizeof(toggles) / sizeof(toggles[0]); ++i) {
        if (toggles[i].id == id) {
            apply_toggle(schid, st, &toggles[i], NULL);
            return;
        }
    }
    if (id == TSG_MENU_RETURN_LAST) {
        ts3plugin_processCommand(schid, "back");
    } else if (id >= TSG_MENU_REMOVE_AUTO_KICK) {
        TSGAutoKick** entry = &auto_kick_list;
        int index = TSG_MENU_REMOVE_AUTO_KICK;
        while (*entry && index < id) {
            entry = &(*entry)->next;
            ++index;
        }
        if (*entry) {
            TSGAutoKick* removed = *entry;
            *entry = removed->next;
            save_preferences();
            tsg_print(schid, "Removed %s from auto-kick.", removed->nickname);
            free(removed);
        }
    }
}

TSG_EXPORT void ts3plugin_onMenuItemEvent(uint64 schid, enum PluginMenuType type, int menuItemID, uint64 selectedItemID)
{
    TSGServerState* st = state_for(schid);
    if (!st) return;

    if (type == PLUGIN_MENU_TYPE_CHANNEL && menuItemID == TSG_MENU_GUARD_CHANNEL_NAME) {
        toggle_channel_name(schid, selectedItemID);
        return;
    }

    if (type == PLUGIN_MENU_TYPE_CLIENT && menuItemID == TSG_MENU_ADD_AUTO_KICK) {
        add_auto_kick_target(schid, (anyID)selectedItemID);
        return;
    }

    if (type == PLUGIN_MENU_TYPE_CLIENT && menuItemID == TSG_MENU_FOLLOW_CLIENT) {
        anyID target = (anyID)selectedItemID;
        if (st->follow_client == target) {
            st->follow_client = 0;
            tsg_print(schid, "AutoFollow %s for client %u.", TSG_OFF, (unsigned int)target);
        } else {
            uint64 channel = 0;
            st->follow_client = target;
            tsg_print(schid, "AutoFollow client %u %s.", (unsigned int)target, TSG_ON);
            if (ts3Functions.getChannelOfClient && ts3Functions.getChannelOfClient(schid, target, &channel) == 0) {
                follow_move(schid, target, channel);
            }
        }
        return;
    }

    if (type == PLUGIN_MENU_TYPE_GLOBAL && menuItemID == TSG_MENU_OPEN_CONTROLS) {
        tsg_ui_open_menu(schid, populate_controls, select_control);
    }
}

TSG_EXPORT void ts3plugin_onConnectStatusChangeEvent(uint64 schid, int newStatus, unsigned int errorNumber)
{
    TSGServerState* st = state_for(schid);
    int background_reconnect = 0;
    (void)errorNumber;
    if (!st) return;

    state_lock();
    if (newStatus == STATUS_CONNECTED || newStatus == STATUS_CONNECTION_ESTABLISHING ||
        newStatus == STATUS_CONNECTION_ESTABLISHED) {
        st->host_message_close_until_ms = now_ms() + TSG_HOST_MESSAGE_CLOSE_MS;
        background_reconnect = st->restore_channel_until_ms >= now_ms() && st->restore_channel_until_ms;
    } else if (newStatus == STATUS_DISCONNECTED) {
        st->host_message_close_until_ms = 0;
        st->auto_away_owned = 0;
        st->is_talking = 0;
        st->requested_channel = 0;
    }
    if (newStatus == STATUS_CONNECTION_ESTABLISHED) {
        st->reconnect_pending = 0;
    }
    state_unlock();
    if (background_reconnect) tsg_ui_keep_reconnect_in_background();

    if (newStatus == STATUS_CONNECTION_ESTABLISHED) {
        anyID* clients = NULL;
        size_t i;
        st->server_uid[0] = '\0';
        capture_connection_snapshot(schid, st, 0);
        restore_guarded_channel_names(schid, st->server_uid);
        if (auto_kick_list && ts3Functions.getClientList && ts3Functions.freeMemory &&
            ts3Functions.getClientList(schid, &clients) == 0 && clients) {
            for (i = 0; clients[i]; ++i) auto_kick_on_entry(schid, clients[i]);
            ts3Functions.freeMemory(clients);
        }
    }
}

TSG_EXPORT void ts3plugin_onTalkStatusChangeEvent(uint64 schid, int status, int isReceivedWhisper, anyID clientID)
{
    TSGServerState* st = state_for(schid);
    anyID me;
    (void)isReceivedWhisper;
    if (!st || !get_self_id(schid, &me) || clientID != me) return;

    state_lock();
    st->is_talking = status == STATUS_TALKING;
    last_activity_ms = now_ms();
    state_unlock();
}

TSG_EXPORT void ts3plugin_onClientMoveEvent(uint64 schid, anyID clientID, uint64 oldChannelID, uint64 newChannelID,
                                           int visibility, const char* moveMessage)
{
    anyID me;
    TSGServerState* st = state_for(schid);
    (void)moveMessage;
    if (!st) return;

    if (visibility == ENTER_VISIBILITY && newChannelID) auto_kick_on_entry(schid, clientID);
    follow_move(schid, clientID, newChannelID);

    if (newChannelID && get_self_id(schid, &me) && clientID == me) {
        if (newChannelID != st->requested_channel && oldChannelID && oldChannelID != newChannelID) {
            st->last_channel = oldChannelID;
        }
        st->requested_channel = 0;
        capture_channel(schid, st, newChannelID);
        capture_group_state(schid, st);
    }
}

TSG_EXPORT void ts3plugin_onClientMoveSubscriptionEvent(uint64 schid, anyID clientID, uint64 oldChannelID,
                                                       uint64 newChannelID, int visibility)
{
    (void)oldChannelID;
    if (visibility == ENTER_VISIBILITY && newChannelID) auto_kick_on_entry(schid, clientID);
}

TSG_EXPORT void ts3plugin_onClientMoveMovedEvent(uint64 schid, anyID clientID, uint64 oldChannelID, uint64 newChannelID,
                                                int visibility, anyID moverID, const char* moverName,
                                                const char* moverUniqueIdentifier, const char* moveMessage)
{
    anyID me;
    TSGServerState* st = state_for(schid);
    (void)moverUniqueIdentifier;
    if (!st) return;

    if (visibility == ENTER_VISIBILITY && newChannelID) auto_kick_on_entry(schid, clientID);
    follow_move(schid, clientID, newChannelID);
    if (!get_self_id(schid, &me) || clientID != me) return;

    st->last_channel = oldChannelID;
    if (st->logging) {
        tsg_print(schid, "Moved by %s (%u): %llu -> %llu%s%s",
                 moverName ? moverName : "unknown", (unsigned int)moverID,
                 (unsigned long long)oldChannelID, (unsigned long long)newChannelID,
                 (moveMessage && *moveMessage) ? " | " : "",
                 (moveMessage && *moveMessage) ? moveMessage : "");
    }

    if (st->anti_move && oldChannelID) {
        if (!move_self(schid, oldChannelID, "", "AntiMove")) {
            tsg_print(schid, "AntiMove couldn't return you. Channel may require a password or permission.");
        }
    }
}

TSG_EXPORT void ts3plugin_onClientKickFromChannelEvent(uint64 schid, anyID clientID, uint64 oldChannelID, uint64 newChannelID,
                                                       int visibility, anyID kickerID, const char* kickerName,
                                                       const char* kickerUniqueIdentifier, const char* kickMessage)
{
    anyID me;
    TSGServerState* st = state_for(schid);
    (void)kickerUniqueIdentifier;
    if (!st) return;

    if (visibility == ENTER_VISIBILITY && newChannelID) auto_kick_on_entry(schid, clientID);
    follow_move(schid, clientID, newChannelID);
    if (!get_self_id(schid, &me) || clientID != me) return;

    st->last_channel = oldChannelID;
    if (st->logging) {
        tsg_print(schid, "Channel-kicked by %s (%u)%s%s",
                 kickerName ? kickerName : "unknown", (unsigned int)kickerID,
                 (kickMessage && *kickMessage) ? ": " : "",
                 (kickMessage && *kickMessage) ? kickMessage : "");
    }

    if (st->anti_move && oldChannelID) {
        capture_channel(schid, st, oldChannelID);
        if (!move_self(schid, oldChannelID, st->channel_password, "AntiKick")) {
            tsg_print(schid, "AntiKick couldn't return you. Try /tsg back <password> for password-protected channels.");
            capture_channel(schid, st, newChannelID);
        }
    } else if (newChannelID) {
        capture_channel(schid, st, newChannelID);
    }
}

TSG_EXPORT void ts3plugin_onClientKickFromServerEvent(uint64 schid, anyID clientID, uint64 oldChannelID, uint64 newChannelID,
                                                      int visibility, anyID kickerID, const char* kickerName,
                                                      const char* kickerUniqueIdentifier, const char* kickMessage)
{
    anyID me;
    TSGServerState* st = state_for(schid);
    const char* kicker = NULL;
    (void)newChannelID;
    (void)visibility;
    if (!st || !get_self_id(schid, &me)) return;

    if (kickerID && kickerID != me && kickerID != clientID && kickerUniqueIdentifier && *kickerUniqueIdentifier &&
        (!kickMessage || strcmp(kickMessage, TSG_KICK_REASON))) kicker = kickerUniqueIdentifier;

    if (clientID != me) {
        if (st->kick_guard && kicker) {
            request_auto_kick(schid, kickerID, kickerName && *kickerName ? kickerName : kicker);
        }
        return;
    }

    if (oldChannelID) st->last_channel = oldChannelID;
    st->follow_client = 0;

    if (st->logging) {
        tsg_log(schid, LogLevel_INFO, "Server-kicked by %s (%u): %s",
               kickerName ? kickerName : "unknown", (unsigned int)kickerID,
               (kickMessage && *kickMessage) ? kickMessage : "(no reason)");
    }

    if (st->anti_server_kick) {
        schedule_reconnect(schid, st, TSG_RECONNECT_SERVER_KICK, 1, oldChannelID, st->kick_back ? kicker : NULL);
    }
}

TSG_EXPORT void ts3plugin_onClientIDsEvent(uint64 schid, const char* uniqueClientIdentifier, anyID clientID,
                                         const char* clientName)
{
    TSGServerState* st = state_for(schid);
    anyID me;
    if (!st || !st->kick_back || st->kick_back_until_ms <= now_ms() || !uniqueClientIdentifier ||
        !*uniqueClientIdentifier || strcmp(st->kick_back_target, uniqueClientIdentifier) ||
        !clientID || !get_self_id(schid, &me) || clientID == me ||
        !server_matches_uid(schid, st->restore_server_uid)) return;

    st->kick_back_until_ms = 0;
    request_auto_kick(schid, clientID, clientName && *clientName ? clientName : uniqueClientIdentifier);
}

TSG_EXPORT void ts3plugin_onUpdateChannelEditedEvent(uint64 schid, uint64 channelID, anyID invokerID,
                                                   const char* invokerName, const char* invokerUniqueIdentifier)
{
    TSGChannelName* rule;
    char* server;
    (void)invokerID;
    (void)invokerName;
    (void)invokerUniqueIdentifier;
    if (!guarded_channel_names || !(server = get_server_uid(schid))) return;
    rule = *find_channel_name_rule(server, channelID);
    ts3Functions.freeMemory(server);
    if (rule) restore_channel_name(schid, rule);
}

TSG_EXPORT void ts3plugin_onDelChannelEvent(uint64 schid, uint64 channelID, anyID invokerID,
                                          const char* invokerName, const char* invokerUniqueIdentifier)
{
    TSGChannelName** rule;
    char* server;
    (void)invokerID;
    (void)invokerName;
    (void)invokerUniqueIdentifier;
    if (!guarded_channel_names || !(server = get_server_uid(schid))) return;
    rule = find_channel_name_rule(server, channelID);
    ts3Functions.freeMemory(server);
    if (*rule) {
        TSGChannelName* removed = *rule;
        *rule = removed->next;
        free(removed);
        save_preferences();
    }
}

TSG_EXPORT void ts3plugin_onClientBanFromServerEvent(uint64 schid, anyID clientID, uint64 oldChannelID, uint64 newChannelID,
                                                     int visibility, anyID kickerID, const char* kickerName,
                                                     const char* kickerUniqueIdentifier, uint64 banTime,
                                                     const char* kickMessage)
{
    anyID me;
    TSGServerState* st = state_for(schid);
    (void)newChannelID;
    (void)visibility;
    (void)kickerUniqueIdentifier;
    if (!st || !get_self_id(schid, &me) || clientID != me) return;

    if (oldChannelID) st->last_channel = oldChannelID;
    st->follow_client = 0;

    if (st->logging) {
        tsg_log(schid, LogLevel_INFO, "Server-ban by %s (%u), duration=%llu sec: %s",
               kickerName ? kickerName : "unknown", (unsigned int)kickerID,
               (unsigned long long)banTime,
               (kickMessage && *kickMessage) ? kickMessage : "(no reason)");
    }

    if (st->anti_temp_ban) {
        if (banTime > 0) {
            schedule_reconnect(schid, st, TSG_RECONNECT_TEMP_BAN, banTime + 5ULL, oldChannelID, NULL);
        } else {
            tsg_log(schid, LogLevel_INFO, "Permanent/indefinite ban detected; no reconnect scheduled.");
        }
    }
}

TSG_EXPORT int ts3plugin_onTextMessageEvent(uint64 schid, anyID targetMode, anyID toID, anyID fromID,
                                           const char* fromName, const char* fromUniqueIdentifier,
                                           const char* message, int ffIgnored)
{
    TSGServerState* st = state_for(schid);
    anyID me;
    uint64_t h;
    (void)toID;
    (void)fromName;
    (void)fromUniqueIdentifier;

    if (!st || !st->echo_back || ffIgnored || targetMode != TextMessageTarget_CLIENT ||
        !message || !get_self_id(schid, &me) || fromID == me || !ts3Functions.requestSendPrivateTextMsg) {
        return 0;
    }

    h = hash_text(message);
    if (should_suppress_echo(st, fromID, h, 0)) {
        return 0;
    }

    if (ts3Functions.requestSendPrivateTextMsg(schid, message, fromID, NULL) == 0) {
        remember_echo(st, fromID, h, 0);
    }
    return 0;
}

TSG_EXPORT int ts3plugin_onClientPokeEvent(uint64 schid, anyID fromClientID, const char* pokerName,
                                          const char* pokerUniqueIdentity, const char* message, int ffIgnored)
{
    TSGServerState* st = state_for(schid);
    anyID me;
    uint64_t h;
    (void)pokerName;
    (void)pokerUniqueIdentity;

    if (!st || !st->echo_back || ffIgnored || !message || !get_self_id(schid, &me) ||
        fromClientID == me || !ts3Functions.requestClientPoke) {
        return 0;
    }

    h = hash_text(message);
    if (should_suppress_echo(st, fromClientID, h, 1)) {
        return 0;
    }

    if (ts3Functions.requestClientPoke(schid, fromClientID, message, NULL) == 0) {
        remember_echo(st, fromClientID, h, 1);
    }
    return 0;
}

TSG_EXPORT void ts3plugin_onServerGroupClientDeletedEvent(uint64 schid, anyID clientID, const char* clientName,
                                                          const char* clientUniqueIdentity, uint64 serverGroupID,
                                                          anyID invokerClientID, const char* invokerName,
                                                          const char* invokerUniqueIdentity)
{
    TSGServerState* st = state_for(schid);
    anyID me;
    uint64 dbid;
    unsigned int err;
    (void)clientName;
    (void)clientUniqueIdentity;
    (void)invokerUniqueIdentity;

    if (!st || !st->anti_group_removal || !get_self_id(schid, &me) || clientID != me || invokerClientID == me) {
        return;
    }
    if (!group_guard_allow(st)) {
        tsg_print(schid, "Group restore stopped: safety limiter hit.");
        return;
    }

    dbid = get_self_dbid(schid);
    if (!dbid || !ts3Functions.requestServerGroupAddClient) {
        return;
    }

    err = ts3Functions.requestServerGroupAddClient(schid, serverGroupID, dbid, NULL);
    if (err == 0) {
        tsg_print(schid, "Server group %llu removed by %s; restore requested.",
                 (unsigned long long)serverGroupID, invokerName ? invokerName : "unknown");
    } else {
        tsg_print(schid, "Server group restore failed immediately (error %u).", err);
    }
}

TSG_EXPORT void ts3plugin_onClientChannelGroupChangedEvent(uint64 schid, uint64 channelGroupID, uint64 channelID,
                                                           anyID clientID, anyID invokerClientID, const char* invokerName,
                                                           const char* invokerUniqueIdentity)
{
    TSGServerState* st = state_for(schid);
    anyID me;
    uint64 previous;
    uint64 dbid;
    uint64 group_ids[1];
    uint64 channel_ids[1];
    uint64 dbids[1];
    unsigned int err;
    (void)invokerUniqueIdentity;

    if (!st || !get_self_id(schid, &me) || clientID != me) {
        return;
    }

    if (invokerClientID == me || !st->anti_group_removal) {
        st->tracked_channel_group = channelGroupID;
        st->tracked_channel_for_group = channelID;
        return;
    }

    previous = (st->tracked_channel_for_group == channelID) ? st->tracked_channel_group : 0;
    if (!st->default_channel_group) {
        capture_group_state(schid, st);
    }

    if (!previous || previous == channelGroupID ||
        (channelGroupID != 0 && channelGroupID != st->default_channel_group)) {
        st->tracked_channel_group = channelGroupID;
        st->tracked_channel_for_group = channelID;
        return;
    }

    if (!group_guard_allow(st)) {
        tsg_print(schid, "Channel-group restore stopped: safety limiter hit.");
        return;
    }

    dbid = get_self_dbid(schid);
    if (!dbid || !ts3Functions.requestSetClientChannelGroup) {
        return;
    }

    group_ids[0] = previous;
    channel_ids[0] = channelID;
    dbids[0] = dbid;
    err = ts3Functions.requestSetClientChannelGroup(schid, group_ids, channel_ids, dbids, 1, NULL);
    if (err == 0) {
        tsg_print(schid, "Channel group %llu removed by %s; restore requested.",
                 (unsigned long long)previous, invokerName ? invokerName : "unknown");
    } else {
        tsg_print(schid, "Channel-group restore failed immediately (error %u).", err);
        st->tracked_channel_group = channelGroupID;
        st->tracked_channel_for_group = channelID;
    }
}
