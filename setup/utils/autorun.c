#include "autorun.h"
#include "../../common/log.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

static const char *RUN_KEY_PATH = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";

static const char *scope_to_str(autorun_scope_t scope)
{
    return (scope == AUTORUN_MACHINE) ? "HKLM" : "HKCU";
}

static HKEY get_root_key(autorun_scope_t scope)
{
    if (scope == AUTORUN_MACHINE)
    {
        return HKEY_LOCAL_MACHINE;
    }
    return HKEY_CURRENT_USER;
}

bool autorun_addme(autorun_scope_t scope, const char *app_name, const char *args)
{
    char exe_path[MAX_PATH];
    char command[MAX_PATH * 2];
    HKEY h_key = NULL;
    LONG status;
    DWORD len;

    LOG_INFO("Adding an automatic startup entry for the %s account scope.", scope_to_str(scope));

    if (!app_name || app_name[0] == '\0')
    {
        LOG_ERROR("A name is required for the automatic startup entry.");
        return false;
    }

    len = GetModuleFileNameA(NULL, exe_path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH)
    {
        LOG_ERROR("Failed to resolve current executable path (err=%lu)", GetLastError());
        return false;
    }

    LOG_DEBUG("The current executable path was resolved.");

    if (args && args[0] != '\0')
    {
        if (snprintf(command, sizeof(command), "\"%s\" %s", exe_path, args) >= (int)sizeof(command))
        {
            LOG_ERROR("Autorun command string exceeded buffer size");
            return false;
        }
    }
    else
    {
        if (snprintf(command, sizeof(command), "\"%s\"", exe_path) >= (int)sizeof(command))
        {
            LOG_ERROR("Autorun command string exceeded buffer size");
            return false;
        }
    }

    LOG_TRACE("Preparing the Windows startup location for the new entry.");

    status = RegCreateKeyExA(
        get_root_key(scope),
        RUN_KEY_PATH,
        0,
        NULL,
        REG_OPTION_NON_VOLATILE,
        KEY_SET_VALUE | KEY_WOW64_64KEY,
        NULL,
        &h_key,
        NULL
    );

    if (status != ERROR_SUCCESS)
    {
        LOG_ERROR("Windows could not open the startup location (status %ld).", status);
        return false;
    }

    LOG_TRACE("Saving the automatic startup entry.");

    status = RegSetValueExA(
        h_key,
        app_name,
        0,
        REG_SZ,
        (const BYTE *)command,
        (DWORD)(strlen(command) + 1)
    );

    RegCloseKey(h_key);

    if (status != ERROR_SUCCESS)
    {
        LOG_ERROR("Windows could not save the automatic startup entry (status %ld).", status);
        return false;
    }

    LOG_INFO("The automatic startup entry was added for the %s account scope.", scope_to_str(scope));
    return true;
}

bool autorun_rmme(autorun_scope_t scope, const char *app_name)
{
    HKEY h_key = NULL;
    LONG status;

    LOG_INFO("Removing an automatic startup entry from the %s account scope.", scope_to_str(scope));

    if (!app_name || app_name[0] == '\0')
    {
        LOG_ERROR("A name is required to remove an automatic startup entry.");
        return false;
    }

    LOG_TRACE("Opening the Windows startup location.");

    status = RegOpenKeyExA(
        get_root_key(scope),
        RUN_KEY_PATH,
        0,
        KEY_SET_VALUE | KEY_WOW64_64KEY,
        &h_key
    );

    if (status != ERROR_SUCCESS)
    {
        LOG_ERROR("Windows could not open the startup location (status %ld).", status);
        return false;
    }

    LOG_TRACE("Removing the selected startup entry.");

    status = RegDeleteValueA(h_key, app_name);
    RegCloseKey(h_key);

    if (status == ERROR_FILE_NOT_FOUND)
    {
        LOG_INFO("Autorun entry '%s' was not present in %s", app_name, scope_to_str(scope));
        return true;
    }

    if (status != ERROR_SUCCESS)
    {
        LOG_ERROR("Windows could not remove the startup entry (status %ld).", status);
        return false;
    }

    LOG_INFO("The automatic startup entry was removed from the %s account scope.", scope_to_str(scope));
    return true;
}

bool autorun_iexist(autorun_scope_t scope, const char *app_name)
{
    HKEY h_key = NULL;
    LONG status;
    DWORD type = 0;

    LOG_TRACE("Checking the %s account scope for an automatic startup entry.", scope_to_str(scope));

    if (!app_name || app_name[0] == '\0')
    {
        LOG_ERROR("A name is required to check an automatic startup entry.");
        return false;
    }

    LOG_TRACE("Opening the Windows startup location for a status check.");

    status = RegOpenKeyExA(
        get_root_key(scope),
        RUN_KEY_PATH,
        0,
        KEY_QUERY_VALUE | KEY_WOW64_64KEY,
        &h_key
    );

    if (status != ERROR_SUCCESS)
    {
        if (status == ERROR_FILE_NOT_FOUND)
        {
        LOG_TRACE("The Windows startup location does not exist yet.");
            return false;
        }
        LOG_ERROR("Windows could not check the startup location (status %ld).", status);
        return false;
    }

    LOG_TRACE("Checking whether the selected startup entry exists.");

    status = RegQueryValueExA(
        h_key,
        app_name,
        NULL,
        &type,
        NULL,
        NULL
    );

    RegCloseKey(h_key);

    if (status == ERROR_SUCCESS)
    {
        LOG_DEBUG("The automatic startup entry exists in the %s account scope.", scope_to_str(scope));
        return true;
    }

    if (status == ERROR_FILE_NOT_FOUND)
    {
        LOG_TRACE("No matching automatic startup entry was found.");
        return false;
    }

    LOG_ERROR("Windows could not read the startup entry (status %ld).", status);
    return false;
}
