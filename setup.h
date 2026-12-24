#ifndef SETUP_H
#define SETUP_H

#include <stdbool.h>
#include "autorun.h"
#include "bot.h"

typedef enum
{
    SETUP_OK = 0,
    SETUP_ERROR,
    SETUP_ERROR_ALREADY_INSTALLED
}
setup_status_t;

typedef enum
{
    AGENT_STATE_NOT_INSTALLED,
    AGENT_STATE_INSTALLED
}
agent_install_state_t;

typedef enum
{
    AGENT_SETUP_CHECK_STATE,
    AGENT_SETUP_POPULATE_PREFS,
    AGENT_SETUP_APPLY_WIZARD_PREFS,
    AGENT_SETUP_ANNOUNCE,
    AGENT_SETUP_RUN_DAEMON,
    AGENT_SETUP_DONE
}
agent_setup_steps_t;

typedef struct
{
    char *base_url;
    char *token;
    long long admin_cid;
    long long announcement_channel;
}
agent_telegram_options_t;

typedef struct
{
    char *homedir;
    char *token;
    char *base_url;
    char *cid;
    char *channel_cid;
    bool autorun;
    autorun_scope_t autorun_scope;
}
wizard_prefs_t;

typedef struct
{
    char *app;
    char *homedir;
    bool no_wizard;
    tg_bot_t bot;
    agent_telegram_options_t opts;
    wizard_prefs_t prefs;
    agent_install_state_t state;
    agent_setup_steps_t step;
}
setup_ctx_t;

setup_status_t setup_walk(setup_ctx_t *ctx);

#endif /* SETUP_H */
