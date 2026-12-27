#include "setup.h"
#include "../utils/utils.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool has_installed_config(const char *homedir)
{
    char *cfg_path = strnewf("%s\\config.ini", homedir);
    if (!cfg_path)
    {
        return false;
    }

    FILE *fp = fopen(cfg_path, "rb");
    free(cfg_path);
    if (!fp)
    {
        return false;
    }

    bool has_token = false;
    bool has_cid = false;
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

        if (strcmp(key, "token") == 0 && val[0] != '\0')
        {
            has_token = true;
        }
        else if (strcmp(key, "cid") == 0 && _strtoi64(val, NULL, 10) != 0)
        {
            has_cid = true;
        }
    }

    fclose(fp);
    return has_token && has_cid;
}

setup_tx_result_t tx_verify_not_installed(setup_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
    char *dir = (ctx->prefs.homedir && ctx->prefs.homedir[0] != '\0') ? _strdup(ctx->prefs.homedir) : resolve_default_homedir(app_name);
    if (!dir)
    {
        return TX_OK();
    }

    bool installed = has_installed_config(dir);
    free(dir);

    if (installed)
    {
        return TX_ERR(EEXIST, strnewf("'%s' is already installed", app_name));
    }

    return TX_OK();
}
