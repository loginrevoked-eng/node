#include "cli.h"

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../log/log.h"

struct cli_opt_t
{
    char short_flag;
    const char *long_flag;
    const char *desc;
    ValueType type;
    Value default_val;
    Value *target;
    bool is_set;
};

static void cli_clear(cli_parser_t *parser)
{
    if (!parser)
    {
        return;
    }
    free(parser->opts);
    parser->opts = NULL;
    parser->count = 0;
    parser->capacity = 0;
}

static cli_opt_t *cli_find_long(const cli_parser_t *parser, const char *name, size_t len)
{
    for (size_t i = 0; i < parser->count; i++)
    {
        if (parser->opts[i].long_flag &&
            strncmp(parser->opts[i].long_flag, name, len) == 0 &&
            parser->opts[i].long_flag[len] == '\0')
        {
            return &parser->opts[i];
        }
    }
    return NULL;
}

static cli_opt_t *cli_find_short(const cli_parser_t *parser, char c)
{
    for (size_t i = 0; i < parser->count; i++)
    {
        if (parser->opts[i].short_flag == c)
        {
            return &parser->opts[i];
        }
    }
    return NULL;
}

static void cli_print_usage(const cli_parser_t *parser, FILE *stream)
{
    const char *prog = (parser && parser->prog && parser->prog[0] != '\0') ? parser->prog : "program";
    bool has_short_h = parser && cli_find_short(parser, 'h') != NULL;
    bool has_short_v = parser && cli_find_short(parser, 'v') != NULL;

    fprintf(stream, "Usage: %s [OPTIONS]\n", prog);
    if (parser && parser->desc && parser->desc[0] != '\0')
    {
        fprintf(stream, "\n%s\n", parser->desc);
    }

    fprintf(stream, "\nOptions:\n");
    fprintf(stream, "  %-25s Show this help message and exit\n", has_short_h ? "    --help" : "-h, --help");
    fprintf(stream, "  %-25s Show version information and exit\n", has_short_v ? "    --version" : "-v, --version");

    if (!parser)
    {
        return;
    }

    for (size_t i = 0; i < parser->count; i++)
    {
        const cli_opt_t *opt = &parser->opts[i];
        char flag_buf[64] = {0};

        if (opt->short_flag && opt->long_flag)
        {
            snprintf(flag_buf, sizeof(flag_buf), "-%c, --%s", opt->short_flag, opt->long_flag);
        }
        else if (opt->short_flag)
        {
            snprintf(flag_buf, sizeof(flag_buf), "-%c", opt->short_flag);
        }
        else if (opt->long_flag)
        {
            snprintf(flag_buf, sizeof(flag_buf), "    --%s", opt->long_flag);
        }

        if (opt->type != VAL_NONE)
        {
            size_t len = strlen(flag_buf);
            snprintf(flag_buf + len, sizeof(flag_buf) - len, " <val>");
        }

        fprintf(stream, "  %-25s %s\n", flag_buf, opt->desc ? opt->desc : "");
    }
}

static void cli_print_version(const cli_parser_t *parser)
{
    const char *prog = (parser && parser->prog && parser->prog[0] != '\0') ? parser->prog : "program";
    cli_version_t v = parser ? parser->version : (cli_version_t){0, 0, 0};
    printf("%s %d.%d.%d\n", prog, v.major, v.minor, v.patch);
}

static void cli_panic(cli_parser_t *parser, bool show_usage, const char *fmt, ...)
{
    va_list args;

    if (parser && parser->prog && parser->prog[0] != '\0')
    {
        fprintf(stderr, "%s: error: ", parser->prog);
    }
    else
    {
        fprintf(stderr, "error: ");
    }

    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fprintf(stderr, "\n");

    if (show_usage && parser)
    {
        fprintf(stderr, "\n");
        cli_print_usage(parser, stderr);
    }

    cli_clear(parser);
    exit(1);
}

static void cli_apply_defaults(cli_parser_t *parser)
{
    for (size_t i = 0; i < parser->count; i++)
    {
        cli_opt_t *opt = &parser->opts[i];
        if (!opt->target)
        {
            continue;
        }

        if (opt->type == VAL_STR && opt->default_val.type == VAL_STR && opt->default_val.as.str)
        {
            *opt->target = Value_FromStr(opt->default_val.as.str);
        }
        else if (opt->type == VAL_NONE)
        {
            *opt->target = (Value){.type = VAL_NONE, .as.i = 0};
        }
        else
        {
            *opt->target = opt->default_val;
        }
    }
}

