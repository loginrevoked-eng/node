#include "setup.h"
#include "../utils/utils.h"

#include <errno.h>
#include <stdlib.h>

setup_tx_result_t tx_register_autorun(setup_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
    const setup_prefs_t *prefs = &ctx->prefs;

    if (!prefs->autorun)
    {
        if (autorun_iexist(prefs->autorun_scope, app_name))
        {
            autorun_rmme(prefs->autorun_scope, app_name);
        }
        return TX_OK();
    }

    char *args = strnewf("--daemon --homedir \"%s\"", prefs->homedir);
    if (!args)
    {
        return TX_ERR(ENOMEM, _strdup("failed to allocate autorun arguments"));
    }

    bool ok = autorun_addme(prefs->autorun_scope, app_name, args);
    free(args);

    if (!ok)
    {
        return TX_ERR(EACCES, strnewf("failed to register autorun entry '%s'", app_name));
    }

    ctx->manifest.autorun_scope = prefs->autorun_scope;
    ctx->manifest.autorun_entry = _strdup(app_name);
    if (!ctx->manifest.autorun_entry)
    {
        autorun_rmme(prefs->autorun_scope, app_name);
        return TX_ERR(ENOMEM, _strdup("failed to allocate manifest autorun entry"));
    }

    return TX_OK();
}

setup_tx_result_t rollback_autorun(setup_ctx_t *ctx)
{
    if (!ctx->manifest.autorun_entry)
    {
        return TX_OK();
    }

    if (!autorun_rmme(ctx->manifest.autorun_scope, ctx->manifest.autorun_entry))
    {
        return TX_ERR(EACCES, strnewf("failed to remove autorun entry '%s'", ctx->manifest.autorun_entry));
    }

    free(ctx->manifest.autorun_entry);
    ctx->manifest.autorun_entry = NULL;
    return TX_OK();
}
