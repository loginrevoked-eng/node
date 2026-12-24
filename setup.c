#include "setup.h"
#include "setup_apply.h"
#include "daemon.h"
#include "log/log.h"
#include "runtime.h"
#include "utils.h"
#include "wizard.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <process.h>

static void setup_clear_prefs(setup_ctx_t *ctx)
{
    LOG_TRACE("Releasing the setup preferences after the workflow ends.");
    free(ctx->prefs.homedir);
    free(ctx->prefs.token);
    free(ctx->prefs.base_url);
    free(ctx->prefs.cid);
    free(ctx->prefs.channel_cid);
    memset(&ctx->prefs, 0, sizeof(ctx->prefs));
}

static setup_status_t setup_step(setup_ctx_t *ctx)
{
    agent_setup_steps_t prev = ctx->step;
    if (ctx->step < AGENT_SETUP_DONE)
    {
        ctx->step = (agent_setup_steps_t)(ctx->step + 1);
    }
    LOG_TRACE("Setup is moving from stage %d to stage %d.", prev, ctx->step);
    return SETUP_OK;
}

static bool apply_default_prefs(setup_ctx_t *ctx)
{
    if (!ctx)
    {
        return false;
    }

    wizard_prefs_t *prefs = &ctx->prefs;

    if (!prefs->homedir || prefs->homedir[0] == '\0')
    {
        free(prefs->homedir);
        prefs->homedir = resolve_default_homedir("NodeAgent");
    }

    free(prefs->token);
    free(prefs->base_url);
    free(prefs->cid);
    free(prefs->channel_cid);
    prefs->token = (ctx->opts.token && ctx->opts.token[0] != '\0') ? _strdup(ctx->opts.token) : NULL;
    prefs->base_url = (ctx->opts.base_url && ctx->opts.base_url[0] != '\0') ? _strdup(ctx->opts.base_url) : NULL;
    prefs->cid = (ctx->opts.admin_cid != 0) ? strnewf("%lld", ctx->opts.admin_cid) : NULL;
    prefs->channel_cid = (ctx->opts.announcement_channel != 0) ? strnewf("%lld", ctx->opts.announcement_channel) : NULL;
    prefs->autorun = true;
    prefs->autorun_scope = AUTORUN_USER;

    return prefs->homedir && prefs->token && prefs->cid;
}

