#ifndef KVGIST_H
#define KVGIST_H

#include <stdbool.h>

typedef struct kv_map kv_map_t;

bool kv_parse_gist(kv_map_t **out_map, const char *github_token, const char *raw_url);
const char *kv_get(const kv_map_t *map, const char *key);
bool kv_set(kv_map_t *map, const char *key, const char *val);
void kv_clear(kv_map_t **map);

#endif /* KVGIST_H */
