#ifndef BOT_H
#define BOT_H

#include <stdbool.h>
#include <windows.h>
#include <curl/curl.h>

typedef struct
{
    char token[128];
    char base_url[512];
    CURL *curl;
    long long offset;
    int poll_timeout;
    HANDLE stop_signal;
} tg_bot_t;

typedef struct
{
    long long user_id;
    long long chat_id;
    char text[1024];
} tg_message_t;

bool tg_bot_init(tg_bot_t *bot, const char *token, const char *base_url, HANDLE stop_signal);
const char *tg_bot_node_id(void);
bool tg_bot_test_connection(tg_bot_t *bot);
long long tg_bot_authenticate(tg_bot_t *bot, const char *code);
bool tg_bot_send_message(tg_bot_t *bot, long long chat_id, const char *text);
bool tg_bot_upload_file(tg_bot_t *bot, long long chat_id, const char *path);
bool tg_bot_wait_for_user(tg_bot_t *bot, long long target_user_id, tg_message_t *out_msg);
void tg_bot_destroy(tg_bot_t *bot);

#endif /* BOT_H */
