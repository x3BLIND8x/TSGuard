#include "../src/tsguard.c"
#include <assert.h>

static int status;
static int connects;
static int dialog_checks;
static int focus_guards;
static int moves;
static uint64 current_channel;

void tsg_ui_start(void (*tick)(void), void (*activity)(void), int (*auto_close_host_message)(void))
{
    (void)tick; (void)activity; (void)auto_close_host_message;
}
void tsg_ui_stop(void) {}
uint32_t tsg_ui_chat_color(void) { return 0xf2f2f2; }
void tsg_ui_hook_controls(uint64_t (*server)(void), void (*populate)(uint64_t, void*), void (*select)(uint64_t, int))
{
    (void)server; (void)populate; (void)select;
}
void tsg_ui_keep_reconnect_in_background(void) { ++focus_guards; }
void tsg_ui_close_host_messages(void) { ++dialog_checks; }
void tsg_ui_open_menu(uint64_t server, void (*populate)(uint64_t, void*), void (*select)(uint64_t, int))
{
    (void)server; (void)populate; (void)select;
}
void tsg_ui_add_action(void* menu, int id, const char* text, int enabled)
{
    (void)menu; (void)id; (void)text; (void)enabled;
}
void tsg_ui_add_separator(void* menu) { (void)menu; }

static void mock_print(uint64 schid, const char* message, enum PluginMessageTarget target)
{
    assert(schid == 1 && target == PLUGIN_MESSAGE_TARGET_SERVER);
    assert(!strcmp(message, "[color=#f2f2f2][b][TSGuard][/b] Hello[/color]"));
}

static void chat_output(void)
{
    ts3Functions.printMessage = mock_print;
    tsg_print(1, "%s", "Hello");
    ts3Functions.printMessage = NULL;
}

static unsigned int mock_id(uint64 schid, anyID* id)
{
    (void)schid;
    *id = 0; /* The client can lose its live ID during teardown. */
    return 0;
}
static unsigned int mock_status(uint64 schid, int* result)
{
    (void)schid;
    *result = status;
    return 0;
}
static unsigned int mock_channel(uint64 schid, anyID client, uint64* channel)
{
    (void)schid;
    assert(client == 42);
    *channel = current_channel;
    return 0;
}
static unsigned int mock_channel_info(uint64 schid, uint64 channel, char* path, char* password, size_t size)
{
    (void)schid;
    if (channel != 2) return 1; /* Only the kicked-from channel has a password. */
    snprintf(path, size, "Lobby/Private");
    snprintf(password, size, "channel-password");
    return 0;
}
static unsigned int mock_move(uint64 schid, anyID client, uint64 channel, const char* password, const char* code)
{
    (void)schid; (void)code;
    assert(status == STATUS_CONNECTION_ESTABLISHED && client == 42 && channel == 2);
    assert(!strcmp(password, "channel-password"));
    current_channel = channel;
    ++moves;
    return 0;
}
static unsigned int mock_connect(enum PluginConnectTab tab, const char* label,
    const char* address, const char* password, const char* nickname,
    const char* channel, const char* channel_password, const char* capture,
    const char* playback, const char* hotkey, const char* sound,
    const char* identity, const char* key, const char* phonetic, uint64* schid)
{
    assert(tab == PLUGIN_CONNECT_TAB_NEW_IF_CURRENT_CONNECTED);
    (void)label; (void)password; (void)nickname;
    (void)capture; (void)playback;
    (void)hotkey; (void)sound; (void)identity; (void)key; (void)phonetic;
    assert(status == STATUS_DISCONNECTED);
    assert(strcmp(address, "localhost:9987") == 0);
    assert(!strcmp(channel, "Lobby/Private"));
    assert(!strcmp(channel_password, "channel-password"));
    ++connects;
    *schid = 1;
    return 0;
}
static unsigned int mock_bookmark_connect(enum PluginConnectTab tab, const char* uuid,
                                          uint64* schid)
{
    assert(tab == PLUGIN_CONNECT_TAB_NEW_IF_CURRENT_CONNECTED);
    assert(status == STATUS_DISCONNECTED);
    assert(strcmp(uuid, "saved-bookmark-id") == 0);
    ++connects;
    *schid = 1;
    return 0;
}

