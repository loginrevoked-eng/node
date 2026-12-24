#include "setup_apply.h"
#include "autorun.h"
#include "log/log.h"
#include "utils.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <shlobj.h>

static bool write_config_file(const char *app, const char *homedir, const wizard_prefs_t *prefs)
{
    LOG_TRACE("Preparing the setup configuration file.");

    char *cfg_path = strnewf("%s\\config.ini", homedir);
    if (!cfg_path)
    {
        LOG_ERROR("Failed to allocate config file path");
        return false;
    }

    LOG_DEBUG("Writing setup preferences for '%s' to the selected home directory.", app);

    FILE *fp = fopen(cfg_path, "wb");
    if (!fp)
    {
        LOG_ERROR("Failed to open '%s' for writing (errno=%d)", cfg_path, errno);
        free(cfg_path);
        return false;
    }

    LOG_TRACE("The configuration file is open; writing the selected preferences.");

    fprintf(fp, "[%s]\r\n", app);
    fprintf(fp, "homedir=%s\r\n", homedir);
    fprintf(fp, "token=%s\r\n", prefs->token ? prefs->token : "");
    fprintf(fp, "base_url=%s\r\n", prefs->base_url ? prefs->base_url : "");
    fprintf(fp, "cid=%s\r\n", prefs->cid ? prefs->cid : "");
    fprintf(fp, "channel_cid=%s\r\n", prefs->channel_cid ? prefs->channel_cid : "");
    fprintf(fp, "autorun=%d\r\n", prefs->autorun ? 1 : 0);
    fprintf(fp, "autorun_scope=%d\r\n", prefs->autorun_scope);

    if (ferror(fp))
    {
        LOG_ERROR("I/O stream error while writing '%s'", cfg_path);
        fclose(fp);
        free(cfg_path);
        return false;
    }

    LOG_TRACE("Flushing the configuration file before closing it.");
    if (fflush(fp) != 0)
    {
        LOG_ERROR("fflush failed on '%s' (errno=%d)", cfg_path, errno);
        fclose(fp);
        free(cfg_path);
        return false;
    }

    fclose(fp);
    LOG_INFO("Saved configuration to '%s'", cfg_path);
    free(cfg_path);

    LOG_TRACE("The configuration file was written successfully.");
    return true;
}

bool setup_apply(const char *app, wizard_prefs_t *prefs)
{
    const char *app_name = (app && app[0] != '\0') ? app : "NodeAgent";
    LOG_TRACE("Applying the selected setup preferences for '%s'.", app_name);

    if (!prefs)
    {
        LOG_ERROR("Setup preferences were not provided.");
        return false;
    }

    LOG_DEBUG("Applying preferences with autorun %s.", prefs->autorun ? "enabled" : "disabled");

    if (!prefs->homedir || prefs->homedir[0] == '\0')
    {
        LOG_TRACE("No home directory was selected; looking up the standard application directory.");
        char appdata[MAX_PATH];
        HRESULT hr = SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, appdata);
        if (SUCCEEDED(hr))
        {
            LOG_DEBUG("The standard application directory was found.");
            free(prefs->homedir);
            prefs->homedir = strnewf("%s\\%s", appdata, app_name);
        }
        else
        {
            LOG_DEBUG("Windows could not return the standard application directory (result 0x%08lx).", (unsigned long)hr);
        }

        if (!prefs->homedir)
        {
            LOG_ERROR("Failed to resolve default home directory");
            return false;
        }

        LOG_DEBUG("A default home directory was selected.");
    }
    else
    {
        LOG_DEBUG("Using the home directory selected during setup.");
    }

    LOG_TRACE("Preparing the application home directory.");
    if (!ensure_dir(prefs->homedir))
    {
        LOG_ERROR("The application home directory could not be prepared.");
        return false;
    }
    LOG_INFO("The application home directory is ready.");

    LOG_TRACE("Saving the setup preferences.");
    if (!write_config_file(app_name, prefs->homedir, prefs))
    {
        LOG_ERROR("The setup preferences could not be written to the application home directory.");
        return false;
    }

    LOG_TRACE("Applying the selected startup preference.");
    if (prefs->autorun)
    {
        char *args = strnewf("--daemon --homedir \"%s\"", prefs->homedir);
        if (!args)
        {
            LOG_ERROR("Failed to allocate autorun arguments");
            return false;
        }

        LOG_DEBUG("Registering the application to start automatically for the selected account scope.");
        bool ok = autorun_addme(prefs->autorun_scope, app_name, args);
        free(args);

        if (!ok)
        {
            LOG_ERROR("The application could not be registered for automatic startup.");
            return false;
        }

        LOG_INFO("The application is set to start automatically for account scope %d.", prefs->autorun_scope);
    }
    else
    {
        LOG_TRACE("Automatic startup is disabled; checking whether an old entry needs removal.");
        if (autorun_iexist(prefs->autorun_scope, app_name))
        {
            LOG_DEBUG("An old automatic startup entry was found and will be removed.");
            if (!autorun_rmme(prefs->autorun_scope, app_name))
            {
                LOG_WARN("An old automatic startup entry could not be removed.");
            }
            else
            {
                LOG_INFO("The old automatic startup entry was removed from account scope %d.", prefs->autorun_scope);
            }
        }
        else
        {
            LOG_TRACE("There is no existing automatic startup entry to remove.");
        }
    }

    LOG_INFO("The selected setup preferences were applied.");
    return true;
}
