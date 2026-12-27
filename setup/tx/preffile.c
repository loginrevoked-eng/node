#include "setup.h"
#include "../utils/utils.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

setup_tx_result_t tx_write_config(setup_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
    const setup_prefs_t *prefs = &ctx->prefs;

    char *cfg_path = strnewf("%s\\config.ini", prefs->homedir);
    if (!cfg_path)
    {
        return TX_ERR(ENOMEM, _strdup("failed to allocate config path"));
    }

    FILE *fp = fopen(cfg_path, "wb");
    if (!fp)
    {
        int err = errno;
        char *msg = strnewf("failed to open '%s' for writing", cfg_path);
        free(cfg_path);
        return TX_ERR(err, msg);
    }

    fprintf(fp, "[%s]\r\n", app_name);
    fprintf(fp, "homedir=%s\r\n", prefs->homedir);
    fprintf(fp, "token=%s\r\n", prefs->token ? prefs->token : "");
    fprintf(fp, "base_url=%s\r\n", prefs->base_url ? prefs->base_url : "");
    fprintf(fp, "cid=%s\r\n", prefs->cid ? prefs->cid : "");
    fprintf(fp, "channel_cid=%s\r\n", prefs->channel_cid ? prefs->channel_cid : "");
    fprintf(fp, "autorun=%d\r\n", prefs->autorun ? 1 : 0);
    fprintf(fp, "autorun_scope=%d\r\n", prefs->autorun_scope);

    if (ferror(fp) || fflush(fp) != 0)
    {
        int err = errno;
        fclose(fp);
        DeleteFileA(cfg_path);
        char *msg = strnewf("failed to write config '%s'", cfg_path);
        free(cfg_path);
        return TX_ERR(err, msg);
    }

    fclose(fp);
    ctx->manifest.config_path = cfg_path;
    return TX_OK();
}

setup_tx_result_t rollback_config(setup_ctx_t *ctx)
{
    if (!ctx->manifest.config_path)
    {
        return TX_OK();
    }

    if (!DeleteFileA(ctx->manifest.config_path))
    {
        return TX_ERR(GetLastError(), strnewf("failed to delete config '%s'", ctx->manifest.config_path));
    }

    free(ctx->manifest.config_path);
    ctx->manifest.config_path = NULL;
    return TX_OK();
}