static struct PluginBookmarkList* bookmark_list(const char* name, const char* uuid)
{
    struct PluginBookmarkList* list = calloc(1, sizeof(*list));
    assert(list);
    list->itemcount = 1;
    list->items[0].name = strdup(name);
    list->items[0].uuid = strdup(uuid);
    return list;
}

static unsigned int mock_bookmarks(struct PluginBookmarkList** out)
{
    *out = bookmark_list("LOCALHOST", "saved-bookmark-id");
    return 0;
}

static unsigned int mock_free(void* p)
{
    free(p);
    return 0;
}

static void bookmark_matching(void)
{
    char uuid[TSG_CONNECT_MAX] = {0};
    unsigned int matches = 0;
    struct PluginBookmarkList* list = calloc(1, sizeof(*list) + sizeof(list->items[0]));
    assert(list);
    list->itemcount = 2;
    list->items[0].isFolder = 1;
    list->items[0].name = strdup("Servers");
    list->items[0].folder = bookmark_list("C0S.Me", "nested-bookmark");
    list->items[1].name = strdup("c0s.me");
    list->items[1].uuid = strdup("duplicate-bookmark");
    find_and_free_bookmark(list, "c0s.me", uuid, sizeof(uuid), &matches);
    assert(matches == 2); /* Ambiguous names must not select an identity. */
    matches = 0;
    find_and_free_bookmark(bookmark_list("C0S.Me", "saved-bookmark-id"),
                           "c0s.me", uuid, sizeof(uuid), &matches);
    assert(matches == 1 && strcmp(uuid, "saved-bookmark-id") == 0);
    matches = 0;
    find_and_free_bookmark(bookmark_list("Other server", "other-id"),
                           "c0s.me", uuid, sizeof(uuid), &matches);
    assert(matches == 0);
}

