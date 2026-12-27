#include "common/cfg.h"
#include "common/runtime.h"
#include "daemon/daemon.h"
#include "setup/uninstall/uninstall.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    const cli_version_t version = { 1, 0, 0 };
    agent_cfg_t cfg = {0};
    if (!parse_cfg(&cfg, argc > 0 ? argv[0] : "agent", "Windows agent", version, argc, argv, "config.ini"))
    {
        fprintf(stderr, "Failed to parse application configuration.\n");
        return 2;
    }

    log_init();
    log_add_sink(log_console_sink(cfg.mode == AGENT_MODE_DAEMON ? cfg.level : LOG_LEVEL_INFO));
    if (cfg.mode == AGENT_MODE_SETUP)
    {
        setup_ctx_t setup = {0};
        setup.app = "NodeAgent";
        setup.no_wizard = cfg.no_wizard;
        setup.prefs = cfg.prefs;
        memset(&cfg.prefs, 0, sizeof(cfg.prefs));
        int status = setup_walk(&setup) == SETUP_OK ? 0 : 1;
        cfg_clear(&cfg);
        log_close();
        return status;
    }

    if (cfg.mode == AGENT_MODE_UNINSTALL)
    {
        uninstall_ctx_t uninstall = {0};
        uninstall.app = "NodeAgent";
        uninstall.homedir = cfg.homedir;
        int status = uninstall_walk(&uninstall) == UNINSTALL_OK ? 0 : 1;
        cfg.homedir = NULL;
        cfg_clear(&cfg);
        log_close();
        return status;
    }

    if (!runtime_init())
    {
        cfg_clear(&cfg);
        log_close();
        return 1;
    }
    int status = daemon_run(&cfg, runtime_get_stop_handle());
    runtime_shutdown();
    cfg_clear(&cfg);
    log_close();
    return status;
}
