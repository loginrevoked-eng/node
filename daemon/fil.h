#ifndef FIL_H
#define FIL_H

#include <stdbool.h>
#include <stddef.h>

typedef bool (*fil_fn)(const char **cmd, void *ctx);

bool fil_register(const char *prefix, fil_fn fn, void *ctx);
bool fil_apply(const char **cmd);
void fil_clear(void);

#endif /* FIL_H */
