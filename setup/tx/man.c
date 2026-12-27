#include "setup.h"
#include "../utils/utils.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

setup_tx_result_t tx_write_manifest(setup_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
    setup_manifest_t *m = &ctx->manifest;

    char *manifest_path = strnewf("%s\\manifest.ini", ctx->prefs.homedir);
    if (!manifest_path)
    {
        return TX_ERR(ENOMEM, _strdup("failed to allocate manifest path"));
    }

    FILE *fp = fopen(manifest_path, "wb");
    if (!fp)
    {
        int err = errno;
        char *msg = strnewf("failed to open '%s' for writing", manifest_path);
        free(manifest_path);
        return TX_ERR(err, msg);
    }

    fprintf(fp, "[%s]\r\n", app_name);
    fprintf(fp, "homedir=%s\r\n", m->homedir ? m->homedir : "");
    fprintf(fp, "bin_dir=%s\r\n", m->bin_dir ? m->bin_dir : "");
    fprintf(fp, "logs_dir=%s\r\n", m->logs_dir ? m->logs_dir : "");
    fprintf(fp, "installed_bin_path=%s\r\n", m->installed_bin_path ? m->installed_bin_path : "");
    fprintf(fp, "config_path=%s\r\n", m->config_path ? m->config_path : "");
    fprintf(fp, "autorun_scope=%d\r\n", m->autorun_scope);
    fprintf(fp, "autorun_entry=%s\r\n", m->autorun_entry ? m->autorun_entry : "");

    if (ferror(fp) || fflush(fp) != 0)
    {
        int err = errno;
        fclose(fp);
        DeleteFileA(manifest_path);
        char *msg = strnewf("failed to write manifest '%s'", manifest_path);
        free(manifest_path);
        return TX_ERR(err, msg);
    }

    fclose(fp);
    m->manifest_path = manifest_path;
    return TX_OK();
}

setup_tx_result_t rollback_manifest(setup_ctx_t *ctx)
{
    if (!ctx->manifest.manifest_path)
    {
        return TX_OK();
    }

    if (!DeleteFileA(ctx->manifest.manifest_path))
    {
        return TX_ERR(GetLastError(), strnewf("failed to delete manifest '%s'", ctx->manifest.manifest_path));
    }

    free(ctx->manifest.manifest_path);
    ctx->manifest.manifest_path = NULL;
    return TX_OK();
}