static bool setup_has_installed_config(const char *homedir)
{
    LOG_TRACE("Checking the selected home directory for an existing installation.");

    char *cfg_path = strnewf("%s\\config.ini", homedir);
    if (!cfg_path)
    {
        LOG_ERROR("Failed to allocate config path");
        return false;
    }

    FILE *fp = fopen(cfg_path, "rb");
    if (!fp)
    {
    LOG_TRACE("No saved setup file was found (system error %d).", errno);
        free(cfg_path);
        return false;
    }

    LOG_TRACE("Checking whether the saved setup file contains required settings.");
    bool has_token = false;
    bool has_cid = false;
    char line[1024];

    while (fgets(line, sizeof(line), fp))
    {
        char *trimmed = trim_whitespace(line);
        if (trimmed[0] == '\0' || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[')
        {
            continue;
        }

        char *eq = strchr(trimmed, '=');
        if (!eq)
        {
            continue;
        }

        *eq = '\0';
        char *key = trim_whitespace(trimmed);
        char *val = trim_whitespace(eq + 1);

        if (strcmp(key, "token") == 0 && val[0] != '\0')
        {
            has_token = true;
        }
        else if (strcmp(key, "cid") == 0 && _strtoi64(val, NULL, 10) != 0)
        {
            has_cid = true;
        }
    }

    fclose(fp);
    free(cfg_path);

    bool installed = (has_token && has_cid);
    LOG_DEBUG(installed ? "The saved setup file contains the required installation settings." : "The saved setup file does not contain all required installation settings.");
    return installed;
}

static agent_install_state_t setup_enumerate_state(setup_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
    LOG_TRACE("Checking whether %s is already installed.", app_name);

    char *dir = (ctx->homedir && ctx->homedir[0] != '\0') ? _strdup(ctx->homedir) : resolve_default_homedir(app_name);

    if (!dir)
    {
        LOG_DEBUG("The home directory could not be resolved, so no installation was detected.");
        return AGENT_STATE_NOT_INSTALLED;
    }

    bool installed = setup_has_installed_config(dir);
    free(dir);

    agent_install_state_t state = installed ? AGENT_STATE_INSTALLED : AGENT_STATE_NOT_INSTALLED;
    LOG_DEBUG(state == AGENT_STATE_INSTALLED ? "An existing installation was found." : "No existing installation was found.");
    return state;
}

static setup_status_t setup_check_state(setup_ctx_t *ctx)
{
    LOG_TRACE("Checking the current installation state before setup.");
    ctx->state = setup_enumerate_state(ctx);

    if (ctx->state == AGENT_STATE_INSTALLED)
    {
        LOG_WARN("Setup stopped because the application is already installed.");
        return SETUP_ERROR_ALREADY_INSTALLED;
    }

    LOG_INFO("No existing installation was found; setup can proceed.");
    return setup_step(ctx);
}

static setup_status_t setup_populate_prefs(setup_ctx_t *ctx)
{
    LOG_TRACE("Collecting the preferences needed to complete setup.");

    if (ctx->no_wizard)
    {
        LOG_INFO("Automatic setup was requested; loading the default preferences.");
        if (!apply_default_prefs(ctx))
        {
            LOG_ERROR("The default setup preferences could not be prepared.");
            return SETUP_ERROR;
        }
        return setup_step(ctx);
    }

    if (!ctx->prefs.channel_cid && ctx->opts.announcement_channel != 0)
    {
        ctx->prefs.channel_cid = strnewf("%lld", ctx->opts.announcement_channel);
        if (!ctx->prefs.channel_cid)
        {
            LOG_ERROR("The announcement channel ID could not be prepared for setup.");
            return SETUP_ERROR;
        }
    }

    LOG_INFO("Launching setup wizard");
    if (!wizard_run(&ctx->prefs))
    {
        LOG_WARN("Setup wizard was canceled or failed");
        return SETUP_ERROR;
    }

    LOG_DEBUG("The wizard returned the selected home directory, account ID, and startup preference.");

    return setup_step(ctx);
}

static setup_status_t setup_apply_wizard_prefs(setup_ctx_t *ctx)
{
    LOG_TRACE("Applying the preferences collected during setup.");
    LOG_INFO("Saving the selected setup preferences.");

    if (!setup_apply(ctx->app, &ctx->prefs))
    {
        LOG_ERROR("The selected setup preferences could not be saved.");
        return SETUP_ERROR;
    }

    if (ctx->prefs.cid && ctx->prefs.cid[0] != '\0')
    {
        ctx->opts.admin_cid = _strtoi64(ctx->prefs.cid, NULL, 10);
    }
    if (ctx->prefs.channel_cid && ctx->prefs.channel_cid[0] != '\0')
    {
        ctx->opts.announcement_channel = _strtoi64(ctx->prefs.channel_cid, NULL, 10);
    }

    ctx->state = AGENT_STATE_INSTALLED;
    LOG_INFO("The selected setup preferences were saved successfully.");
    return setup_step(ctx);
}

static setup_status_t setup_announce(setup_ctx_t *ctx)
{
    LOG_TRACE("Preparing the setup completion announcement.");

    if (ctx->opts.announcement_channel == 0)
    {
        LOG_WARN("The setup announcement was skipped because no response channel is configured.");
        return setup_step(ctx);
    }

    if (!ctx->prefs.token || ctx->prefs.token[0] == '\0')
    {
        LOG_WARN("The setup announcement was skipped because the bot token is missing.");
        return setup_step(ctx);
    }

    if (!tg_bot_init(&ctx->bot, ctx->prefs.token, ctx->prefs.base_url, NULL))
    {
        LOG_WARN("The setup announcement was skipped because the API server could not be reached.");
        return setup_step(ctx);
    }

    char host[64] = "node";
    DWORD size = sizeof(host);
    if (!GetComputerNameA(host, &size))
    {
    LOG_DEBUG("Windows did not return a computer name; using the generic name.");
    }

    char *msg = strnewf("Node online: %s (PID %d)", host, _getpid());
    if (!msg)
    {
        LOG_ERROR("Failed to allocate announcement message");
        tg_bot_destroy(&ctx->bot);
        return SETUP_ERROR;
    }

    LOG_DEBUG("The setup announcement has been prepared.");

    LOG_DEBUG("Sending the setup announcement to the configured response channel.");
    bool sent = tg_bot_send_message(&ctx->bot, ctx->opts.announcement_channel, msg);
    if (!sent)
    {
        LOG_WARN("Failed to post the setup announcement to channel %lld.", ctx->opts.announcement_channel);
    }
    else
    {
        LOG_INFO("The setup completion announcement was sent to channel %lld from %s.", ctx->opts.announcement_channel, host);
    }
    free(msg);
    tg_bot_destroy(&ctx->bot);
    return setup_step(ctx);
}

static setup_status_t setup_run_daemon(setup_ctx_t *ctx)
{
    LOG_TRACE("Preparing the daemon after setup has completed.");

    if (!ctx->prefs.token || ctx->prefs.token[0] == '\0' ||
        ctx->opts.admin_cid == 0)
    {
        LOG_ERROR("The daemon cannot start because its credential or administrator ID is missing.");
        return SETUP_ERROR;
    }

    agent_cfg_t daemon_cfg = {0};
    daemon_cfg.mode = AGENT_MODE_DAEMON;
    daemon_cfg.homedir = ctx->homedir;
    daemon_cfg.token = ctx->prefs.token;
    daemon_cfg.base_url = ctx->prefs.base_url;
    daemon_cfg.cid = ctx->opts.admin_cid;
    daemon_cfg.channel_cid = ctx->opts.announcement_channel;

    if (!runtime_init())
    {
        LOG_ERROR("The daemon could not initialize its shutdown handler.");
        return SETUP_ERROR;
    }

    LOG_INFO("Starting the daemon message loop.");
    int daemon_status = daemon_run(&daemon_cfg, runtime_get_stop_handle());
    runtime_shutdown();
    if (daemon_status != 0)
    {
        LOG_ERROR("The daemon stopped with status %d.", daemon_status);
        return SETUP_ERROR;
    }

    LOG_INFO("The daemon message loop ended cleanly.");
    return setup_step(ctx);
}

setup_status_t setup_walk(setup_ctx_t *ctx)
{
    if (!ctx)
    {
    LOG_ERROR("Setup cannot start because its workflow state is missing.");
        return SETUP_ERROR;
    }

    LOG_TRACE("Starting the setup workflow.");
    setup_status_t status = SETUP_OK;

    while (ctx->step != AGENT_SETUP_DONE)
    {
        LOG_TRACE("Processing setup stage %d.", ctx->step);

        switch (ctx->step)
        {
            case AGENT_SETUP_CHECK_STATE:
                status = setup_check_state(ctx);
                break;

            case AGENT_SETUP_POPULATE_PREFS:
                status = setup_populate_prefs(ctx);
                break;

            case AGENT_SETUP_APPLY_WIZARD_PREFS:
                status = setup_apply_wizard_prefs(ctx);
                break;

            case AGENT_SETUP_ANNOUNCE:
                status = setup_announce(ctx);
                break;

            case AGENT_SETUP_RUN_DAEMON:
                status = setup_run_daemon(ctx);
                break;

            default:
        LOG_ERROR("The setup workflow reached an unknown stage (%d).", ctx->step);
                status = SETUP_ERROR;
                break;
        }

        if (status != SETUP_OK)
        {
            LOG_TRACE("Setup stopped at stage %d with status %d.", ctx->step, status);
            break;
        }
    }

    setup_clear_prefs(ctx);
    LOG_INFO("The setup workflow ended with status %d.", status);
    return status;
}
