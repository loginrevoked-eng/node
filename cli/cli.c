#include "internals.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "map.h"

void cli_parser(cli_parser_t *parser, const char *prog, const char *desc, cli_version_t version, uint32_t flags)
{
    if (!parser)
    {
        return;
    }

    memset(parser, 0, sizeof(*parser));
    parser->prog = prog;
    parser->desc = desc;
    parser->version = version;
    parser->flags = flags;
}

void cli_free(cli_parser_t *parser)
{
    if (!parser)
    {
        return;
    }

    cli_free_subcmd_tree(parser->subcmds);
    parser->subcmds = NULL;

    cli_map_free(parser->values);
    parser->values = NULL;
}

void cli_panic(cli_parser_t *parser, const char *msg)
{
    fprintf(stderr, "Error: %s\n", msg);
    cli_free(parser);
    exit(1);
}

bool cli_str_eq(const char *a, const char *b, bool case_insensitive)
{
    if (!a || !b)
    {
        return false;
    }

    if (!case_insensitive)
    {
        return strcmp(a, b) == 0;
    }

    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
        {
            return false;
        }
        a++;
        b++;
    }

    return *a == '\0' && *b == '\0';
}

bool cli_str_eq_n(const char *a, const char *b, size_t n, bool case_insensitive)
{
    if (!a || !b || strlen(a) != n)
    {
        return false;
    }

    if (!case_insensitive)
    {
        return strncmp(a, b, n) == 0;
    }

    for (size_t i = 0; i < n; i++)
    {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
        {
            return false;
        }
    }

    return true;
}

void cli_format_opt_label(const cli_opt_t *opt, char *buf, size_t buf_size)
{
    if (opt->kind == CLI_OPT_KIND_POSITIONAL)
    {
        snprintf(buf, buf_size, "<%s>", opt->long_flag ? opt->long_flag : "arg");
        return;
    }

    if (opt->short_flag && opt->long_flag)
    {
        snprintf(buf, buf_size, "-%c, --%s", opt->short_flag, opt->long_flag);
    }
    else if (opt->short_flag)
    {
        snprintf(buf, buf_size, "-%c", opt->short_flag);
    }
    else if (opt->long_flag)
    {
        snprintf(buf, buf_size, "    --%s", opt->long_flag);
    }
    else
    {
        buf[0] = '\0';
    }
}

void cli_format_opt_name(const cli_opt_t *opt, char *buf, size_t buf_size)
{
    if (opt->kind == CLI_OPT_KIND_POSITIONAL)
    {
        snprintf(buf, buf_size, "<%s>", opt->long_flag ? opt->long_flag : "arg");
    }
    else if (opt->long_flag && opt->long_flag[0] != '\0')
    {
        snprintf(buf, buf_size, "--%s", opt->long_flag);
    }
    else if (opt->short_flag)
    {
        snprintf(buf, buf_size, "-%c", opt->short_flag);
    }
    else
    {
        buf[0] = '\0';
    }
}

static const char *opt_map_key(const cli_opt_t *opt, char *tmp_buf, size_t tmp_size)
{
    if (opt->long_flag && opt->long_flag[0] != '\0')
    {
        return opt->long_flag;
    }
    tmp_buf[0] = opt->short_flag;
    tmp_buf[1] = '\0';
    (void)tmp_size;
    return tmp_buf;
}

static void clear_opt_runtime(cli_opt_t *opt)
{
    Value_Clear(&opt->value);
    if (opt->items)
    {
        for (size_t i = 0; i < opt->item_count; i++)
        {
            Value_Clear(&opt->items[i]);
        }
        free(opt->items);
        opt->items = NULL;
    }
    opt->item_count = 0;
    opt->item_capacity = 0;
    opt->is_set = false;
}

void cli_free_opt_list(cli_opt_list_t *list)
{
    if (!list)
    {
        return;
    }

    for (size_t i = 0; i < list->count; i++)
    {
        clear_opt_runtime(&list->opts[i]);
    }

    free(list->opts);
    list->opts = NULL;
    list->count = 0;
    list->capacity = 0;
}

bool cli_append_ptr(void ***list_ptr, void *elem)
{
    size_t len = 0;
    if (*list_ptr)
    {
        while ((*list_ptr)[len] != NULL)
        {
            len++;
        }
    }

    void **resized = (void **)realloc(*list_ptr, (len + 2) * sizeof(void *));
    if (!resized)
    {
        return false;
    }

    resized[len] = elem;
    resized[len + 1] = NULL;
    *list_ptr = resized;
    return true;
}