static void scenario(int disconnect_first)
{
    TSGServerState* st;
    TSGReconnectTask task;
    memset(states, 0, sizeof(states));
    connects = 0;
    focus_guards = 0;
    st = state_for(1);
    st->anti_server_kick = 1;
    st->auto_close_host_message = 1;
    st->self_id = 42;
    strcpy(st->host, "localhost");
    st->port = 9987;
    capture_reconnect_bookmark(st);
    status = STATUS_CONNECTING;
    if (disconnect_first) ts3plugin_onConnectStatusChangeEvent(1, STATUS_DISCONNECTED, 0);
    ts3plugin_onClientKickFromServerEvent(1, 99, 2, 0, 0, 1, "admin", "", "kick");
    assert(!st->reconnect_pending); /* Someone else's kick. */
    ts3plugin_onClientKickFromServerEvent(1, 42, 2, 0, 0, 1, "admin", "", "kick");
    assert(st->reconnect_pending);
    assert(!pop_reconnect_task(st->reconnect_at_ms - 1).valid);
    if (!disconnect_first) ts3plugin_onConnectStatusChangeEvent(1, STATUS_DISCONNECTED, 0);
    assert(connects == 0 && st->reconnect_pending);
    task = pop_reconnect_task(st->reconnect_at_ms);
    assert(task.valid);
    run_reconnect_task(&task);
    assert(connects == 0 && st->reconnect_pending && focus_guards == 0); /* Teardown not ready. */
    status = STATUS_DISCONNECTED;
    st->reconnect_at_ms = now_ms();
    ui_tick();
    assert(connects == 1 && !st->reconnect_pending && focus_guards == 1);
    assert(!pop_reconnect_task(UINT64_MAX).valid);
    assert(st->restore_channel == 2);
    current_channel = ts3Functions.guiConnect ? 2 : 1;
    status = STATUS_CONNECTION_ESTABLISHED;
    ts3plugin_onConnectStatusChangeEvent(1, status, 0);
    assert(focus_guards == 2);
    moves = 0;
    dialog_checks = 0;
    assert(st->host_message_close_until_ms >= now_ms() + 4900);
    ui_tick();
    ui_tick();
    assert(moves == (ts3Functions.guiConnect ? 0 : 1));
    assert(dialog_checks == 2); /* A previous check must not end the join window. */
    st->host_message_close_until_ms = now_ms();
    ui_tick();
    ui_tick();
    assert(dialog_checks == 3); /* Final check at the deadline, then stop. */

    for (int kick = 0; kick < 4; ++kick) {
        ts3plugin_onClientKickFromServerEvent(1, 42, 2, 0, 0, 1, "admin", "", "kick");
        status = STATUS_DISCONNECTED;
        task = pop_reconnect_task(st->reconnect_at_ms);
        assert(task.valid && task.kind == TSG_RECONNECT_SERVER_KICK);
        run_reconnect_task(&task);
        status = STATUS_CONNECTION_ESTABLISHED;
        ts3plugin_onConnectStatusChangeEvent(1, status, 0);
    }
    assert(connects == 5);
    st->anti_temp_ban = 1;
    ts3plugin_onClientBanFromServerEvent(1, 42, 2, 0, 0, 1, "admin", "", 0, "ban");
    assert(!st->reconnect_pending);
    {
        uint64_t before = now_ms();
        ts3plugin_onClientBanFromServerEvent(1, 42, 2, 0, 0, 1, "admin", "", 60, "ban");
        assert(st->reconnect_pending);
        assert(st->reconnect_at_ms >= before + 65000ULL);
        assert(st->reconnect_at_ms <= now_ms() + 65000ULL);
    }
    ts3plugin_onConnectStatusChangeEvent(1, STATUS_DISCONNECTED, 0);
    assert(!pop_reconnect_task(st->reconnect_at_ms - 1).valid);
    task = pop_reconnect_task(st->reconnect_at_ms);
    assert(task.valid && task.kind == TSG_RECONNECT_TEMP_BAN);
    status = STATUS_DISCONNECTED;
    run_reconnect_task(&task);
    assert(connects == 6);
    schedule_reconnect(1, st, TSG_RECONNECT_TEMP_BAN, 65, 2, NULL);
    ts3plugin_onConnectStatusChangeEvent(1, STATUS_CONNECTION_ESTABLISHED, 0);
    assert(!st->reconnect_pending);
}

static int away_status;
static unsigned int mock_get_away(uint64 schid, size_t flag, int* away)
{
    (void)schid;
    assert(flag == CLIENT_AWAY);
    *away = away_status;
    return 0;
}
static unsigned int mock_set_away(uint64 schid, size_t flag, int away)
{
    (void)schid;
    assert(flag == CLIENT_AWAY);
    away_status = away;
    return 0;
}
static unsigned int mock_flush(uint64 schid, const char* code)
{
    (void)schid; (void)code;
    return 0;
}

static void auto_away(void)
{
    TSGServerState* st = state_for(1);
    ts3Functions.getClientSelfVariableAsInt = mock_get_away;
    ts3Functions.setClientSelfVariableAsInt = mock_set_away;
    ts3Functions.flushClientSelfUpdates = mock_flush;
    status = STATUS_CONNECTION_ESTABLISHED;
    st->auto_away = 1;
    last_activity_ms = now_ms() - 299000;
    ui_tick();
    assert(away_status == AWAY_NONE && !st->auto_away_owned);
    last_activity_ms = now_ms() - 300000;
    ui_tick();
    assert(away_status == AWAY_ZZZ && st->auto_away_owned);
    note_activity();
    ui_tick();
    assert(away_status == AWAY_NONE && !st->auto_away_owned);
    away_status = AWAY_ZZZ; /* A manually set Away stays set. */
    ui_tick();
    assert(away_status == AWAY_ZZZ && !st->auto_away_owned);
    away_status = AWAY_NONE;
    ts3plugin_onTalkStatusChangeEvent(1, STATUS_TALKING, 0, 42);
    last_activity_ms = now_ms() - 300000;
    ui_tick();
    assert(away_status == AWAY_NONE && !st->auto_away_owned);
}

