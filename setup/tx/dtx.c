#include "setup.h"
#include "../../daemon/subp.h"
#include "../utils/utils.h"

#include <errno.h>
#include <stdlib.h>

setup_tx_result_t tx_run_daemon(setup_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";

    char *cmd = strnewf("\"%s\\bin\\%s.exe\" --daemon --homedir \"%s\"", ctx->prefs.homedir, app_name, ctx->prefs.homedir);
    if (!cmd)
    {
        return TX_ERR(ENOMEM, _strdup("failed to allocate daemon command line"));
    }

    if (!subp_spawn_async(&ctx->manifest.daemon_proc, cmd, false))
    {
        unsigned long err = ctx->manifest.daemon_proc.win32_error;
        free(cmd);
        return TX_ERR(err, strnewf("failed to spawn daemon process"));
    }

    free(cmd);
    ctx->manifest.daemon_pid = ctx->manifest.daemon_proc.pid;
    subp_detach(&ctx->manifest.daemon_proc);
    return TX_OK();
}

setup_tx_result_t rollback_daemon(setup_ctx_t *ctx)
{
    if (ctx->manifest.daemon_pid == 0)
    {
        return TX_OK();
    }

    if (!subp_terminate(&ctx->manifest.daemon_proc, 1))
    {
        unsigned long err = ctx->manifest.daemon_proc.win32_error;
        subp_close(&ctx->manifest.daemon_proc);
        ctx->manifest.daemon_pid = 0;
        return TX_ERR(err, strnewf("failed to terminate daemon process"));
    }

    subp_close(&ctx->manifest.daemon_proc);
    ctx->manifest.daemon_pid = 0;
    return TX_OK();
}