bool cli_opt_list_append(cli_opt_list_t *list, cli_opt_kind_t kind, uint32_t flags, char short_flag, const char *long_flag, const char *desc, ValueType type, Value default_val, cli_opt_cb_t cb)
{
    if (!list)
    {
        return false;
    }

    if (kind == CLI_OPT_KIND_POSITIONAL)
    {
        if (!long_flag || long_flag[0] == '\0')
        {
            return false;
        }
    }
    else if (!short_flag && (!long_flag || long_flag[0] == '\0'))
    {
        return false;
    }

    if (list->count == list->capacity)
    {
        size_t new_cap = list->capacity == 0 ? 8 : list->capacity * 2;
        cli_opt_t *new_opts = (cli_opt_t *)realloc(list->opts, new_cap * sizeof(cli_opt_t));
        if (!new_opts)
        {
            fprintf(stderr, "Error: Out of memory registering CLI option\n");
            exit(1);
        }
        list->opts = new_opts;
        list->capacity = new_cap;
    }

    cli_opt_t *opt = &list->opts[list->count++];
    memset(opt, 0, sizeof(*opt));
    opt->kind = kind;
    opt->flags = flags;
    opt->short_flag = short_flag;
    opt->long_flag = long_flag;
    opt->desc = desc;
    opt->type = type;
    opt->default_val = default_val;
    opt->cb = cb;

    return true;
}

bool cli_add(cli_subcmd_t *subcmd, cli_mutex_t *mutex, cli_opt_kind_t kind, uint32_t flags, char short_flag, const char *long_flag, const char *desc, ValueType type, Value default_val, cli_opt_cb_t cb)
{
    if (!subcmd)
    {
        return false;
    }

    cli_opt_list_t *target = mutex ? &mutex->opts : &subcmd->opts;
    return cli_opt_list_append(target, kind, flags, short_flag, long_flag, desc, type, default_val, cb);
}

static void cli_print_version(const cli_parser_t *root)
{
    const char *prog = root->prog ? root->prog : "app";
    printf("%s %d.%d.%d\n", prog, root->version.major, root->version.minor, root->version.patch);
}

static void cli_print_root_help(const cli_parser_t *root)
{
    const char *prog = root->prog ? root->prog : "app";
    printf("Usage: %s [command] [options]\n", prog);

    if (root->desc && root->desc[0] != '\0')
    {
        printf("\n%s\n", root->desc);
    }

    if (root->subcmds && root->subcmds[0] != NULL)
    {
        printf("\nCommands:\n");
        for (size_t i = 0; root->subcmds[i] != NULL; i++)
        {
            const cli_subcmd_t *sc = root->subcmds[i];
            if (i == 0)
            {
                printf("  %-18s %s (default)\n", sc->name, sc->desc ? sc->desc : "");
            }
            else
            {
                printf("  %-18s %s\n", sc->name, sc->desc ? sc->desc : "");
            }
        }
    }

    printf("\nOptions:\n");
    printf("  -h, --help         Show this help message and exit\n");
    printf("  -v, --version      Show version information and exit\n");
}

