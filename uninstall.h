#ifndef UNINSTALL_H
#define UNINSTALL_H

#include "setup.h"
#include <stdbool.h>

typedef enum
{
    UNINSTALL_OK = 0,
    UNINSTALL_ERROR,
    UNINSTALL_ERROR_NOT_INSTALLED
}
uninstall_status_t;

typedef enum
{
    AGENT_UNINSTALL_CHECK_STATE,
    AGENT_UNINSTALL_ANNOUNCE,
    AGENT_UNINSTALL_REMOVE_AUTORUN,
    AGENT_UNINSTALL_REMOVE_FILES,
    AGENT_UNINSTALL_DONE
}
agent_uninstall_steps_t;

typedef struct
{
    char *app;
    char *homedir;
    char *resolved_homedir;
    tg_bot_t bot;
    agent_telegram_options_t opts;
    autorun_scope_t autorun_scope;
    bool has_autorun_scope;
    agent_install_state_t state;
    agent_uninstall_steps_t step;
}
uninstall_ctx_t;

uninstall_status_t uninstall(uninstall_ctx_t *ctx);

#endif /* UNINSTALL_H */
