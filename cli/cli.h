#ifndef CLI_H
#define CLI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "value.h"

typedef struct cli_opt_t cli_opt_t;
typedef struct cli_subcmd_t cli_subcmd_t;
typedef struct cli_mutex_t cli_mutex_t;
typedef struct cli_parser_t cli_parser_t;
typedef struct cli_map_t cli_map_t;

typedef bool (*cli_opt_cb_t)(cli_parser_t *parser, cli_subcmd_t *subcmd, cli_opt_t *opt);

typedef enum
{
    CLI_PARSER_FLAG_NONE             = 0,
    CLI_PARSER_FLAG_CASE_INSENSITIVE = 1 << 0
}
cli_parser_flag_t;

typedef enum
{
    CLI_OPT_FLAG_NONE       = 0,
    CLI_OPT_FLAG_REQUIRED   = 1 << 0,
    CLI_OPT_FLAG_ARRAY      = 1 << 1,
    CLI_OPT_FLAG_VARIADIC   = 1 << 2,
    CLI_OPT_FLAG_IDEMPOTENT = 1 << 3
}
cli_opt_flag_t;

typedef enum
{
    CLI_OPT_KIND_FLAG = 0,
    CLI_OPT_KIND_OPTION,
    CLI_OPT_KIND_POSITIONAL
}
cli_opt_kind_t;

typedef struct
{
    int major;
    int minor;
    int patch;
}
cli_version_t;

typedef struct
{
    cli_opt_t *opts;
    size_t count;
    size_t capacity;
}
cli_opt_list_t;

struct cli_parser_t
{
    const char *prog;
    const char *desc;
    cli_version_t version;
    uint32_t flags;
    cli_subcmd_t **subcmds;
    cli_map_t *values;
};

struct cli_subcmd_t
{
    const char *name;
    int id;
    const char *desc;

    cli_opt_list_t opts;
    cli_mutex_t **mutexes;
    cli_subcmd_t **children;
};

void cli_parser(cli_parser_t *parser, const char *prog, const char *desc, cli_version_t version, uint32_t flags);
cli_subcmd_t *cli_add_subcmd(cli_parser_t *parser, cli_subcmd_t *parent, const char *name, int id, const char *desc);
cli_mutex_t *cli_add_mutex(cli_subcmd_t *subcmd, uint32_t flags);
bool cli_add(cli_subcmd_t *subcmd, cli_mutex_t *mutex, cli_opt_kind_t kind, uint32_t flags, char short_flag, const char *long_flag, const char *desc, ValueType type, Value default_val, cli_opt_cb_t cb);
bool cli_parse(cli_parser_t *parser, int argc, char **argv, int *out_subcmd);
void cli_free(cli_parser_t *parser);

#endif
