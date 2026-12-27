#include "kvgist.h"

#include <ctype.h>
#include <curl/curl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INITIAL_BUCKETS 32

typedef struct kv_entry
{
    char *key;
    char *val;
    struct kv_entry *next;
} kv_entry_t;

struct kv_map
{
    kv_entry_t **buckets;
    size_t bucket_count;
    size_t size;
};

typedef struct
{
    char *data;
    size_t len;
    size_t cap;
} str_buf_t;

static unsigned long hash_key(const char *str)
{
    unsigned long hash = 5381;
    unsigned char c;
    while ((c = (unsigned char)*str++) != '\0')
    {
        hash = ((hash << 5) + hash) + (unsigned long)tolower(c);
    }
    return hash;
}

static kv_map_t *kv_create(size_t bucket_count)
{
    kv_map_t *map = calloc(1, sizeof(kv_map_t));
    if (!map)
    {
        return NULL;
    }
    map->buckets = calloc(bucket_count, sizeof(kv_entry_t *));
    if (!map->buckets)
    {
        free(map);
        return NULL;
    }
    map->bucket_count = bucket_count;
    return map;
}

bool kv_set(kv_map_t *map, const char *key, const char *val)
{
    if (!map || !key || !val)
    {
        return false;
    }

    size_t idx = hash_key(key) % map->bucket_count;
    for (kv_entry_t *e = map->buckets[idx]; e != NULL; e = e->next)
    {
        if (_stricmp(e->key, key) == 0)
        {
            char *dup_val = _strdup(val);
            if (!dup_val)
            {
                return false;
            }
            free(e->val);
            e->val = dup_val;
            return true;
        }
    }

    kv_entry_t *entry = malloc(sizeof(kv_entry_t));
    if (!entry)
    {
        return false;
    }

    entry->key = _strdup(key);
    entry->val = _strdup(val);
    if (!entry->key || !entry->val)
    {
        free(entry->key);
        free(entry->val);
        free(entry);
        return false;
    }

    entry->next = map->buckets[idx];
    map->buckets[idx] = entry;
    map->size++;
    return true;
}

const char *kv_get(const kv_map_t *map, const char *key)
{
    if (!map || !key)
    {
        return NULL;
    }
    size_t idx = hash_key(key) % map->bucket_count;
    for (const kv_entry_t *e = map->buckets[idx]; e != NULL; e = e->next)
    {
        if (_stricmp(e->key, key) == 0)
        {
            return e->val;
        }
    }
    return NULL;
}

void kv_clear(kv_map_t **map_ptr)
{
    if (!map_ptr || !*map_ptr)
    {
        return;
    }

    kv_map_t *map = *map_ptr;
    for (size_t i = 0; i < map->bucket_count; i++)
    {
        kv_entry_t *e = map->buckets[i];
        while (e)
        {
            kv_entry_t *next = e->next;
            free(e->key);
            free(e->val);
            free(e);
            e = next;
        }
    }
    free(map->buckets);
    free(map);
    *map_ptr = NULL;
}

static size_t curl_write_cb(void *contents, size_t size, size_t nmemb, void *userp)
{
    size_t total = size * nmemb;
    str_buf_t *b = (str_buf_t *)userp;

    if (b->len + total + 1 > b->cap)
    {
        size_t new_cap = (b->cap == 0) ? 1024 : b->cap * 2;
        while (new_cap < b->len + total + 1)
        {
            new_cap *= 2;
        }
        char *tmp = realloc(b->data, new_cap);
        if (!tmp)
        {
            return 0;
        }
        b->data = tmp;
        b->cap = new_cap;
    }

    memcpy(b->data + b->len, contents, total);
    b->len += total;
    b->data[b->len] = '\0';
    return total;
}

static char *trim_ws(char *s)
{
    while (*s && isspace((unsigned char)*s))
    {
        s++;
    }
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
    {
        *--end = '\0';
    }
    return s;
}

static void strip_quotes(char **val)
{
    char *s = *val;
    size_t len = strlen(s);
    if (len >= 2 && ((s[0] == '"' && s[len - 1] == '"') || (s[0] == '\'' && s[len - 1] == '\'')))
    {
        s[len - 1] = '\0';
        *val = s + 1;
    }
}

static char *fetch_gist_curl(const char *github_token, const char *raw_url)
{
    CURL *curl = curl_easy_init();
    if (!curl)
    {
        return NULL;
    }

    str_buf_t buf = {0};
    struct curl_slist *headers = NULL;

    headers = curl_slist_append(headers, "Accept: application/vnd.github.raw+json");
    if (github_token && github_token[0] != '\0')
    {
        char auth[512];
        snprintf(auth, sizeof(auth), "Authorization: Bearer %s", github_token);
        headers = curl_slist_append(headers, auth);
    }

    curl_easy_setopt(curl, CURLOPT_URL, raw_url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "NodeAgent/1.0");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buf);

    CURLcode res = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || status < 200 || status >= 300 || !buf.data)
    {
        free(buf.data);
        return NULL;
    }

    return buf.data;
}

bool kv_parse_gist(kv_map_t **out_map, const char *github_token, const char *raw_url)
{
    if (!out_map || !raw_url || raw_url[0] == '\0')
    {
        return false;
    }

    *out_map = NULL;

    char *raw = fetch_gist_curl(github_token, raw_url);
    if (!raw)
    {
        return false;
    }

    kv_map_t *map = kv_create(INITIAL_BUCKETS);
    if (!map)
    {
        free(raw);
        return false;
    }

    char *ctx = NULL;
    char *line = strtok_s(raw, "\r\n", &ctx);
    while (line)
    {
        char *trimmed = trim_ws(line);
        if (trimmed[0] != '\0' && trimmed[0] != '#' && trimmed[0] != ';')
        {
            char *eq = strchr(trimmed, '=');
            if (eq)
            {
                *eq = '\0';
                char *key = trim_ws(trimmed);
                char *val = trim_ws(eq + 1);
                strip_quotes(&val);

                if (key[0] != '\0' && !kv_set(map, key, val))
                {
                    kv_clear(&map);
                    free(raw);
                    return false;
                }
            }
        }
        line = strtok_s(NULL, "\r\n", &ctx);
    }

    free(raw);
    *out_map = map;
    return true;
}