static void cli_parse_value(cli_parser_t *parser, cli_opt_t *opt, const char *raw)
{
    LOG_TRACE("Reading the value supplied for a command-line option.");
    char *endptr = NULL;
    errno = 0;

    Value_Clear(opt->target);

    switch (opt->type)
    {
        case VAL_LL:
        {
            long long v = strtoll(raw, &endptr, 10);
            if (errno != 0 || endptr == raw || *endptr != '\0')
            {
                cli_panic(parser, false, "invalid integer value '%s' for option '%s'", raw, opt->long_flag ? opt->long_flag : "");
            }
            *opt->target = Value_FromLL(v);
            break;
        }
        case VAL_ULL:
        {
            if (raw[0] == '-')
            {
                cli_panic(parser, false, "negative value '%s' not allowed for unsigned option '%s'", raw, opt->long_flag ? opt->long_flag : "");
            }
            unsigned long long v = strtoull(raw, &endptr, 10);
            if (errno != 0 || endptr == raw || *endptr != '\0')
            {
                cli_panic(parser, false, "invalid unsigned integer value '%s' for option '%s'", raw, opt->long_flag ? opt->long_flag : "");
            }
            *opt->target = Value_FromULL(v);
            break;
        }
        case VAL_I:
        {
            long long v = strtoll(raw, &endptr, 10);
            if (errno != 0 || endptr == raw || *endptr != '\0' || v < INT_MIN || v > INT_MAX)
            {
                cli_panic(parser, false, "invalid int value '%s' for option '%s'", raw, opt->long_flag ? opt->long_flag : "");
            }
            *opt->target = Value_FromI((int)v);
            break;
        }
        case VAL_U32:
        {
            if (raw[0] == '-')
            {
                cli_panic(parser, false, "negative value '%s' not allowed for uint32 option '%s'", raw, opt->long_flag ? opt->long_flag : "");
            }
            unsigned long long v = strtoull(raw, &endptr, 10);
            if (errno != 0 || endptr == raw || *endptr != '\0' || v > UINT32_MAX)
            {
                cli_panic(parser, false, "invalid uint32 value '%s' for option '%s'", raw, opt->long_flag ? opt->long_flag : "");
            }
            *opt->target = Value_FromU32((uint32_t)v);
            break;
        }
        case VAL_STR:
        {
            *opt->target = Value_FromStr(raw);
            break;
        }
        case VAL_NONE:
        {
            if (strcmp(raw, "true") == 0 || strcmp(raw, "1") == 0)
            {
                opt->target->type = VAL_NONE;
                opt->target->as.i = 1;
            }
            else if (strcmp(raw, "false") == 0 || strcmp(raw, "0") == 0)
            {
                opt->target->type = VAL_NONE;
                opt->target->as.i = 0;
            }
            else
            {
                cli_panic(parser, false, "invalid flag value '%s' for option '%s'", raw, opt->long_flag ? opt->long_flag : "");
            }
            break;
        }
        default:
            cli_panic(parser, false, "unsupported ValueType (%d)", (int)opt->type);
    }

    opt->is_set = true;
}

bool cli_add(cli_parser_t *parser, char short_flag, const char *long_flag, const char *desc, ValueType type, Value default_val, Value *target)
{
    if (!parser)
    {
        cli_panic(NULL, false, "cli_add: parser is NULL");
    }
    if (!target)
    {
        cli_panic(parser, false, "cli_add: target is NULL for option '%s'", long_flag ? long_flag : "");
    }
    if (!short_flag && (!long_flag || long_flag[0] == '\0'))
    {
        cli_panic(parser, false, "cli_add: option must define at least a short_flag or long_flag");
    }
    if (long_flag && (strcmp(long_flag, "help") == 0 || strcmp(long_flag, "version") == 0))
    {
        cli_panic(parser, false, "cli_add: '--%s' is reserved", long_flag);
    }

    if (parser->count >= parser->capacity)
    {
        size_t new_cap = parser->capacity == 0 ? 8 : parser->capacity * 2;
        cli_opt_t *new_opts = realloc(parser->opts, new_cap * sizeof(cli_opt_t));
        if (!new_opts)
        {
            cli_panic(parser, false, "cli_add: out of memory");
        }
        parser->opts = new_opts;
        parser->capacity = new_cap;
    }

    cli_opt_t *opt = &parser->opts[parser->count++];
    opt->short_flag = short_flag;
    opt->long_flag = long_flag;
    opt->desc = desc;
    opt->type = type;
    opt->default_val = default_val;
    opt->target = target;
    opt->is_set = false;

    LOG_DEBUG("Registered a command-line option.");
    return true;
}

