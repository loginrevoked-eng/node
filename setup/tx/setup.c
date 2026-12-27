#include "setup.h"
#include "../../common/log.h"

#include <stdlib.h>
#include <string.h>

static const setup_tx_step_t k_steps[] = {
    [SETUP_VERIFY_NOT_INSTALLED] = { "verify_not_installed", tx_verify_not_installed, NULL },
    [SETUP_COLLECT_PREFS]        = { "collect_prefs",        tx_collect_prefs,        NULL },
    [SETUP_PREPARE_DIR]          = { "prepare_dir",          tx_prepare_dir,          rollback_dir },
    [SETUP_INSTALL_BIN]          = { "install_bin",          tx_install_bin,          rollback_bin },
    [SETUP_WRITE_CONFIG]         = { "write_config",         tx_write_config,         rollback_config },
    [SETUP_REGISTER_AUTORUN]     = { "register_autorun",     tx_register_autorun,     rollback_autorun },
    [SETUP_WRITE_MANIFEST]       = { "write_manifest",       tx_write_manifest,       rollback_manifest },
    [SETUP_RUN_DAEMON]           = { "run_daemon",           tx_run_daemon,           rollback_daemon },
};

static void clear_prefs(setup_ctx_t *ctx)
{
    free(ctx->prefs.homedir);
    free(ctx->prefs.token);
    free(ctx->prefs.base_url);
    free(ctx->prefs.cid);
    free(ctx->prefs.channel_cid);
    memset(&ctx->prefs, 0, sizeof(ctx->prefs));
}

static void clear_manifest(setup_manifest_t *manifest)
{
    free(manifest->homedir);
    free(manifest->bin_dir);
    free(manifest->logs_dir);
    free(manifest->installed_bin_path);
    free(manifest->config_path);
    free(manifest->manifest_path);
    free(manifest->autorun_entry);
    memset(manifest, 0, sizeof(*manifest));
}

static void rollback(setup_ctx_t *ctx)
{
    LOG_WARN("Rolling back setup transaction from stage %d.", ctx->current_step - 1);

    for (int i = ctx->current_step - 1; i >= 0; i--)
    {
        ctx->current_step = i;
        if (!k_steps[ctx->current_step].rollback)
        {
            continue;
        }

        setup_tx_result_t res = k_steps[ctx->current_step].rollback(ctx);
        if (res.status != SETUP_OK)
        {
            LOG_ERROR("Rollback failed at '%s': %s (err=%d).", k_steps[ctx->current_step].name, res.msg ? res.msg : "unknown error", res.err);
            free(res.msg);
        }
    }
}

static setup_status_t commit(setup_ctx_t *ctx)
{
    for (; ctx->current_step < SETUP_DONE; ctx->current_step++)
    {
        LOG_TRACE("Committing stage '%s'.", k_steps[ctx->current_step].name);

        setup_tx_result_t res = k_steps[ctx->current_step].commit(ctx);
        if (res.status != SETUP_OK)
        {
            LOG_ERROR("Stage '%s' failed: %s (err=%d).", k_steps[ctx->current_step].name, res.msg ? res.msg : "unknown error", res.err);
            free(res.msg);
            rollback(ctx);
            return SETUP_ERR;
        }
    }

    return SETUP_OK;
}

setup_status_t setup_walk(setup_ctx_t *ctx)
{
    if (!ctx)
    {
        LOG_ERROR("Setup cannot start because its workflow state is missing.");
        return SETUP_ERR;
    }

    setup_status_t status = commit(ctx);
    clear_manifest(&ctx->manifest);
    clear_prefs(ctx);
    LOG_INFO("The setup workflow ended with status %d.", status);
    return status;
}