static int kicks;
static unsigned int mock_server_uid(uint64 schid, size_t flag, char** uid)
{
    assert(flag == VIRTUALSERVER_UNIQUE_IDENTIFIER);
    *uid = strdup(schid == 1 ? "first-server" : "other-server");
    return 0;
}
static unsigned int mock_client_string(uint64 schid, anyID client, size_t flag, char** value)
{
    (void)schid;
    if (flag == CLIENT_UNIQUE_IDENTIFIER) *value = strdup(client == 5 ? "chosen-client" : "other-client");
    else if (flag == CLIENT_NICKNAME) *value = strdup("Display name");
    else return 1;
    return 0;
}
static unsigned int mock_kick(uint64 schid, anyID client, const char* reason, const char* code)
{
    (void)reason; (void)code;
    assert(schid == 1 && client == 5);
    ++kicks;
    return 0;
}

static void auto_kick(void)
{
    ts3Functions.getServerVariableAsString = mock_server_uid;
    ts3Functions.getClientVariableAsString = mock_client_string;
    ts3Functions.requestClientKickFromServer = mock_kick;
    state_for(2)->self_id = 42;
    ts3plugin_onMenuItemEvent(1, PLUGIN_MENU_TYPE_CLIENT, TSG_MENU_ADD_AUTO_KICK, 5);
    assert(kicks == 1);
    ts3plugin_onMenuItemEvent(1, PLUGIN_MENU_TYPE_CLIENT, TSG_MENU_ADD_AUTO_KICK, 5);
    assert(kicks == 1); /* Adding the same identity twice does not create a duplicate. */
    ts3plugin_onClientMoveEvent(1, 5, 0, 2, ENTER_VISIBILITY, "");
    assert(kicks == 2);
    ts3plugin_onClientMoveEvent(1, 6, 0, 2, ENTER_VISIBILITY, "");
    ts3plugin_onClientMoveEvent(2, 5, 0, 2, ENTER_VISIBILITY, "");
    assert(kicks == 2);
    select_control(1, TSG_MENU_REMOVE_AUTO_KICK);
    ts3plugin_onClientMoveEvent(1, 5, 0, 2, ENTER_VISIBILITY, "");
    assert(kicks == 2 && !auto_kick_list);
}

static unsigned int mock_lookup_client(uint64 schid, const char* uid, const char* code)
{
    (void)code;
    assert(schid == 1 && !strcmp(uid, "chosen-client"));
    ts3plugin_onClientIDsEvent(schid, "other-client", 6, "Other client");
    ts3plugin_onClientIDsEvent(schid, uid, 5, "Kicker");
    ts3plugin_onClientIDsEvent(schid, uid, 5, "Kicker");
    return 0;
}

static void kick_reactions(void)
{
    TSGServerState* st = state_for(1);
    ts3Functions.requestClientIDs = mock_lookup_client;
    kicks = 0;
    ts3plugin_processCommand(1, "kickguard on");
    ts3plugin_onClientKickFromServerEvent(1, 6, 2, 0, 0, 5, "Kicker", "chosen-client", "reason");
    assert(kicks == 1);
    ts3plugin_onClientKickFromServerEvent(1, 6, 2, 0, 0, 5, "Kicker", "chosen-client", TSG_KICK_REASON);
    ts3plugin_onClientKickFromServerEvent(1, 6, 2, 0, 0, 42, "Self", "my-client", "reason");
    assert(kicks == 1);

    ts3plugin_processCommand(1, "kickback on");
    ts3plugin_onClientKickFromServerEvent(1, 42, 2, 0, 0, 5, "Kicker", "chosen-client", "reason");
    assert(kicks == 1 && st->reconnect_pending);
    status = STATUS_DISCONNECTED;
    TSGReconnectTask task = pop_reconnect_task(st->reconnect_at_ms);
    assert(task.valid && !strcmp(task.kicker, "chosen-client"));
    run_reconnect_task(&task);
    status = STATUS_CONNECTION_ESTABLISHED;
    ts3plugin_onConnectStatusChangeEvent(1, status, 0);
    ui_tick();
    ui_tick();
    assert(kicks == 2 && !st->kick_back_until_ms);
}

