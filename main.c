#include "cfg.h"
#include "daemon.h"
#include "log/log.h"
#include "runtime.h"
#include "setup.h"
#include "uninstall.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>

static int node_setup(const char *app, const agent_cfg_t *cfg)
{
    LOG_TRACE("Preparing setup for %s in '%s'. Automatic setup is %s.", app,
              cfg->homedir ? cfg->homedir : "(not set)", cfg->no_wizard ? "enabled" : "disabled");

    setup_ctx_t ctx = {0};
    ctx.app = (char *)app;
    ctx.homedir = cfg->homedir;
    ctx.no_wizard = cfg->no_wizard;
    ctx.step = AGENT_SETUP_CHECK_STATE;
    ctx.opts.base_url = cfg->base_url;
    ctx.opts.token = cfg->token;
    ctx.opts.admin_cid = cfg->cid;
    ctx.opts.announcement_channel = cfg->channel_cid;

    setup_status_t status = setup_walk(&ctx);
    if (status == SETUP_ERROR_ALREADY_INSTALLED)
    {
        LOG_ERROR("%s is already installed. Use --daemon to start the service.", app);
        return 1;
    }

    if (status != SETUP_OK)
    {
        LOG_ERROR("%s setup failed (status=%d)", app, status);
        return 1;
    }

    LOG_TRACE("Setup for %s completed successfully.", app);
    return 0;
}

static int node_uninstall(const char *app, const agent_cfg_t *cfg)
{
    LOG_TRACE("Preparing to remove %s from '%s'.", app, cfg->homedir ? cfg->homedir : "(not set)");

    uninstall_ctx_t ctx = {0};
    ctx.app = (char *)app;
    ctx.homedir = cfg->homedir;
    ctx.step = AGENT_UNINSTALL_CHECK_STATE;
    ctx.opts.base_url = cfg->base_url;
    ctx.opts.token = cfg->token;
    ctx.opts.admin_cid = cfg->cid;
    ctx.opts.announcement_channel = cfg->channel_cid;

    uninstall_status_t status = uninstall(&ctx);
    if (status == UNINSTALL_ERROR_NOT_INSTALLED)
    {
        LOG_ERROR("%s is not installed.", app);
        return 1;
    }

    if (status != UNINSTALL_OK)
    {
        LOG_ERROR("%s uninstall failed (status=%d)", app, status);
        return 1;
    }

    LOG_INFO("%s uninstalled successfully", app);
    LOG_TRACE("Removal of %s completed successfully.", app);
    return 0;
}

int main(int argc, char **argv)
{
    const char *app = "NodeAgent";
    agent_cfg_t cfg = {0};
    cli_version_t ver = { 1, 0, 0 };

    if (!parse_cfg(&cfg, app, "Windows Node Agent", ver, argc, argv, "config.ini"))
    {
        return 1;
    }

    log_init(cfg.level);
    if (!log_add_sink(log_console_sink(LOG_LEVEL_TRACE)))
    {
        fprintf(stderr, "Could not initialize the console log output.\n");
        log_close();
        cfg_clear(&cfg);
        return 1;
    }

    char *log_path = cfg.homedir ? strnewf("%s\\agent.log", cfg.homedir) : _strdup("agent.log");
    if (!log_path)
    {
        LOG_ERROR("Could not prepare the application log path.");
        log_close();
        cfg_clear(&cfg);
        return 1;
    }

    if (!log_add_sink(log_file_sink(log_path, LOG_LEVEL_TRACE)))
    {
        LOG_ERROR("Could not open the application log file.");
        free(log_path);
        log_close();
        cfg_clear(&cfg);
        return 1;
    }
    free(log_path);

    LOG_INFO("Logging is ready.");
    LOG_INFO("Starting %s in %s mode", app, cfg_mode_name(cfg.mode));

    int rc = 0;
    switch (cfg.mode)
    {
        case AGENT_MODE_UNINSTALL:
            rc = node_uninstall(app, &cfg);
            break;

        case AGENT_MODE_DAEMON:
            if (!runtime_init())
            {
                rc = 1;
                break;
            }
            LOG_INFO("Starting the daemon from '%s'.", cfg.homedir ? cfg.homedir : "(not set)");
            rc = daemon_run(&cfg, runtime_get_stop_handle());
            runtime_shutdown();
            break;

        case AGENT_MODE_SETUP:
        default:
            rc = node_setup(app, &cfg);
            break;
    }

    LOG_INFO("%s is exiting with code %d.", app, rc);
    cfg_clear(&cfg);
    log_flush();
    log_close();
    return rc;
}
