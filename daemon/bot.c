#include "bot.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <process.h>
#include <windows.h>
#include <cjson/cJSON.h>
#include "../common/log.h"

#define stat _stat
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif

typedef struct
{
    char *data;
    size_t size;
} memory_buffer_t;

static char g_node_id[128] = {0};

static void init_node_id(void)
{
    if (g_node_id[0] != '\0')
    {
        return;
    }

    char host[64] = "node";
    DWORD size = sizeof(host);
    GetComputerNameA(host, &size);
    snprintf(g_node_id, sizeof(g_node_id), "%s_%d", host, _getpid());
}

const char *tg_bot_node_id(void)
{
    init_node_id();
    return g_node_id;
}

static size_t write_callback(void *contents, size_t size, size_t nmemb, void *userp)
{
    size_t total = size * nmemb;
    memory_buffer_t *mem = (memory_buffer_t *)userp;

    char *ptr = realloc(mem->data, mem->size + total + 1);
    if (!ptr)
    {
        return 0;
    }

    mem->data = ptr;
    memcpy(&(mem->data[mem->size]), contents, total);
    mem->size += total;
    mem->data[mem->size] = '\0';
    return total;
}

static struct curl_slist *build_node_headers(void)
{
    init_node_id();
    char header_buf[192];
    snprintf(header_buf, sizeof(header_buf), "X-Node-ID: %s", g_node_id);
    return curl_slist_append(NULL, header_buf);
}

