#include "setup.h"
#include "../../common/kvgist.h"
#include "../utils/utils.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define GITHUB_TOKEN "ghp_your_token_here"
#define GIST_RAW_URL "https://githubusercontent.com"

setup_tx_result_t tx_collect_prefs(setup_ctx_t *ctx)
{
    const char *app_name = (ctx->app && ctx->app[0] != '\0') ? ctx->app : "NodeAgent";
    setup_prefs_t *prefs = &ctx->prefs;

    kv_map_t *cfg = NULL;
    if (!kv_parse_gist(&cfg, GITHUB_TOKEN, GIST_RAW_URL))
    {
        return TX_ERR(EIO, _strdup("failed to fetch or parse remote gist configuration"));
    }

    const char *token = kv_get(cfg, "token");
    const char *cid = kv_get(cfg, "cid");
    const char *homedir = kv_get(cfg, "homedir");

    if (token)
    {
        free(prefs->token);
        prefs->token = _strdup(token);
    }
    if (cid)
    {
        free(prefs->cid);
        prefs->cid = _strdup(cid);
    }
    if (homedir)
    {
        free(prefs->homedir);
        prefs->homedir = _strdup(homedir);
    }

    kv_clear(&cfg);

    if (!prefs->homedir || prefs->homedir[0] == '\0')
    {
        free(prefs->homedir);
        prefs->homedir = resolve_default_homedir(app_name);
        if (!prefs->homedir)
        {
            return TX_ERR(ENOMEM, _strdup("failed to resolve default home directory"));
        }
    }

    if (!prefs->token || prefs->token[0] == '\0' || !prefs->cid || prefs->cid[0] == '\0')
    {
        return TX_ERR(EINVAL, _strdup("missing required token or administrator chat ID"));
    }

    return TX_OK();
}
