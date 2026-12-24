#ifndef CLI_H
#define CLI_H

#include <stdbool.h>
#include <stddef.h>

#include "value.h"

typedef struct cli_opt_t cli_opt_t;

typedef struct
{
    int major;
    int minor;
    int patch;
}
cli_version_t;

typedef struct
{
    const char *prog;
    const char *desc;
    cli_version_t version;
    cli_opt_t *opts;
    size_t count;
    size_t capacity;
}
cli_parser_t;

bool cli_add(cli_parser_t *parser, char short_flag, const char *long_flag, const char *desc, ValueType type, Value default_val, Value *target);
bool cli_parse(cli_parser_t *parser, const char *prog, const char *desc, cli_version_t version, int argc, char **argv);

#endif
