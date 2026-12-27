#include "getters.h"

#include "internals.h"
#include "map.h"

const Value *cli_get(const cli_parser_t *parser, const char *key)
{
    if (!parser || !parser->values || !key)
    {
        return NULL;
    }

    const cli_map_entry_t *entry = cli_map_get(parser->values, key);
    if (!entry || entry->is_array)
    {
        return NULL;
    }

    return &entry->value;
}

const Value *cli_get_array(const cli_parser_t *parser, const char *key, size_t *out_count)
{
    if (out_count)
    {
        *out_count = 0;
    }

    if (!parser || !parser->values || !key)
    {
        return NULL;
    }

    const cli_map_entry_t *entry = cli_map_get(parser->values, key);
    if (!entry || !entry->is_array)
    {
        return NULL;
    }

    if (out_count)
    {
        *out_count = entry->item_count;
    }

    return entry->items;
}

bool cli_has(const cli_parser_t *parser, const char *key)
{
    if (!parser || !parser->values || !key)
    {
        return false;
    }

    return cli_map_get(parser->values, key) != NULL;
}

bool cli_get_ll(const cli_parser_t *parser, const char *key, long long *out)
{
    return Value_GetLL(cli_get(parser, key), out);
}

bool cli_get_ull(const cli_parser_t *parser, const char *key, unsigned long long *out)
{
    return Value_GetULL(cli_get(parser, key), out);
}

bool cli_get_str(const cli_parser_t *parser, const char *key, const char **out)
{
    return Value_GetStr(cli_get(parser, key), out);
}

bool cli_get_i(const cli_parser_t *parser, const char *key, int *out)
{
    return Value_GetI(cli_get(parser, key), out);
}

bool cli_get_u32(const cli_parser_t *parser, const char *key, uint32_t *out)
{
    return Value_GetU32(cli_get(parser, key), out);
}

long long cli_as_ll(const cli_parser_t *parser, const char *key, long long fallback)
{
    return Value_AsLL(cli_get(parser, key), fallback);
}

unsigned long long cli_as_ull(const cli_parser_t *parser, const char *key, unsigned long long fallback)
{
    return Value_AsULL(cli_get(parser, key), fallback);
}

const char *cli_as_str(const cli_parser_t *parser, const char *key, const char *fallback)
{
    return Value_AsStr(cli_get(parser, key), fallback);
}

int cli_as_i(const cli_parser_t *parser, const char *key, int fallback)
{
    return Value_AsI(cli_get(parser, key), fallback);
}

uint32_t cli_as_u32(const cli_parser_t *parser, const char *key, uint32_t fallback)
{
    return Value_AsU32(cli_get(parser, key), fallback);
}

const char *cli_opt_name(const cli_opt_t *opt)
{
    if (!opt)
    {
        return NULL;
    }
    return opt->long_flag;
}

const Value *cli_opt_value(const cli_opt_t *opt)
{
    if (!opt || (opt->flags & (CLI_OPT_FLAG_ARRAY | CLI_OPT_FLAG_VARIADIC)))
    {
        return NULL;
    }
    return &opt->value;
}

const Value *cli_opt_array(const cli_opt_t *opt, size_t *out_count)
{
    if (out_count)
    {
        *out_count = 0;
    }

    if (!opt || !(opt->flags & (CLI_OPT_FLAG_ARRAY | CLI_OPT_FLAG_VARIADIC)))
    {
        return NULL;
    }

    if (out_count)
    {
        *out_count = opt->item_count;
    }

    return opt->items;
}
