#include "internals.h"

#include <stdlib.h>

void cli_free_subcmd_tree(cli_subcmd_t **list)
{
    if (!list)
    {
        return;
    }

    for (size_t i = 0; list[i] != NULL; i++)
    {
        cli_free_subcmd_tree(list[i]->children);
        cli_free_opt_list(&list[i]->opts);
        cli_free_mutexes(list[i]->mutexes);
        free(list[i]);
    }

    free(list);
}

cli_subcmd_t *cli_add_subcmd(cli_parser_t *parser, cli_subcmd_t *parent, const char *name, int id, const char *desc)
{
    if (!parser || !name || name[0] == '\0')
    {
        return NULL;
    }

    bool ci = (parser->flags & CLI_PARSER_FLAG_CASE_INSENSITIVE) != 0;
    cli_subcmd_t **siblings = parent ? parent->children : parser->subcmds;
    if (siblings)
    {
        for (size_t i = 0; siblings[i] != NULL; i++)
        {
            if (cli_str_eq(siblings[i]->name, name, ci))
            {
                return NULL;
            }
        }
    }

    cli_subcmd_t *node = (cli_subcmd_t *)calloc(1, sizeof(cli_subcmd_t));
    if (!node)
    {
        cli_panic(parser, "Out of memory allocating CLI subcommand");
    }

    node->name = name;
    node->id = id;
    node->desc = desc;

    cli_subcmd_t ***target_list = parent ? &parent->children : &parser->subcmds;
    if (!cli_append_ptr((void ***)target_list, node))
    {
        free(node);
        cli_panic(parser, "Out of memory registering CLI subcommand");
    }

    return node;
}