static void cli_print_subcmd_help(const cli_subcmd_t *sc, const char **path, size_t path_len)
{
    printf("Usage:");
    for (size_t i = 0; i < path_len; i++)
    {
        printf(" %s", path[i]);
    }
    if (sc->children && sc->children[0] != NULL)
    {
        printf(" [command]");
    }
    printf(" [options]");

    for (size_t i = 0; i < sc->opts.count; i++)
    {
        const cli_opt_t *opt = &sc->opts.opts[i];
        if (opt->kind == CLI_OPT_KIND_POSITIONAL)
        {
            const char *name = opt->long_flag ? opt->long_flag : "arg";
            bool req = (opt->flags & CLI_OPT_FLAG_REQUIRED) != 0;
            bool var = (opt->flags & (CLI_OPT_FLAG_ARRAY | CLI_OPT_FLAG_VARIADIC)) != 0;
            printf(req ? " <%s%s>" : " [%s%s]", name, var ? "..." : "");
        }
    }
    printf("\n");

    if (sc->desc && sc->desc[0] != '\0')
    {
        printf("\n%s\n", sc->desc);
    }

    if (sc->children && sc->children[0] != NULL)
    {
        printf("\nCommands:\n");
        for (size_t i = 0; sc->children[i] != NULL; i++)
        {
            const cli_subcmd_t *child = sc->children[i];
            printf("  %-18s %s\n", child->name, child->desc ? child->desc : "");
        }
    }

    printf("\nOptions:\n");
    printf("  -h, --help         Show this help message and exit\n");
    printf("  -v, --version      Show version information and exit\n");

    for (size_t i = 0; i < sc->opts.count; i++)
    {
        char left[64] = {0};
        cli_format_opt_label(&sc->opts.opts[i], left, sizeof(left));
        printf("  %-18s %s\n", left, sc->opts.opts[i].desc ? sc->opts.opts[i].desc : "");
    }

    if (sc->mutexes)
    {
        for (size_t g = 0; sc->mutexes[g] != NULL; g++)
        {
            const cli_mutex_t *m = sc->mutexes[g];
            bool req = (m->flags & CLI_OPT_FLAG_REQUIRED) != 0;
            printf("\nMutually exclusive (%s):\n", req ? "required, pick one" : "pick at most one");
            for (size_t i = 0; i < m->opts.count; i++)
            {
                char left[64] = {0};
                cli_format_opt_label(&m->opts.opts[i], left, sizeof(left));
                printf("  %-18s %s\n", left, m->opts.opts[i].desc ? m->opts.opts[i].desc : "");
            }
        }
    }
}

static bool parse_value_str(ValueType type, const char *raw, Value *out)
{
    if (!raw || !out)
    {
        return false;
    }

    char *end = NULL;
    errno = 0;

    switch (type)
    {
        case VAL_STR:
            *out = Value_FromStr(raw);
            return out->as.str != NULL;

        case VAL_I:
        {
            long v = strtol(raw, &end, 10);
            if (errno != 0 || end == raw || *end != '\0')
            {
                return false;
            }
            *out = Value_FromI((int)v);
            return true;
        }

        case VAL_U32:
        {
            if (raw[0] == '-')
            {
                return false;
            }
            unsigned long v = strtoul(raw, &end, 10);
            if (errno != 0 || end == raw || *end != '\0')
            {
                return false;
            }
            *out = Value_FromU32((uint32_t)v);
            return true;
        }

        case VAL_LL:
        {
            long long v = strtoll(raw, &end, 10);
            if (errno != 0 || end == raw || *end != '\0')
            {
                return false;
            }
            *out = Value_FromLL(v);
            return true;
        }

        case VAL_ULL:
        {
            if (raw[0] == '-')
            {
                return false;
            }
            unsigned long long v = strtoull(raw, &end, 10);
            if (errno != 0 || end == raw || *end != '\0')
            {
                return false;
            }
            *out = Value_FromULL(v);
            return true;
        }

        case VAL_NONE:
        default:
            return false;
    }
}

static Value clone_default_val(ValueType type, Value def)
{
    if (type == VAL_STR)
    {
        return Value_FromStr(def.as.str ? def.as.str : "");
    }
    if (type == VAL_NONE)
    {
        Value v = {0};
        v.type = VAL_NONE;
        v.as.i = def.as.i;
        return v;
    }
    return def;
}

static void opt_push_array_item(cli_parser_t *root, cli_opt_t *opt, Value val)
{
    if (opt->item_count == opt->item_capacity)
    {
        size_t new_cap = opt->item_capacity == 0 ? 4 : opt->item_capacity * 2;
        Value *resized = (Value *)realloc(opt->items, new_cap * sizeof(Value));
        if (!resized)
        {
            Value_Clear(&val);
            cli_panic(root, "Out of memory storing array option");
        }
        opt->items = resized;
        opt->item_capacity = new_cap;
    }

    opt->items[opt->item_count++] = val;
    opt->is_set = true;
}