bool cli_parse(cli_parser_t *parser, const char *prog, const char *desc, cli_version_t version, int argc, char **argv)
{
    if (!parser)
    {
        cli_panic(NULL, false, "cli_parse: parser is NULL");
    }

    parser->prog = (prog && prog[0] != '\0') ? prog : (argc > 0 && argv[0] ? argv[0] : "program");
    parser->desc = desc;
    parser->version = version;

    LOG_TRACE("Reading the command-line options.");
    cli_apply_defaults(parser);

    for (int i = 1; i < argc; i++)
    {
        const char *arg = argv[i];

        if (strcmp(arg, "--") == 0)
        {
            break;
        }

        if (strcmp(arg, "--help") == 0 || (strcmp(arg, "-h") == 0 && !cli_find_short(parser, 'h')))
        {
            cli_print_usage(parser, stdout);
            cli_clear(parser);
            exit(0);
        }

        if (strcmp(arg, "--version") == 0 || (strcmp(arg, "-v") == 0 && !cli_find_short(parser, 'v')))
        {
            cli_print_version(parser);
            cli_clear(parser);
            exit(0);
        }

        if (strncmp(arg, "--", 2) == 0)
        {
            const char *name = arg + 2;
            const char *eq = strchr(name, '=');
            size_t name_len = eq ? (size_t)(eq - name) : strlen(name);

            cli_opt_t *opt = cli_find_long(parser, name, name_len);
            if (!opt)
            {
                cli_panic(parser, true, "unknown option '--%.*s'", (int)name_len, name);
            }

            LOG_DEBUG("Processing a named command-line option.");

            if (opt->type == VAL_NONE && !eq)
            {
                opt->target->type = VAL_NONE;
                opt->target->as.i = 1;
                opt->is_set = true;
            }
            else
            {
                const char *val_str = eq ? (eq + 1) : ((i + 1 < argc) ? argv[++i] : NULL);
                if (!val_str)
                {
                    cli_panic(parser, true, "option '--%s' requires a value", opt->long_flag);
                }
                cli_parse_value(parser, opt, val_str);
            }
        }
        else if (arg[0] == '-' && arg[1] != '\0')
        {
            size_t len = strlen(arg);
            for (size_t j = 1; j < len; j++)
            {
                char flag = arg[j];
                cli_opt_t *opt = cli_find_short(parser, flag);
                if (!opt)
                {
                    if (flag == 'h')
                    {
                        cli_print_usage(parser, stdout);
                        cli_clear(parser);
                        exit(0);
                    }
                    if (flag == 'v')
                    {
                        cli_print_version(parser);
                        cli_clear(parser);
                        exit(0);
                    }
                    cli_panic(parser, true, "unknown option '-%c'", flag);
                }

                if (opt->type == VAL_NONE)
                {
                    LOG_DEBUG("A command-line switch was enabled.");
                    opt->target->type = VAL_NONE;
                    opt->target->as.i = 1;
                    opt->is_set = true;
                }
                else
                {
                    const char *val_str = NULL;
                    if (j + 1 < len)
                    {
                        val_str = &arg[j + 1];
                    }
                    else if (i + 1 < argc)
                    {
                        val_str = argv[++i];
                    }
                    else
                    {
                        cli_panic(parser, true, "option '-%c' requires a value", flag);
                    }
                    cli_parse_value(parser, opt, val_str);
                    break;
                }
            }
        }
        else
        {
            cli_panic(parser, true, "unexpected argument '%s'", arg);
        }
    }

    cli_clear(parser);
    LOG_TRACE("Command-line option processing completed.");
    return true;
}
