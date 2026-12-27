#include "uninstall.h"
#include "../../common/log.h"
#include "../utils/utils.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <tlhelp32.h>

static const char *get_app_name(const uninstall_ctx_t *ctx)
{
    return (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
}

static char *resolve_homedir(const uninstall_ctx_t *ctx)
{
    if (ctx->homedir && ctx->homedir[0] != '\0')
    {
        return _strdup(ctx->homedir);
    }
    return resolve_default_homedir(get_app_name(ctx));
}

static char *read_manifest_value(const char *dir, const char *target_key)
{
    if (!dir)
    {
        return NULL;
    }

    char *manifest_path = strnewf("%s\\manifest.ini", dir);
    if (!manifest_path)
    {
        return NULL;
    }

    FILE *fp = fopen(manifest_path, "rb");
    free(manifest_path);
    if (!fp)
    {
        return NULL;
    }

    char *result = NULL;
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

        if (strcmp(key, target_key) == 0 && val[0] != '\0')
        {
            result = _strdup(val);
            break;
        }
    }

    fclose(fp);
    return result;
}

static uninstall_tx_result_t tx_verify_installed(uninstall_ctx_t *ctx)
{
    const char *app_name = get_app_name(ctx);
    char *dir = resolve_homedir(ctx);

    bool has_manifest = false;
    bool has_config = false;

    if (dir)
    {
        char *manifest_path = strnewf("%s\\manifest.ini", dir);
        if (manifest_path)
        {
            has_manifest = (GetFileAttributesA(manifest_path) != INVALID_FILE_ATTRIBUTES);
            free(manifest_path);
        }

        char *cfg_path = strnewf("%s\\config.ini", dir);
        if (cfg_path)
        {
            has_config = (GetFileAttributesA(cfg_path) != INVALID_FILE_ATTRIBUTES);
            free(cfg_path);
        }

        free(dir);
    }

    bool has_user_autorun = autorun_iexist(AUTORUN_USER, app_name);
    bool has_machine_autorun = autorun_iexist(AUTORUN_MACHINE, app_name);

    if (!has_manifest && !has_config && !has_user_autorun && !has_machine_autorun)
    {
        return UTX_ERR(ENOENT, strnewf("'%s' is not installed", app_name));
    }

    return UTX_OK();
}

static bool kill_processes_by_path(const char *target_path)
{
    if (!target_path || target_path[0] == '\0')
    {
        return true;
    }

    DWORD self_pid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    PROCESSENTRY32 pe;
    pe.dwSize = sizeof(pe);

    bool all_ok = true;
    if (Process32First(snap, &pe))
    {
        do
        {
            if (pe.th32ProcessID == 0 || pe.th32ProcessID == self_pid)
            {
                continue;
            }

            HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
            if (!proc)
            {
                continue;
            }

            char proc_path[MAX_PATH];
            DWORD sz = MAX_PATH;
            if (QueryFullProcessImageNameA(proc, 0, proc_path, &sz) && _stricmp(proc_path, target_path) == 0)
            {
                LOG_INFO("Stopping running daemon process (PID %lu).", (unsigned long)pe.th32ProcessID);
                if (!TerminateProcess(proc, 0))
                {
                    all_ok = false;
                }
                else
                {
                    WaitForSingleObject(proc, 3000);
                }
            }

            CloseHandle(proc);
        }
        while (Process32Next(snap, &pe));
    }

    CloseHandle(snap);
    return all_ok;
}

static uninstall_tx_result_t tx_stop_daemon(uninstall_ctx_t *ctx)
{
    const char *app_name = get_app_name(ctx);
    char *dir = resolve_homedir(ctx);
    if (!dir)
    {
        return UTX_OK();
    }

    char *bin_path = read_manifest_value(dir, "installed_bin_path");
    if (!bin_path)
    {
        bin_path = strnewf("%s\\bin\\%s.exe", dir, app_name);
    }
    free(dir);

    if (!bin_path)
    {
        return UTX_ERR(ENOMEM, _strdup("failed to allocate binary path"));
    }

    bool ok = kill_processes_by_path(bin_path);
    if (!ok)
    {
        DWORD err = GetLastError();
        char *msg = strnewf("failed to stop running process '%s'", bin_path);
        free(bin_path);
        return UTX_ERR(err, msg);
    }

    free(bin_path);
    return UTX_OK();
}

static uninstall_tx_result_t tx_remove_autorun(uninstall_ctx_t *ctx)
{
    const char *app_name = get_app_name(ctx);
    char *dir = resolve_homedir(ctx);

    char *entry = read_manifest_value(dir, "autorun_entry");
    char *scope_str = read_manifest_value(dir, "autorun_scope");
    free(dir);

    if (entry && scope_str)
    {
        autorun_scope_t scope = (autorun_scope_t)atoi(scope_str);
        free(scope_str);

        if (autorun_iexist(scope, entry) && !autorun_rmme(scope, entry))
        {
            char *msg = strnewf("failed to remove autorun entry '%s'", entry);
            free(entry);
            return UTX_ERR(EACCES, msg);
        }

        free(entry);
        return UTX_OK();
    }

    free(entry);
    free(scope_str);

    autorun_scope_t scopes[2] = { AUTORUN_USER, AUTORUN_MACHINE };
    for (size_t i = 0; i < 2; i++)
    {
        if (autorun_iexist(scopes[i], app_name) && !autorun_rmme(scopes[i], app_name))
        {
            return UTX_ERR(EACCES, strnewf("failed to remove autorun entry '%s'", app_name));
        }
    }

    return UTX_OK();
}

