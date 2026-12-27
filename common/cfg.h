#ifndef CFG_H
#define CFG_H

#include "../cli/cli.h"
#include "../setup/tx/setup.h"
#include "log.h"
#include <stdbool.h>

typedef enum
{
    AGENT_MODE_SETUP = 0,
    AGENT_MODE_DAEMON,
    AGENT_MODE_UNINSTALL
} agent_mode_t;

typedef struct
{
    agent_mode_t mode;
    log_level_t level;
    setup_prefs_t prefs;
    char *homedir;
    char *token;
    char *base_url;
    long long cid;
    long long channel_cid;
    bool no_wizard;
} agent_cfg_t;

bool parse_cfg(agent_cfg_t *cfg, const char *prog, const char *desc, cli_version_t version, int argc, char **argv, const char *ini_name);
void cfg_clear(agent_cfg_t *cfg);

#endif /* CFG_H */
