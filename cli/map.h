#ifndef CLI_MAP_H
#define CLI_MAP_H

#include <stdbool.h>
#include <stddef.h>

#include "value.h"

typedef struct cli_map_t cli_map_t;

typedef struct
{
    Value value;
    Value *items;
    size_t item_count;
    bool is_array;
}
cli_map_entry_t;

cli_map_t *cli_map_new(size_t initial_cap);
void cli_map_free(cli_map_t *map);
bool cli_map_set_single(cli_map_t *map, const char *key, Value val);
bool cli_map_set_array(cli_map_t *map, const char *key, const Value *items, size_t count);
const cli_map_entry_t *cli_map_get(const cli_map_t *map, const char *key);

#endif
