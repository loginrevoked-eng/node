#ifndef CFG_H
#define CFG_H

#include "autorun.h"
#include "cli/cli.h"
#include "log/log.h"
#include <stdbool.h>

typedef enum
{
    AGENT_MODE_SETUP = 0,
    AGENT_MODE_DAEMON,
    AGENT_MODE_UNINSTALL
}
agent_mode_t;

typedef struct
{
    agent_mode_t mode;
    bool no_wizard;
    log_level_t level;
    char *homedir;
    char *token;
    char *base_url;
    long long cid;
    long long channel_cid;
    bool autorun;
    autorun_scope_t autorun_scope;
}
agent_cfg_t;

bool parse_cfg(agent_cfg_t *cfg, const char *prog, const char *desc, cli_version_t version, int argc, char **argv, const char *ini_name);
void cfg_clear(agent_cfg_t *cfg);
const char *cfg_mode_name(agent_mode_t mode);

#endif /* CFG_H */
