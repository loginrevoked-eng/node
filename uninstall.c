#include "uninstall.h"
#include "autorun.h"
#include "log/log.h"
#include "utils.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <process.h>

static void uninstall_clear_ctx(uninstall_ctx_t *ctx)
{
    LOG_TRACE("Releasing temporary data used during removal.");
    free(ctx->resolved_homedir);
    ctx->resolved_homedir = NULL;
}

static uninstall_status_t uninstall_step(uninstall_ctx_t *ctx)
{
    agent_uninstall_steps_t prev = ctx->step;
    if (ctx->step < AGENT_UNINSTALL_DONE)
    {
        ctx->step = (agent_uninstall_steps_t)(ctx->step + 1);
    }
    LOG_TRACE("Removal is moving from stage %d to stage %d.", prev, ctx->step);
    return UNINSTALL_OK;
}

static bool uninstall_load_existing_config(uninstall_ctx_t *ctx, const char *homedir)
{
    LOG_TRACE("Looking for saved settings that may be needed during removal.");

    char *cfg_path = strnewf("%s\\config.ini", homedir);
    if (!cfg_path)
    {
        LOG_ERROR("Failed to allocate config path");
        return false;
    }

    FILE *fp = fopen(cfg_path, "rb");
    if (!fp)
    {
    LOG_TRACE("No saved settings were found (system error %d).", errno);
        free(cfg_path);
        return false;
    }

    LOG_TRACE("Reading saved settings needed to remove the installation.");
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

        if (strcmp(key, "token") == 0 && (!ctx->opts.token || ctx->opts.token[0] == '\0'))
        {
            ctx->opts.token = _strdup(val);
            LOG_TRACE("Loaded the saved service credential.");
        }
        else if (strcmp(key, "cid") == 0 && ctx->opts.admin_cid == 0)
        {
            ctx->opts.admin_cid = _strtoi64(val, NULL, 10);
            LOG_TRACE("Loaded the saved administrator ID: %lld.", ctx->opts.admin_cid);
        }
        else if (strcmp(key, "base_url") == 0 && (!ctx->opts.base_url || ctx->opts.base_url[0] == '\0'))
        {
            ctx->opts.base_url = _strdup(val);
            LOG_TRACE("Loaded the saved service address.");
        }
        else if (strcmp(key, "autorun_scope") == 0)
        {
            ctx->autorun_scope = (autorun_scope_t)atoi(val);
            ctx->has_autorun_scope = true;
            LOG_TRACE("Loaded the saved startup account scope.");
        }
    }

    fclose(fp);
    free(cfg_path);
    return true;
}

static agent_install_state_t uninstall_enumerate_state(uninstall_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
    LOG_TRACE("Checking for installed files and startup entries for %s.", app_name);

    char *dir = (ctx->homedir && ctx->homedir[0] != '\0')
        ? _strdup(ctx->homedir)
        : resolve_default_homedir(app_name);

    bool has_config = false;
    if (dir)
    {
        has_config = uninstall_load_existing_config(ctx, dir);
        ctx->resolved_homedir = dir;
    }

    bool has_user_autorun = autorun_iexist(AUTORUN_USER, app_name);
    bool has_machine_autorun = autorun_iexist(AUTORUN_MACHINE, app_name);

    LOG_DEBUG("Installation check found saved settings: %s, current-user startup: %s, all-users startup: %s.",
              has_config ? "yes" : "no", has_user_autorun ? "yes" : "no", has_machine_autorun ? "yes" : "no");

    bool installed = (has_config || has_user_autorun || has_machine_autorun);
    agent_install_state_t state = installed ? AGENT_STATE_INSTALLED : AGENT_STATE_NOT_INSTALLED;

    LOG_DEBUG(state == AGENT_STATE_INSTALLED ? "An installation was found for removal." : "There is no installation to remove.");
    return state;
}

static uninstall_status_t uninstall_check_state(uninstall_ctx_t *ctx)
{
    LOG_TRACE("Checking whether removal can proceed.");
    ctx->state = uninstall_enumerate_state(ctx);

    if (ctx->state == AGENT_STATE_NOT_INSTALLED)
    {
        LOG_WARN("Removal stopped because the application is not installed.");
        return UNINSTALL_ERROR_NOT_INSTALLED;
    }

    LOG_INFO("The application is installed; starting removal.");
    return uninstall_step(ctx);
}

