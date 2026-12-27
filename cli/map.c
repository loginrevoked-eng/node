#include "map.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct cli_map_node_t
{
    char *key;
    cli_map_entry_t entry;
    struct cli_map_node_t *next;
}
cli_map_node_t;

struct cli_map_t
{
    cli_map_node_t **buckets;
    size_t bucket_count;
    size_t size;
};

static uint64_t fnv1a_64(const char *s)
{
    uint64_t h = 14695981039346656037ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
    {
        h ^= (uint64_t)(*p);
        h *= 1099511628211ULL;
    }
    return h;
}

static char *dup_cstr(const char *s)
{
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (copy)
    {
        memcpy(copy, s, len + 1);
    }
    return copy;
}

static Value clone_value(Value v)
{
    if (v.type == VAL_STR)
    {
        return Value_FromStr(v.as.str ? v.as.str : "");
    }
    return v;
}

static void clear_entry(cli_map_entry_t *entry)
{
    if (!entry)
    {
        return;
    }

    Value_Clear(&entry->value);

    if (entry->items)
    {
        for (size_t i = 0; i < entry->item_count; i++)
        {
            Value_Clear(&entry->items[i]);
        }
        free(entry->items);
        entry->items = NULL;
    }

    entry->item_count = 0;
    entry->is_array = false;
}

cli_map_t *cli_map_new(size_t initial_cap)
{
    size_t cap = initial_cap < 16 ? 16 : initial_cap;
    cli_map_t *map = (cli_map_t *)calloc(1, sizeof(cli_map_t));
    if (!map)
    {
        return NULL;
    }

    map->buckets = (cli_map_node_t **)calloc(cap, sizeof(cli_map_node_t *));
    if (!map->buckets)
    {
        free(map);
        return NULL;
    }

    map->bucket_count = cap;
    return map;
}

void cli_map_free(cli_map_t *map)
{
    if (!map)
    {
        return;
    }

    for (size_t i = 0; i < map->bucket_count; i++)
    {
        cli_map_node_t *cur = map->buckets[i];
        while (cur)
        {
            cli_map_node_t *next = cur->next;
            free(cur->key);
            clear_entry(&cur->entry);
            free(cur);
            cur = next;
        }
    }

    free(map->buckets);
    free(map);
}

static cli_map_node_t *find_or_create_node(cli_map_t *map, const char *key)
{
    if (!map || !key)
    {
        return NULL;
    }

    size_t idx = (size_t)(fnv1a_64(key) % map->bucket_count);
    cli_map_node_t *cur = map->buckets[idx];
    while (cur)
    {
        if (strcmp(cur->key, key) == 0)
        {
            return cur;
        }
        cur = cur->next;
    }

    cli_map_node_t *node = (cli_map_node_t *)calloc(1, sizeof(cli_map_node_t));
    if (!node)
    {
        return NULL;
    }

    node->key = dup_cstr(key);
    if (!node->key)
    {
        free(node);
        return NULL;
    }

    node->next = map->buckets[idx];
    map->buckets[idx] = node;
    map->size++;
    return node;
}

bool cli_map_set_single(cli_map_t *map, const char *key, Value val)
{
    cli_map_node_t *node = find_or_create_node(map, key);
    if (!node)
    {
        return false;
    }

    clear_entry(&node->entry);
    node->entry.value = clone_value(val);
    node->entry.is_array = false;
    return true;
}

bool cli_map_set_array(cli_map_t *map, const char *key, const Value *items, size_t count)
{
    cli_map_node_t *node = find_or_create_node(map, key);
    if (!node)
    {
        return false;
    }

    clear_entry(&node->entry);
    node->entry.is_array = true;
    node->entry.item_count = count;

    if (count > 0 && items)
    {
        node->entry.items = (Value *)calloc(count, sizeof(Value));
        if (!node->entry.items)
        {
            node->entry.item_count = 0;
            return false;
        }
        for (size_t i = 0; i < count; i++)
        {
            node->entry.items[i] = clone_value(items[i]);
        }
    }

    return true;
}

const cli_map_entry_t *cli_map_get(const cli_map_t *map, const char *key)
{
    if (!map || !key || map->bucket_count == 0)
    {
        return NULL;
    }

    size_t idx = (size_t)(fnv1a_64(key) % map->bucket_count);
    cli_map_node_t *cur = map->buckets[idx];
    while (cur)
    {
        if (strcmp(cur->key, key) == 0)
        {
            return &cur->entry;
        }
        cur = cur->next;
    }

    return NULL;
}
