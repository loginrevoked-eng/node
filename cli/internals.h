#ifndef INTERNALS_H
#define INTERNALS_H

#include "cli.h"

struct cli_opt_t
{
    cli_opt_kind_t kind;
    uint32_t flags;
    char short_flag;
    const char *long_flag;
    const char *desc;
    ValueType type;
    Value default_val;
    cli_opt_cb_t cb;

    bool is_set;
    Value value;
    Value *items;
    size_t item_count;
    size_t item_capacity;
};

struct cli_mutex_t
{
    uint32_t flags;
    cli_opt_list_t opts;
};

void cli_panic(cli_parser_t *parser, const char *msg);
void cli_free_opt_list(cli_opt_list_t *list);
bool cli_opt_list_append(cli_opt_list_t *list, cli_opt_kind_t kind, uint32_t flags, char short_flag, const char *long_flag, const char *desc, ValueType type, Value default_val, cli_opt_cb_t cb);
bool cli_append_ptr(void ***list_ptr, void *elem);

void cli_free_mutexes(cli_mutex_t **mutexes);
void cli_free_subcmd_tree(cli_subcmd_t **list);

bool cli_str_eq(const char *a, const char *b, bool case_insensitive);
bool cli_str_eq_n(const char *a, const char *b, size_t n, bool case_insensitive);
void cli_format_opt_label(const cli_opt_t *opt, char *buf, size_t buf_size);
void cli_format_opt_name(const cli_opt_t *opt, char *buf, size_t buf_size);

#endif