static uninstall_status_t uninstall_announce(uninstall_ctx_t *ctx)
{
    LOG_TRACE("Preparing an optional removal announcement.");

    if (!ctx->opts.token || ctx->opts.token[0] == '\0')
    {
        LOG_TRACE("No service credential is available, so no removal notice will be sent.");
        return uninstall_step(ctx);
    }

    if (ctx->opts.announcement_channel == 0 && ctx->opts.admin_cid == 0)
    {
        LOG_TRACE("No announcement recipient is configured, so no removal notice will be sent.");
        return uninstall_step(ctx);
    }

    if (!tg_bot_init(&ctx->bot, ctx->opts.token, ctx->opts.base_url, NULL))
    {
        LOG_WARN("Failed to initialize Telegram bot for uninstall announcement; continuing uninstall");
        return uninstall_step(ctx);
    }

    char host[64] = "node";
    DWORD size = sizeof(host);
    if (!GetComputerNameA(host, &size))
    {
    LOG_DEBUG("Windows did not return a computer name; using the generic name.");
    }

    char *msg = strnewf("Node uninstalling: %s (PID %d)", host, _getpid());
    if (!msg)
    {
        LOG_WARN("Failed to allocate uninstall announcement message; continuing uninstall");
        tg_bot_destroy(&ctx->bot);
        return uninstall_step(ctx);
    }

    LOG_DEBUG("The removal announcement has been prepared.");

    if (ctx->opts.announcement_channel != 0)
    {
        LOG_DEBUG("Sending the removal announcement to the configured channel.");
        if (!tg_bot_send_message(&ctx->bot, ctx->opts.announcement_channel, msg))
        {
            LOG_WARN("Failed to post uninstall announcement to channel %lld", ctx->opts.announcement_channel);
        }
    }

    if (ctx->opts.admin_cid != 0)
    {
        LOG_DEBUG("Sending the removal announcement to the configured administrator.");
        if (!tg_bot_send_message(&ctx->bot, ctx->opts.admin_cid, msg))
        {
            LOG_WARN("Failed to send uninstall announcement to admin %lld", ctx->opts.admin_cid);
        }
    }

    LOG_INFO("Sent the removal announcement from %s.", host);
    free(msg);
    tg_bot_destroy(&ctx->bot);
    return uninstall_step(ctx);
}

static uninstall_status_t uninstall_remove_autorun(uninstall_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
    LOG_TRACE("Checking startup entries for %s.", app_name);

    autorun_scope_t scopes[2] = { AUTORUN_USER, AUTORUN_MACHINE };
    for (size_t i = 0; i < 2; i++)
    {
        autorun_scope_t scope = scopes[i];
        LOG_DEBUG("Checking the %s startup location.", scope == AUTORUN_USER ? "current-user" : "all-users");

        if (autorun_iexist(scope, app_name))
        {
            LOG_INFO("Removing an automatic startup entry.");
            if (!autorun_rmme(scope, app_name))
            {
                LOG_ERROR("The automatic startup entry could not be removed.");
                return UNINSTALL_ERROR;
            }
            LOG_INFO("Removed the automatic startup entry for the selected account scope.");
        }
    }

    return uninstall_step(ctx);
}

static uninstall_status_t uninstall_remove_files(uninstall_ctx_t *ctx)
{
    LOG_TRACE("Removing saved setup files from the application home directory.");

    if (!ctx->resolved_homedir || ctx->resolved_homedir[0] == '\0')
    {
        LOG_TRACE("No home directory was resolved, so there are no saved files to remove.");
        return uninstall_step(ctx);
    }

    char *cfg_path = strnewf("%s\\config.ini", ctx->resolved_homedir);
    if (!cfg_path)
    {
        LOG_ERROR("Failed to allocate config file path for removal");
        return UNINSTALL_ERROR;
    }

    LOG_TRACE("Checking whether the saved settings file is present.");
    DWORD attrs = GetFileAttributesA(cfg_path);
    if (attrs != INVALID_FILE_ATTRIBUTES)
    {
        LOG_INFO("Removing the saved settings file.");
        if (!DeleteFileA(cfg_path))
        {
            LOG_ERROR("Windows could not remove the saved settings file (system error %lu).", GetLastError());
            free(cfg_path);
            return UNINSTALL_ERROR;
        }
        LOG_INFO("Removed the saved settings file.");
    }
    else
    {
        LOG_TRACE("There is no saved settings file to remove.");
    }
    free(cfg_path);

    LOG_TRACE("Removing the home directory if it is now empty.");
    if (RemoveDirectoryA(ctx->resolved_homedir))
    {
        LOG_INFO("Removed the empty application home directory.");
    }
    else
    {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
        {
            LOG_TRACE("The application home directory was already absent.");
        }
        else if (err == ERROR_DIR_NOT_EMPTY)
        {
            LOG_WARN("The application home directory is not empty, so remaining files were left in place.");
        }
        else
        {
            LOG_WARN("Windows could not remove the application home directory (system error %lu).", err);
        }
    }

    return uninstall_step(ctx);
}

static uninstall_status_t uninstall_walk(uninstall_ctx_t *ctx)
{
    if (!ctx)
    {
        LOG_ERROR("Removal cannot start because its workflow state is missing.");
        return UNINSTALL_ERROR;
    }

    LOG_TRACE("Starting the removal workflow.");
    uninstall_status_t status = UNINSTALL_OK;

    while (ctx->step != AGENT_UNINSTALL_DONE)
    {
        LOG_TRACE("Processing removal stage %d.", ctx->step);

        switch (ctx->step)
        {
            case AGENT_UNINSTALL_CHECK_STATE:
                status = uninstall_check_state(ctx);
                break;

            case AGENT_UNINSTALL_ANNOUNCE:
                status = uninstall_announce(ctx);
                break;

            case AGENT_UNINSTALL_REMOVE_AUTORUN:
                status = uninstall_remove_autorun(ctx);
                break;

            case AGENT_UNINSTALL_REMOVE_FILES:
                status = uninstall_remove_files(ctx);
                break;

            default:
                LOG_ERROR("The removal workflow reached an unknown stage (%d).", ctx->step);
                status = UNINSTALL_ERROR;
                break;
        }

        if (status != UNINSTALL_OK)
        {
            LOG_TRACE("Removal stopped at stage %d with status %d.", ctx->step, status);
            break;
        }
    }

    uninstall_clear_ctx(ctx);
    LOG_INFO("The removal workflow ended with status %d.", status);
    return status;
}

uninstall_status_t uninstall(uninstall_ctx_t *ctx)
{
    return uninstall_walk(ctx);
}