static void record_opt_occurrence(cli_parser_t *root, cli_subcmd_t *sc, cli_opt_t *opt, Value val)
{
    bool is_multi = (opt->flags & (CLI_OPT_FLAG_ARRAY | CLI_OPT_FLAG_VARIADIC)) != 0;
    bool is_idemp = (opt->flags & CLI_OPT_FLAG_IDEMPOTENT) != 0;

    if (!is_multi && opt->is_set && !is_idemp)
    {
        char name[64] = {0};
        cli_format_opt_name(opt, name, sizeof(name));
        Value_Clear(&val);
        fprintf(stderr, "Error: option '%s' cannot be specified multiple times\n", name);
        cli_free(root);
        exit(1);
    }

    char key_buf[4] = {0};
    const char *key = opt_map_key(opt, key_buf, sizeof(key_buf));

    if (is_multi)
    {
        opt_push_array_item(root, opt, val);
        if (!cli_map_set_array(root->values, key, opt->items, opt->item_count))
        {
            cli_panic(root, "Out of memory updating CLI map");
        }
    }
    else
    {
        Value_Clear(&opt->value);
        opt->value = val;
        opt->is_set = true;
        if (!cli_map_set_single(root->values, key, opt->value))
        {
            cli_panic(root, "Out of memory updating CLI map");
        }
    }

    if (opt->cb && !opt->cb(root, sc, opt))
    {
        cli_free(root);
        exit(1);
    }
}

static void init_list_defaults(cli_parser_t *root, cli_opt_list_t *list)
{
    for (size_t i = 0; i < list->count; i++)
    {
        cli_opt_t *opt = &list->opts[i];
        clear_opt_runtime(opt);

        char key_buf[4] = {0};
        const char *key = opt_map_key(opt, key_buf, sizeof(key_buf));
        bool is_multi = (opt->flags & (CLI_OPT_FLAG_ARRAY | CLI_OPT_FLAG_VARIADIC)) != 0;

        if (is_multi)
        {
            if (!cli_map_set_array(root->values, key, NULL, 0))
            {
                cli_panic(root, "Out of memory initializing CLI defaults");
            }
        }
        else
        {
            opt->value = clone_default_val(opt->type, opt->default_val);
            if (!cli_map_set_single(root->values, key, opt->value))
            {
                cli_panic(root, "Out of memory initializing CLI defaults");
            }
        }
    }
}

static void init_subcmd_defaults(cli_parser_t *root, cli_subcmd_t *sc)
{
    init_list_defaults(root, &sc->opts);

    if (sc->mutexes)
    {
        for (size_t g = 0; sc->mutexes[g] != NULL; g++)
        {
            init_list_defaults(root, &sc->mutexes[g]->opts);
        }
    }
}

static cli_opt_t *find_long_in_list(const cli_opt_list_t *list, const char *name, size_t name_len, bool ci)
{
    for (size_t i = 0; i < list->count; i++)
    {
        const cli_opt_t *opt = &list->opts[i];
        if (opt->kind != CLI_OPT_KIND_POSITIONAL && opt->long_flag && cli_str_eq_n(opt->long_flag, name, name_len, ci))
        {
            return &list->opts[i];
        }
    }
    return NULL;
}

static cli_opt_t *find_short_in_list(const cli_opt_list_t *list, char flag, bool ci)
{
    for (size_t i = 0; i < list->count; i++)
    {
        const cli_opt_t *opt = &list->opts[i];
        if (opt->kind == CLI_OPT_KIND_POSITIONAL || !opt->short_flag)
        {
            continue;
        }
        if (ci)
        {
            if (tolower((unsigned char)opt->short_flag) == tolower((unsigned char)flag))
            {
                return &list->opts[i];
            }
        }
        else if (opt->short_flag == flag)
        {
            return &list->opts[i];
        }
    }
    return NULL;
}

static cli_opt_t *find_long_opt(const cli_subcmd_t *sc, const char *name, size_t name_len, bool ci, cli_mutex_t **out_mutex)
{
    if (out_mutex)
    {
        *out_mutex = NULL;
    }

    cli_opt_t *opt = find_long_in_list(&sc->opts, name, name_len, ci);
    if (opt)
    {
        return opt;
    }

    if (sc->mutexes)
    {
        for (size_t g = 0; sc->mutexes[g] != NULL; g++)
        {
            opt = find_long_in_list(&sc->mutexes[g]->opts, name, name_len, ci);
            if (opt)
            {
                if (out_mutex)
                {
                    *out_mutex = sc->mutexes[g];
                }
                return opt;
            }
        }
    }

    return NULL;
}

static cli_opt_t *find_short_opt(const cli_subcmd_t *sc, char flag, bool ci, cli_mutex_t **out_mutex)
{
    if (out_mutex)
    {
        *out_mutex = NULL;
    }

    cli_opt_t *opt = find_short_in_list(&sc->opts, flag, ci);
    if (opt)
    {
        return opt;
    }

    if (sc->mutexes)
    {
        for (size_t g = 0; sc->mutexes[g] != NULL; g++)
        {
            opt = find_short_in_list(&sc->mutexes[g]->opts, flag, ci);
            if (opt)
            {
                if (out_mutex)
                {
                    *out_mutex = sc->mutexes[g];
                }
                return opt;
            }
        }
    }

    return NULL;
}

