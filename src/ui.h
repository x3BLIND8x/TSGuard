#ifndef TSG_UI_H
#define TSG_UI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void tsg_ui_start(void (*tick)(void), void (*activity)(void), int (*auto_close_host_message)(void));
void tsg_ui_hook_controls(uint64_t (*current_server)(void), void (*populate)(uint64_t, void*),
                          void (*select)(uint64_t, int));
void tsg_ui_stop(void);
uint32_t tsg_ui_chat_color(void);
void tsg_ui_keep_reconnect_in_background(void);
void tsg_ui_close_host_messages(void);
void tsg_ui_open_menu(uint64_t server, void (*populate)(uint64_t, void*),
                      void (*select)(uint64_t, int));
/* Status is -1 for a plain action, 0 for off, and 1 for on. */
void tsg_ui_add_action(void* menu, int id, const char* text, int status);
void tsg_ui_add_separator(void* menu);

#ifdef __cplusplus
}
#endif

#endif