static char *api_request(tg_bot_t *bot, const char *endpoint, const char *query, const char *post_fields, long timeout)
{
    LOG_TRACE("Sending a request to the configured service.");
    char url[1024];
    if (query && query[0] != '\0')
    {
        snprintf(url, sizeof(url), "%s/bot%s/%s?%s", bot->base_url, bot->token, endpoint, query);
    }
    else
    {
        snprintf(url, sizeof(url), "%s/bot%s/%s", bot->base_url, bot->token, endpoint);
    }

    memory_buffer_t chunk = { .data = malloc(1), .size = 0 };
    if (!chunk.data)
    {
        return NULL;
    }
    chunk.data[0] = '\0';

    struct curl_slist *headers = build_node_headers();
    if (!headers)
    {
        free(chunk.data);
        LOG_ERROR("The service request headers could not be prepared.");
        return NULL;
    }

    curl_easy_reset(bot->curl);
    curl_easy_setopt(bot->curl, CURLOPT_URL, url);
    curl_easy_setopt(bot->curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(bot->curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(bot->curl, CURLOPT_WRITEDATA, (void *)&chunk);
    curl_easy_setopt(bot->curl, CURLOPT_TIMEOUT, timeout);

    if (post_fields != NULL)
    {
        curl_easy_setopt(bot->curl, CURLOPT_POSTFIELDS, post_fields);
    }

    CURLcode res = curl_easy_perform(bot->curl);
    curl_slist_free_all(headers);

    if (res != CURLE_OK)
    {
        LOG_DEBUG("The service request failed: %s.", curl_easy_strerror(res));
        fprintf(stderr, "API request failed (%s): %s\n", endpoint, curl_easy_strerror(res));
        free(chunk.data);
        return NULL;
    }

    LOG_TRACE("The service returned a response.");
    return chunk.data;
}

static bool tg_bot_is_stop_signaled(tg_bot_t *bot, DWORD wait_ms)
{
    if (bot->stop_signal != NULL)
    {
        return WaitForSingleObject(bot->stop_signal, wait_ms) == WAIT_OBJECT_0;
    }
    if (wait_ms > 0)
    {
        Sleep(wait_ms);
    }
    return false;
}

static const char *path_base_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *last = slash > bslash ? slash : bslash;
    return last ? last + 1 : path;
}

static bool create_zip_from_folder(const char *folder_path, char *out_zip, size_t out_size)
{
    char clean_path[512];
    snprintf(clean_path, sizeof(clean_path), "%s", folder_path);
    size_t len = strlen(clean_path);
    while (len > 1 && (clean_path[len - 1] == '/' || clean_path[len - 1] == '\\'))
    {
        clean_path[--len] = '\0';
    }

    const char *base = path_base_name(clean_path);
    if (!base || base[0] == '\0')
    {
        base = "archive";
    }

    const char *tmp = getenv("TEMP");
    if (!tmp)
    {
        tmp = ".";
    }
    snprintf(out_zip, out_size, "%s\\%s_%d.zip", tmp, base, _getpid());
    remove(out_zip);

    char cmd[1536];
    snprintf(cmd, sizeof(cmd), "tar -a -c -f \"%s\" -C \"%s\" .", out_zip, clean_path);

    if (system(cmd) != 0)
    {
        remove(out_zip);
        return false;
    }

    struct stat st;
    return (stat(out_zip, &st) == 0 && st.st_size > 0);
}

bool tg_bot_test_connection(tg_bot_t *bot)
{
    LOG_TRACE("Checking the connection to the configured service.");
    if (!bot || !bot->curl)
    {
        return false;
    }

    char *resp = api_request(bot, "getMe", NULL, NULL, 10L);
    if (!resp)
    {
        return false;
    }

    cJSON *root = cJSON_Parse(resp);
    free(resp);
    if (!root)
    {
        return false;
    }

    cJSON *ok = cJSON_GetObjectItemCaseSensitive(root, "ok");
    bool connected = cJSON_IsTrue(ok);
    cJSON_Delete(root);

    LOG_DEBUG(connected ? "The service connection check succeeded." : "The service connection check failed.");
    return connected;
}

bool tg_bot_init(tg_bot_t *bot, const char *token, const char *base_url, HANDLE stop_signal)
{
    LOG_INFO("Initializing the service connection.");
    const char *effective_base_url = (base_url && base_url[0] != '\0')
        ? base_url
        : "https://api.telegram.org";
    if (!bot || !token || token[0] == '\0')
    {
        LOG_ERROR("A bot token is required before the connection can start.");
        return false;
    }

    memset(bot, 0, sizeof(tg_bot_t));
    if (strlen(token) >= sizeof(bot->token) || strlen(effective_base_url) >= sizeof(bot->base_url))
    {
        LOG_ERROR("The bot token or API base URL is too long.");
        return false;
    }
    snprintf(bot->token, sizeof(bot->token), "%s", token);
    snprintf(bot->base_url, sizeof(bot->base_url), "%s", effective_base_url);

    size_t len = strlen(bot->base_url);
    while (len > 0 && (bot->base_url[len - 1] == '/' || bot->base_url[len - 1] == '\\'))
    {
        bot->base_url[--len] = '\0';
    }

    bot->offset = 0;
    bot->poll_timeout = 30;
    bot->stop_signal = stop_signal;
    init_node_id();

    curl_global_init(CURL_GLOBAL_DEFAULT);
    bot->curl = curl_easy_init();
    if (!bot->curl)
    {
        LOG_ERROR("The HTTP client could not be initialized.");
        return false;
    }

    unsigned int attempts = 0;
    while (!tg_bot_test_connection(bot))
    {
        if (++attempts >= 5)
        {
            LOG_ERROR("The API server did not become available after five connection checks.");
            tg_bot_destroy(bot);
            return false;
        }
        if (tg_bot_is_stop_signaled(bot, 2000))
        {
            LOG_INFO("The connection check was canceled by a stop request.");
            tg_bot_destroy(bot);
            return false;
        }
        LOG_DEBUG("The service is not ready yet; another connection check will follow.");
    }

    LOG_INFO("The service connection is ready.");
    return true;
}

long long tg_bot_authenticate(tg_bot_t *bot, const char *code)
{
    LOG_INFO("Waiting for administrator authentication to complete.");
    if (!bot || !bot->curl || !code || code[0] == '\0')
    {
        return 0;
    }

    while (!tg_bot_is_stop_signaled(bot, 0))
    {
        char query[128];
        snprintf(query, sizeof(query), "offset=%lld&timeout=%d", bot->offset, bot->poll_timeout);
        char *json_str = api_request(bot, "getUpdates", query, NULL, (long)bot->poll_timeout + 10L);
        if (!json_str)
        {
            if (tg_bot_is_stop_signaled(bot, 1000))
            {
                break;
            }
            continue;
        }

        cJSON *root = cJSON_Parse(json_str);
        free(json_str);
        if (!root)
        {
            continue;
        }

        cJSON *ok = cJSON_GetObjectItemCaseSensitive(root, "ok");
        cJSON *results = cJSON_GetObjectItemCaseSensitive(root, "result");
        long long chat_id = 0;
        if (cJSON_IsTrue(ok) && cJSON_IsArray(results))
        {
            cJSON *update = NULL;
            cJSON_ArrayForEach(update, results)
            {
                cJSON *update_id = cJSON_GetObjectItemCaseSensitive(update, "update_id");
                if (cJSON_IsNumber(update_id) && (long long)update_id->valuedouble >= bot->offset)
                {
                    bot->offset = (long long)update_id->valuedouble + 1;
                }
                cJSON *message = cJSON_GetObjectItemCaseSensitive(update, "message");
                cJSON *text = cJSON_GetObjectItemCaseSensitive(message, "text");
                cJSON *chat = cJSON_GetObjectItemCaseSensitive(message, "chat");
                cJSON *id = cJSON_GetObjectItemCaseSensitive(chat, "id");
                if (cJSON_IsString(text) && text->valuestring && strcmp(text->valuestring, code) == 0 && cJSON_IsNumber(id))
                {
                    chat_id = (long long)id->valuedouble;
                    break;
                }
            }
        }

        cJSON_Delete(root);
        if (chat_id != 0)
        {
            LOG_INFO("Administrator authentication completed.");
            return chat_id;
        }
    }

    return 0;
}

bool tg_bot_send_message(tg_bot_t *bot, long long chat_id, const char *text)
{
    LOG_DEBUG("Sending a message to chat %lld.", chat_id);
    if (!bot || !bot->curl || !text)
    {
        return false;
    }

    char *escaped_text = curl_easy_escape(bot->curl, text, 0);
    if (!escaped_text)
    {
        return false;
    }

    size_t post_len = strlen(escaped_text) + 64;
    char *post_fields = malloc(post_len);
    if (!post_fields)
    {
        curl_free(escaped_text);
        return false;
    }

    snprintf(post_fields, post_len, "chat_id=%lld&text=%s", chat_id, escaped_text);
    curl_free(escaped_text);

    char *resp = api_request(bot, "sendMessage", NULL, post_fields, 15L);
    free(post_fields);

    if (!resp)
    {
        return false;
    }

    cJSON *root = cJSON_Parse(resp);
    free(resp);
    if (!root)
    {
        return false;
    }

    cJSON *ok = cJSON_GetObjectItemCaseSensitive(root, "ok");
    bool success = cJSON_IsTrue(ok);
    cJSON_Delete(root);

    LOG_DEBUG(success ? "The service accepted the message." : "The service rejected the message.");
    return success;
}

bool tg_bot_upload_file(tg_bot_t *bot, long long chat_id, const char *path)
{
    LOG_INFO("Preparing a file upload for chat %lld.", chat_id);
    if (!bot || !bot->curl || !path)
    {
        return false;
    }

    struct stat st;
    if (stat(path, &st) != 0)
    {
        LOG_ERROR("The requested upload path could not be found.");
        fprintf(stderr, "Path not found: %s\n", path);
        return false;
    }

    char temp_zip[600];
    bool is_temp_zip = false;
    const char *upload_path = path;

    if (S_ISDIR(st.st_mode))
    {
        if (!create_zip_from_folder(path, temp_zip, sizeof(temp_zip)))
        {
            LOG_ERROR("The folder could not be prepared for upload.");
            fprintf(stderr, "Failed to zip folder: %s\n", path);
            return false;
        }
        upload_path = temp_zip;
        is_temp_zip = true;
    }

    char url[1024];
    snprintf(url, sizeof(url), "%s/bot%s/sendDocument", bot->base_url, bot->token);

    char chat_id_str[32];
    snprintf(chat_id_str, sizeof(chat_id_str), "%lld", chat_id);

    memory_buffer_t chunk = { .data = malloc(1), .size = 0 };
    if (!chunk.data)
    {
        if (is_temp_zip)
        {
            remove(temp_zip);
        }
        return false;
    }
    chunk.data[0] = '\0';

    struct curl_slist *headers = build_node_headers();
    if (!headers)
    {
        if (is_temp_zip)
        {
            remove(temp_zip);
        }
        free(chunk.data);
        LOG_ERROR("The upload request headers could not be prepared.");
        return false;
    }

    curl_easy_reset(bot->curl);

    curl_mime *mime = curl_mime_init(bot->curl);
    curl_mimepart *part = curl_mime_addpart(mime);
    curl_mime_name(part, "chat_id");
    curl_mime_data(part, chat_id_str, CURL_ZERO_TERMINATED);

    part = curl_mime_addpart(mime);
    curl_mime_name(part, "document");
    curl_mime_filedata(part, upload_path);

    curl_easy_setopt(bot->curl, CURLOPT_URL, url);
    curl_easy_setopt(bot->curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(bot->curl, CURLOPT_MIMEPOST, mime);
    curl_easy_setopt(bot->curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(bot->curl, CURLOPT_WRITEDATA, (void *)&chunk);
    curl_easy_setopt(bot->curl, CURLOPT_TIMEOUT, 120L);

    CURLcode res = curl_easy_perform(bot->curl);

    curl_slist_free_all(headers);
    curl_mime_free(mime);
    curl_easy_reset(bot->curl);

    if (is_temp_zip)
    {
        remove(temp_zip);
    }

    if (res != CURLE_OK)
    {
        LOG_ERROR("The file upload failed: %s.", curl_easy_strerror(res));
        fprintf(stderr, "File upload failed: %s\n", curl_easy_strerror(res));
        free(chunk.data);
        return false;
    }

    cJSON *root = cJSON_Parse(chunk.data);
    free(chunk.data);
    if (!root)
    {
        return false;
    }

    cJSON *ok = cJSON_GetObjectItemCaseSensitive(root, "ok");
    bool success = cJSON_IsTrue(ok);
    cJSON_Delete(root);

    LOG_INFO(success ? "The file upload completed." : "The service rejected the file upload.");
    return success;
}

bool tg_bot_wait_for_user(tg_bot_t *bot, long long target_user_id, tg_message_t *out_msg)
{
    LOG_TRACE("Waiting for the next message from the configured administrator.");
    if (!bot || !bot->curl || !out_msg)
    {
        return false;
    }

    memset(out_msg, 0, sizeof(tg_message_t));
    while (!tg_bot_is_stop_signaled(bot, 0))
    {
        char query[128];
        snprintf(query, sizeof(query), "offset=%lld&timeout=%d", bot->offset, bot->poll_timeout);
        char *json_str = api_request(bot, "getUpdates", query, NULL, (long)bot->poll_timeout + 10L);
        if (!json_str)
        {
            if (tg_bot_is_stop_signaled(bot, 1000))
            {
                break;
            }
            continue;
        }

        cJSON *root = cJSON_Parse(json_str);
        free(json_str);
        if (!root)
        {
            continue;
        }

        cJSON *ok = cJSON_GetObjectItemCaseSensitive(root, "ok");
        cJSON *results = cJSON_GetObjectItemCaseSensitive(root, "result");
        bool found = false;
        if (cJSON_IsTrue(ok) && cJSON_IsArray(results))
        {
            cJSON *update = NULL;
            cJSON_ArrayForEach(update, results)
            {
                cJSON *update_id = cJSON_GetObjectItemCaseSensitive(update, "update_id");
                if (cJSON_IsNumber(update_id) && (long long)update_id->valuedouble >= bot->offset)
                {
                    bot->offset = (long long)update_id->valuedouble + 1;
                }
                cJSON *message = cJSON_GetObjectItemCaseSensitive(update, "message");
                cJSON *from = cJSON_GetObjectItemCaseSensitive(message, "from");
                cJSON *chat = cJSON_GetObjectItemCaseSensitive(message, "chat");
                cJSON *user_id = cJSON_GetObjectItemCaseSensitive(from, "id");
                cJSON *chat_id = cJSON_GetObjectItemCaseSensitive(chat, "id");
                cJSON *text = cJSON_GetObjectItemCaseSensitive(message, "text");
                if (cJSON_IsNumber(user_id) && (long long)user_id->valuedouble == target_user_id &&
                    cJSON_IsNumber(chat_id) && cJSON_IsString(text) && text->valuestring && text->valuestring[0] != '\0')
                {
                    out_msg->user_id = (long long)user_id->valuedouble;
                    out_msg->chat_id = (long long)chat_id->valuedouble;
                    snprintf(out_msg->text, sizeof(out_msg->text), "%s", text->valuestring);
                    found = true;
                    break;
                }
            }
        }

        cJSON_Delete(root);
        if (found)
        {
            LOG_DEBUG("A message from the configured administrator was received.");
            return true;
        }
    }

    return false;
}

void tg_bot_destroy(tg_bot_t *bot)
{
    LOG_TRACE("Releasing the service connection.");
    if (!bot)
    {
        return;
    }

    if (bot->curl)
    {
        curl_easy_cleanup(bot->curl);
        bot->curl = NULL;
    }

    curl_global_cleanup();
    LOG_DEBUG("The service connection has been released.");
}