static cli_opt_t *find_next_positional(const cli_subcmd_t *sc)
{
    for (size_t i = 0; i < sc->opts.count; i++)
    {
        cli_opt_t *opt = &sc->opts.opts[i];
        if (opt->kind != CLI_OPT_KIND_POSITIONAL)
        {
            continue;
        }
        bool is_multi = (opt->flags & (CLI_OPT_FLAG_ARRAY | CLI_OPT_FLAG_VARIADIC)) != 0;
        if (is_multi || !opt->is_set)
        {
            return opt;
        }
    }
    return NULL;
}

static void check_mutex_conflict(cli_parser_t *root, const cli_mutex_t *mutex, const cli_opt_t *chosen)
{
    if (!mutex)
    {
        return;
    }

    for (size_t i = 0; i < mutex->opts.count; i++)
    {
        const cli_opt_t *other = &mutex->opts.opts[i];
        if (other != chosen && other->is_set)
        {
            char chosen_name[64] = {0};
            char other_name[64] = {0};
            cli_format_opt_name(chosen, chosen_name, sizeof(chosen_name));
            cli_format_opt_name(other, other_name, sizeof(other_name));
            fprintf(stderr, "Error: option '%s' cannot be used together with '%s'\n", chosen_name, other_name);
            cli_free(root);
            exit(1);
        }
    }
}

static void validate_subcmd(cli_parser_t *root, const cli_subcmd_t *sc)
{
    for (size_t i = 0; i < sc->opts.count; i++)
    {
        const cli_opt_t *opt = &sc->opts.opts[i];
        if ((opt->flags & CLI_OPT_FLAG_REQUIRED) && !opt->is_set)
        {
            char name[64] = {0};
            cli_format_opt_name(opt, name, sizeof(name));
            fprintf(stderr, "Error: required option '%s' was not provided\n", name);
            cli_free(root);
            exit(1);
        }
    }

    if (sc->mutexes)
    {
        for (size_t g = 0; sc->mutexes[g] != NULL; g++)
        {
            const cli_mutex_t *m = sc->mutexes[g];
            if (!(m->flags & CLI_OPT_FLAG_REQUIRED))
            {
                continue;
            }

            bool any_set = false;
            for (size_t i = 0; i < m->opts.count; i++)
            {
                if (m->opts.opts[i].is_set)
                {
                    any_set = true;
                    break;
                }
            }

            if (!any_set)
            {
                fprintf(stderr, "Error: one of the following options is required:");
                for (size_t i = 0; i < m->opts.count; i++)
                {
                    char name[64] = {0};
                    cli_format_opt_name(&m->opts.opts[i], name, sizeof(name));
                    fprintf(stderr, " %s", name);
                }
                fprintf(stderr, "\n");
                cli_free(root);
                exit(1);
            }
        }
    }
}

static cli_subcmd_t *find_subcmd_in(cli_subcmd_t **list, const char *name, bool ci)
{
    if (!list)
    {
        return NULL;
    }

    for (size_t i = 0; list[i] != NULL; i++)
    {
        if (cli_str_eq(list[i]->name, name, ci))
        {
            return list[i];
        }
    }
    return NULL;
}