static const char* channel_name = "Original name";
static int channel_updates;
static unsigned int mock_get_channel_name(uint64 schid, uint64 channel, size_t flag, char** value)
{
    (void)schid;
    assert(channel == 2 && flag == CHANNEL_NAME);
    *value = strdup(channel_name);
    return 0;
}
static unsigned int mock_set_channel_name(uint64 schid, uint64 channel, size_t flag, const char* name)
{
    assert(schid == 1 && channel == 2 && flag == CHANNEL_NAME && !strcmp(name, "Original name"));
    channel_name = "Original name";
    return 0;
}
static unsigned int mock_flush_channel(uint64 schid, uint64 channel, const char* code)
{
    (void)code;
    assert(schid == 1 && channel == 2);
    ++channel_updates;
    return 0;
}

static void channel_name_guard(void)
{
    ts3Functions.getChannelVariableAsString = mock_get_channel_name;
    ts3Functions.setChannelVariableAsString = mock_set_channel_name;
    ts3Functions.flushChannelUpdates = mock_flush_channel;
    ts3plugin_onMenuItemEvent(1, PLUGIN_MENU_TYPE_CHANNEL, TSG_MENU_GUARD_CHANNEL_NAME, 2);
    channel_name = "Changed name";
    ts3plugin_onUpdateChannelEditedEvent(2, 2, 5, "Editor", "client");
    assert(channel_updates == 0);
    ts3plugin_onUpdateChannelEditedEvent(1, 2, 5, "Editor", "client");
    assert(channel_updates == 1);
    ts3plugin_onUpdateChannelEditedEvent(1, 2, 42, "Self", "my-client");
    assert(channel_updates == 1); /* The restore event itself must not trigger another rename. */
    ts3plugin_onConnectStatusChangeEvent(1, STATUS_DISCONNECTED, 0);
    channel_name = "Renamed while disconnected";
    ts3plugin_onConnectStatusChangeEvent(2, STATUS_CONNECTION_ESTABLISHED, 0);
    assert(channel_updates == 1);
    ts3plugin_onConnectStatusChangeEvent(1, STATUS_CONNECTION_ESTABLISHED, 0);
    assert(channel_updates == 2 && !strcmp(channel_name, "Original name"));
    ts3plugin_onConnectStatusChangeEvent(1, STATUS_CONNECTION_ESTABLISHED, 0);
    assert(channel_updates == 2); /* Already restored. */
    ts3plugin_onMenuItemEvent(1, PLUGIN_MENU_TYPE_CHANNEL, TSG_MENU_GUARD_CHANNEL_NAME, 2);
    assert(!guarded_channel_names);
    channel_name = "Changed name";
    ts3plugin_onUpdateChannelEditedEvent(1, 2, 5, "Editor", "client");
    assert(channel_updates == 2);
}

int main(void)
{
    chat_output();
    ts3Functions.getClientID = mock_id;
    ts3Functions.getConnectionStatus = mock_status;
    ts3Functions.getChannelOfClient = mock_channel;
    ts3Functions.getChannelConnectInfo = mock_channel_info;
    ts3Functions.requestClientMove = mock_move;
    ts3Functions.guiConnect = mock_connect;
    scenario(0);
    scenario(1);
    ts3Functions.freeMemory = mock_free;
    bookmark_matching();
    ts3Functions.getBookmarkList = mock_bookmarks;
    ts3Functions.guiConnectBookmark = mock_bookmark_connect;
    ts3Functions.guiConnect = NULL; /* Bookmark reconnect cannot use generic connect. */
    scenario(0);
    scenario(1);
    {
        TSGServerState* oldst = state_for(1);
        TSGServerState* newst;
        oldst->anti_temp_ban = 1;
        inherit_state(1, 2);
        newst = state_for(2);
        assert(newst->anti_server_kick == oldst->anti_server_kick);
        assert(newst->anti_temp_ban == oldst->anti_temp_ban);
        assert(newst->channel_id == oldst->channel_id);
        assert(strcmp(newst->host, oldst->host) == 0);
    }
    auto_away();
    auto_kick();
    kick_reactions();
    channel_name_guard();
    puts("TSGuard regression checks passed");
    return 0;
}
