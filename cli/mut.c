#include "internals.h"

#include <stdio.h>
#include <stdlib.h>

void cli_free_mutexes(cli_mutex_t **mutexes)
{
    if (!mutexes)
    {
        return;
    }

    for (size_t i = 0; mutexes[i] != NULL; i++)
    {
        cli_free_opt_list(&mutexes[i]->opts);
        free(mutexes[i]);
    }

    free(mutexes);
}

cli_mutex_t *cli_add_mutex(cli_subcmd_t *subcmd, uint32_t flags)
{
    if (!subcmd)
    {
        return NULL;
    }

    cli_mutex_t *mutex = (cli_mutex_t *)calloc(1, sizeof(cli_mutex_t));
    if (!mutex)
    {
        fprintf(stderr, "Error: Out of memory allocating mutex group\n");
        exit(1);
    }

    mutex->flags = flags;

    if (!cli_append_ptr((void ***)&subcmd->mutexes, mutex))
    {
        free(mutex);
        fprintf(stderr, "Error: Out of memory registering mutex group\n");
        exit(1);
    }

    return mutex;
}