static void parse_subcmd_args(cli_parser_t *root, cli_subcmd_t *sc, int argc, char **argv, int idx, const char **path, size_t path_len)
{
    bool ci = (root->flags & CLI_PARSER_FLAG_CASE_INSENSITIVE) != 0;
    bool end_of_opts = false;

    for (int i = idx; i < argc; i++)
    {
        const char *arg = argv[i];

        if (!end_of_opts && strcmp(arg, "--") == 0)
        {
            end_of_opts = true;
            continue;
        }

        if (!end_of_opts && (cli_str_eq(arg, "-h", ci) || cli_str_eq(arg, "--help", ci)))
        {
            cli_print_subcmd_help(sc, path, path_len);
            cli_free(root);
            exit(0);
        }

        if (!end_of_opts && (cli_str_eq(arg, "-v", ci) || cli_str_eq(arg, "--version", ci)))
        {
            cli_print_version(root);
            cli_free(root);
            exit(0);
        }

        if (!end_of_opts && strncmp(arg, "--", 2) == 0 && arg[2] != '\0')
        {
            const char *name = arg + 2;
            const char *eq = strchr(name, '=');
            size_t name_len = eq ? (size_t)(eq - name) : strlen(name);

            cli_mutex_t *mutex = NULL;
            cli_opt_t *opt = find_long_opt(sc, name, name_len, ci, &mutex);
            if (!opt)
            {
                fprintf(stderr, "Error: unknown option '--%.*s'\n", (int)name_len, name);
                cli_free(root);
                exit(1);
            }

            check_mutex_conflict(root, mutex, opt);

            if (opt->kind == CLI_OPT_KIND_FLAG || opt->type == VAL_NONE)
            {
                if (eq)
                {
                    fprintf(stderr, "Error: flag '--%s' does not take a value\n", opt->long_flag);
                    cli_free(root);
                    exit(1);
                }
                Value v = {0};
                v.type = VAL_NONE;
                v.as.i = 1;
                record_opt_occurrence(root, sc, opt, v);
            }
            else if (opt->flags & CLI_OPT_FLAG_VARIADIC)
            {
                size_t consumed = 0;
                if (eq)
                {
                    Value parsed = {0};
                    if (!parse_value_str(opt->type, eq + 1, &parsed))
                    {
                        fprintf(stderr, "Error: invalid value '%s' for '--%s'\n", eq + 1, opt->long_flag);
                        cli_free(root);
                        exit(1);
                    }
                    record_opt_occurrence(root, sc, opt, parsed);
                    consumed++;
                }

                while (i + 1 < argc && argv[i + 1][0] != '-')
                {
                    const char *val_str = argv[++i];
                    Value parsed = {0};
                    if (!parse_value_str(opt->type, val_str, &parsed))
                    {
                        fprintf(stderr, "Error: invalid value '%s' for '--%s'\n", val_str, opt->long_flag);
                        cli_free(root);
                        exit(1);
                    }
                    record_opt_occurrence(root, sc, opt, parsed);
                    consumed++;
                }

                if (consumed == 0)
                {
                    fprintf(stderr, "Error: option '--%s' requires at least one value\n", opt->long_flag);
                    cli_free(root);
                    exit(1);
                }
            }
            else
            {
                const char *val_str = NULL;
                if (eq)
                {
                    val_str = eq + 1;
                }
                else if (i + 1 < argc)
                {
                    val_str = argv[++i];
                }
                else
                {
                    fprintf(stderr, "Error: option '--%s' requires a value\n", opt->long_flag);
                    cli_free(root);
                    exit(1);
                }

                Value parsed = {0};
                if (!parse_value_str(opt->type, val_str, &parsed))
                {
                    fprintf(stderr, "Error: invalid value '%s' for '--%s'\n", val_str, opt->long_flag);
                    cli_free(root);
                    exit(1);
                }

                record_opt_occurrence(root, sc, opt, parsed);
            }
        }
        else if (!end_of_opts && arg[0] == '-' && arg[1] != '\0')
        {
            for (size_t j = 1; arg[j] != '\0'; j++)
            {
                char flag = arg[j];
                cli_mutex_t *mutex = NULL;
                cli_opt_t *opt = find_short_opt(sc, flag, ci, &mutex);
                if (!opt)
                {
                    fprintf(stderr, "Error: unknown option '-%c'\n", flag);
                    cli_free(root);
                    exit(1);
                }

                check_mutex_conflict(root, mutex, opt);

                if (opt->kind == CLI_OPT_KIND_FLAG || opt->type == VAL_NONE)
                {
                    Value v = {0};
                    v.type = VAL_NONE;
                    v.as.i = 1;
                    record_opt_occurrence(root, sc, opt, v);
                }
                else if (opt->flags & CLI_OPT_FLAG_VARIADIC)
                {
                    size_t consumed = 0;
                    if (arg[j + 1] != '\0')
                    {
                        Value parsed = {0};
                        if (!parse_value_str(opt->type, &arg[j + 1], &parsed))
                        {
                            fprintf(stderr, "Error: invalid value '%s' for '-%c'\n", &arg[j + 1], flag);
                            cli_free(root);
                            exit(1);
                        }
                        record_opt_occurrence(root, sc, opt, parsed);
                        consumed++;
                    }

                    while (i + 1 < argc && argv[i + 1][0] != '-')
                    {
                        const char *val_str = argv[++i];
                        Value parsed = {0};
                        if (!parse_value_str(opt->type, val_str, &parsed))
                        {
                            fprintf(stderr, "Error: invalid value '%s' for '-%c'\n", val_str, flag);
                            cli_free(root);
                            exit(1);
                        }
                        record_opt_occurrence(root, sc, opt, parsed);
                        consumed++;
                    }

                    if (consumed == 0)
                    {
                        fprintf(stderr, "Error: option '-%c' requires at least one value\n", flag);
                        cli_free(root);
                        exit(1);
                    }
                    break;
                }
                else
                {
                    const char *val_str = NULL;
                    if (arg[j + 1] != '\0')
                    {
                        val_str = &arg[j + 1];
                    }
                    else if (i + 1 < argc)
                    {
                        val_str = argv[++i];
                    }
                    else
                    {
                        fprintf(stderr, "Error: option '-%c' requires a value\n", flag);
                        cli_free(root);
                        exit(1);
                    }

                    Value parsed = {0};
                    if (!parse_value_str(opt->type, val_str, &parsed))
                    {
                        fprintf(stderr, "Error: invalid value '%s' for '-%c'\n", val_str, flag);
                        cli_free(root);
                        exit(1);
                    }

                    record_opt_occurrence(root, sc, opt, parsed);
                    break;
                }
            }
        }
        else
        {
            cli_opt_t *pos = find_next_positional(sc);
            if (!pos)
            {
                fprintf(stderr, "Error: unexpected argument '%s'\n", arg);
                cli_free(root);
                exit(1);
            }

            Value parsed = {0};
            if (!parse_value_str(pos->type, arg, &parsed))
            {
                fprintf(stderr, "Error: invalid value '%s' for '%s'\n", arg, pos->long_flag);
                cli_free(root);
                exit(1);
            }

            record_opt_occurrence(root, sc, pos, parsed);
        }
    }

    validate_subcmd(root, sc);
}

