#include "setup.h"
#include "../utils/utils.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static bool dir_exists(const char *path)
{
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

static setup_tx_result_t prepare_dirs(setup_ctx_t *ctx)
{
    const char *homedir = ctx->prefs.homedir;
    bool home_existed = dir_exists(homedir);

    if (!ensure_dir(homedir))
    {
        return TX_ERR(GetLastError(), strnewf("failed to create home directory '%s'", homedir));
    }

    if (!home_existed)
    {
        ctx->manifest.homedir = _strdup(homedir);
        if (!ctx->manifest.homedir)
        {
            return TX_ERR(ENOMEM, _strdup("failed to allocate manifest homedir"));
        }
    }

    char *bin_dir = strnewf("%s\\bin", homedir);
    if (!bin_dir)
    {
        return TX_ERR(ENOMEM, _strdup("failed to allocate bin directory path"));
    }

    bool bin_existed = dir_exists(bin_dir);
    if (!ensure_dir(bin_dir))
    {
        DWORD err = GetLastError();
        char *msg = strnewf("failed to create bin directory '%s'", bin_dir);
        free(bin_dir);
        return TX_ERR(err, msg);
    }

    if (!bin_existed)
    {
        ctx->manifest.bin_dir = bin_dir;
    }
    else
    {
        free(bin_dir);
    }

    char *logs_dir = strnewf("%s\\logs", homedir);
    if (!logs_dir)
    {
        return TX_ERR(ENOMEM, _strdup("failed to allocate logs directory path"));
    }

    bool logs_existed = dir_exists(logs_dir);
    if (!ensure_dir(logs_dir))
    {
        DWORD err = GetLastError();
        char *msg = strnewf("failed to create logs directory '%s'", logs_dir);
        free(logs_dir);
        return TX_ERR(err, msg);
    }

    if (!logs_existed)
    {
        ctx->manifest.logs_dir = logs_dir;
    }
    else
    {
        free(logs_dir);
    }

    return TX_OK();
}

static setup_tx_result_t copy_binary(setup_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";

    char src_path[MAX_PATH];
    DWORD len = GetModuleFileNameA(NULL, src_path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH)
    {
        return TX_ERR(GetLastError(), _strdup("failed to resolve current executable path"));
    }

    char *slash = strrchr(src_path, '\\');
    if (slash)
    {
        char sibling[MAX_PATH];
        *slash = '\0';
        snprintf(sibling, sizeof(sibling), "%s\\agentd.exe", src_path);
        *slash = '\\';
        if (GetFileAttributesA(sibling) != INVALID_FILE_ATTRIBUTES)
        {
            snprintf(src_path, sizeof(src_path), "%s", sibling);
        }
    }

    char *dst_path = strnewf("%s\\bin\\%s.exe", ctx->prefs.homedir, app_name);
    if (!dst_path)
    {
        return TX_ERR(ENOMEM, _strdup("failed to allocate destination binary path"));
    }

    if (_stricmp(src_path, dst_path) == 0)
    {
        free(dst_path);
        return TX_OK();
    }

    if (!CopyFileA(src_path, dst_path, FALSE))
    {
        DWORD err = GetLastError();
        char *msg = strnewf("failed to copy binary to '%s'", dst_path);
        free(dst_path);
        return TX_ERR(err, msg);
    }

    ctx->manifest.installed_bin_path = dst_path;
    return TX_OK();
}

setup_tx_result_t tx_install(setup_ctx_t *ctx)
{
    setup_tx_result_t res = prepare_dirs(ctx);
    if (res.status != SETUP_OK)
    {
        rollback_install(ctx);
        return res;
    }

    res = copy_binary(ctx);
    if (res.status != SETUP_OK)
    {
        rollback_install(ctx);
        return res;
    }

    return TX_OK();
}

setup_tx_result_t rollback_install(setup_ctx_t *ctx)
{
    if (ctx->manifest.installed_bin_path)
    {
        if (!DeleteFileA(ctx->manifest.installed_bin_path))
        {
            return TX_ERR(GetLastError(), strnewf("failed to delete binary '%s'", ctx->manifest.installed_bin_path));
        }
        free(ctx->manifest.installed_bin_path);
        ctx->manifest.installed_bin_path = NULL;
    }

    if (ctx->manifest.logs_dir)
    {
        if (!RemoveDirectoryA(ctx->manifest.logs_dir))
        {
            return TX_ERR(GetLastError(), strnewf("failed to remove logs directory '%s'", ctx->manifest.logs_dir));
        }
        free(ctx->manifest.logs_dir);
        ctx->manifest.logs_dir = NULL;
    }

    if (ctx->manifest.bin_dir)
    {
        if (!RemoveDirectoryA(ctx->manifest.bin_dir))
        {
            return TX_ERR(GetLastError(), strnewf("failed to remove bin directory '%s'", ctx->manifest.bin_dir));
        }
        free(ctx->manifest.bin_dir);
        ctx->manifest.bin_dir = NULL;
    }

    if (ctx->manifest.homedir)
    {
        if (!RemoveDirectoryA(ctx->manifest.homedir))
        {
            return TX_ERR(GetLastError(), strnewf("failed to remove home directory '%s'", ctx->manifest.homedir));
        }
        free(ctx->manifest.homedir);
        ctx->manifest.homedir = NULL;
    }

    return TX_OK();
}