static bool remove_file_if_present(const char *path, DWORD *out_err)
{
    if (!path || path[0] == '\0')
    {
        return true;
    }

    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
    {
        return true;
    }

    if (!DeleteFileA(path))
    {
        if (out_err)
        {
            *out_err = GetLastError();
        }
        return false;
    }

    return true;
}

static void remove_dir_if_empty(const char *path)
{
    if (!path || path[0] == '\0')
    {
        return;
    }

    if (!RemoveDirectoryA(path))
    {
        DWORD err = GetLastError();
        if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND && err != ERROR_DIR_NOT_EMPTY)
        {
            LOG_WARN("Could not remove directory '%s' (err=%lu).", path, (unsigned long)err);
        }
    }
}

static uninstall_tx_result_t tx_remove_files(uninstall_ctx_t *ctx)
{
    const char *app_name = get_app_name(ctx);
    char *dir = resolve_homedir(ctx);
    if (!dir)
    {
        return UTX_OK();
    }

    char *bin_path = read_manifest_value(dir, "installed_bin_path");
    if (!bin_path)
    {
        bin_path = strnewf("%s\\bin\\%s.exe", dir, app_name);
    }

    char *cfg_path = read_manifest_value(dir, "config_path");
    if (!cfg_path)
    {
        cfg_path = strnewf("%s\\config.ini", dir);
    }

    char *logs_dir = read_manifest_value(dir, "logs_dir");
    char *bin_dir = read_manifest_value(dir, "bin_dir");
    char *owned_home = read_manifest_value(dir, "homedir");
    char *manifest_path = strnewf("%s\\manifest.ini", dir);
    free(dir);

    DWORD err = 0;
    bool ok = true;
    char *err_msg = NULL;

    if (!remove_file_if_present(bin_path, &err))
    {
        ok = false;
        err_msg = strnewf("failed to delete binary '%s'", bin_path);
    }
    else if (!remove_file_if_present(cfg_path, &err))
    {
        ok = false;
        err_msg = strnewf("failed to delete config '%s'", cfg_path);
    }
    else if (!remove_file_if_present(manifest_path, &err))
    {
        ok = false;
        err_msg = strnewf("failed to delete manifest '%s'", manifest_path);
    }

    if (ok)
    {
        remove_dir_if_empty(logs_dir);
        remove_dir_if_empty(bin_dir);
        remove_dir_if_empty(owned_home);
    }

    free(bin_path);
    free(cfg_path);
    free(manifest_path);
    free(logs_dir);
    free(bin_dir);
    free(owned_home);

    if (!ok)
    {
        return UTX_ERR(err, err_msg);
    }

    return UTX_OK();
}

static const uninstall_tx_step_t k_steps[] = {
    [UNINSTALL_VERIFY_INSTALLED] = { "verify_installed", tx_verify_installed, NULL },
    [UNINSTALL_STOP_DAEMON]      = { "stop_daemon",      tx_stop_daemon,      NULL },
    [UNINSTALL_REMOVE_AUTORUN]   = { "remove_autorun",   tx_remove_autorun,   NULL },
    [UNINSTALL_REMOVE_FILES]     = { "remove_files",     tx_remove_files,     NULL },
};

static void rollback(uninstall_ctx_t *ctx)
{
    LOG_WARN("Rolling back uninstall transaction from stage %d.", ctx->current_step - 1);

    for (int i = ctx->current_step - 1; i >= 0; i--)
    {
        ctx->current_step = i;
        if (!k_steps[ctx->current_step].rollback)
        {
            continue;
        }

        uninstall_tx_result_t res = k_steps[ctx->current_step].rollback(ctx);
        if (res.status != UNINSTALL_OK)
        {
            LOG_ERROR("Rollback failed at '%s': %s (err=%d).", k_steps[ctx->current_step].name, res.msg ? res.msg : "unknown error", res.err);
            free(res.msg);
        }
    }
}

static uninstall_status_t commit(uninstall_ctx_t *ctx)
{
    for (; ctx->current_step < UNINSTALL_DONE; ctx->current_step++)
    {
        LOG_TRACE("Committing stage '%s'.", k_steps[ctx->current_step].name);

        uninstall_tx_result_t res = k_steps[ctx->current_step].commit(ctx);
        if (res.status != UNINSTALL_OK)
        {
            LOG_ERROR("Stage '%s' failed: %s (err=%d).", k_steps[ctx->current_step].name, res.msg ? res.msg : "unknown error", res.err);
            free(res.msg);
            rollback(ctx);
            return UNINSTALL_ERR;
        }
    }

    return UNINSTALL_OK;
}

uninstall_status_t uninstall_walk(uninstall_ctx_t *ctx)
{
    if (!ctx)
    {
        LOG_ERROR("Removal cannot start because its workflow state is missing.");
        return UNINSTALL_ERR;
    }

    uninstall_status_t status = commit(ctx);
    LOG_INFO("The removal workflow ended with status %d.", status);
    return status;
}