bool cli_parse(cli_parser_t *parser, int argc, char **argv, int *out_subcmd)
{
    if (!parser)
    {
        return false;
    }

    bool ci = (parser->flags & CLI_PARSER_FLAG_CASE_INSENSITIVE) != 0;

    cli_map_free(parser->values);
    parser->values = cli_map_new(32);
    if (!parser->values)
    {
        cli_panic(parser, "Out of memory allocating CLI value map");
    }

    if (!parser->subcmds || parser->subcmds[0] == NULL)
    {
        if (argc > 1 && (cli_str_eq(argv[1], "-v", ci) || cli_str_eq(argv[1], "--version", ci)))
        {
            cli_print_version(parser);
            cli_free(parser);
            exit(0);
        }
        cli_print_root_help(parser);
        cli_free(parser);
        exit(argc > 1 && (cli_str_eq(argv[1], "-h", ci) || cli_str_eq(argv[1], "--help", ci)) ? 0 : 1);
    }

    const char **path = (const char **)malloc((size_t)(argc + 2) * sizeof(const char *));
    if (!path)
    {
        cli_panic(parser, "Out of memory building command path");
    }

    size_t path_len = 0;
    path[path_len++] = parser->prog ? parser->prog : "app";

    int idx = 1;
    cli_subcmd_t *current = NULL;

    if (idx < argc && argv[idx][0] != '-')
    {
        current = find_subcmd_in(parser->subcmds, argv[idx], ci);
        if (!current)
        {
            fprintf(stderr, "Error: unknown subcommand '%s'\n", argv[idx]);
            free(path);
            cli_free(parser);
            exit(1);
        }
        idx++;
    }
    else
    {
        current = parser->subcmds[0];
    }

    path[path_len++] = current->name;

    while (idx < argc && argv[idx][0] != '-' && current->children && current->children[0] != NULL)
    {
        cli_subcmd_t *next = find_subcmd_in(current->children, argv[idx], ci);
        if (!next)
        {
            fprintf(stderr, "Error: unknown subcommand '%s'\n", argv[idx]);
            free(path);
            cli_free(parser);
            exit(1);
        }
        current = next;
        path[path_len++] = current->name;
        idx++;
    }

    if (out_subcmd)
    {
        *out_subcmd = current->id;
    }

    init_subcmd_defaults(parser, current);
    parse_subcmd_args(parser, current, argc, argv, idx, path, path_len);

    free(path);
    return true;
}
