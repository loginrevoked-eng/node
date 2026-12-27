#include "common/cfg.h"

#include "cli/getters.h"
#include "setup/utils/utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *copy_string(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *copy = (char *)malloc(n);
    if (copy) memcpy(copy, s, n);
    return copy;
}

static log_level_t parse_level(const char *value)
{
    if (!value || strcmp(value, "info") == 0) return LOG_LEVEL_INFO;
    if (strcmp(value, "trace") == 0) return LOG_LEVEL_TRACE;
    if (strcmp(value, "debug") == 0) return LOG_LEVEL_DEBUG;
    if (strcmp(value, "warn") == 0 || strcmp(value, "warning") == 0) return LOG_LEVEL_WARN;
    if (strcmp(value, "error") == 0) return LOG_LEVEL_ERROR;
    return LOG_LEVEL_INFO;
}

static bool add_common_options(cli_subcmd_t *cmd)
{
    const Value empty = { .type = VAL_STR, .as.str = "" };
    const Value zero = { .type = VAL_LL, .as.ll = 0 };
    const Value no = { .type = VAL_NONE, .as.i = 0 };
    return cli_add(cmd, NULL, CLI_OPT_KIND_OPTION, CLI_OPT_FLAG_NONE, 'H', "home", "Application home directory", VAL_STR, empty, NULL) &&
           cli_add(cmd, NULL, CLI_OPT_KIND_OPTION, CLI_OPT_FLAG_NONE, 't', "token", "Telegram bot token", VAL_STR, empty, NULL) &&
           cli_add(cmd, NULL, CLI_OPT_KIND_OPTION, CLI_OPT_FLAG_NONE, 'c', "cid", "Administrator chat ID", VAL_LL, zero, NULL) &&
           cli_add(cmd, NULL, CLI_OPT_KIND_OPTION, CLI_OPT_FLAG_NONE, 'a', "channel", "Announcement channel chat ID", VAL_LL, zero, NULL) &&
           cli_add(cmd, NULL, CLI_OPT_KIND_OPTION, CLI_OPT_FLAG_NONE, 'r', "base-url", "Bot API base URL", VAL_STR, empty, NULL) &&
           cli_add(cmd, NULL, CLI_OPT_KIND_FLAG, CLI_OPT_FLAG_NONE, 0, "no-wizard", "Skip the setup wizard", VAL_NONE, no, NULL);
}

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    char *end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) *--end = '\0';
    return s;
}

static bool load_ini(agent_cfg_t *cfg)
{
    char *path = strnewf("%s\\config.ini", cfg->homedir);
    if (!path) return false;
    FILE *fp = fopen(path, "rb");
    free(path);
    if (!fp) return false;

    char line[2048];
    while (fgets(line, sizeof(line), fp))
    {
        char *entry = trim(line);
        if (!*entry || *entry == '#' || *entry == ';' || *entry == '[') continue;
        char *eq = strchr(entry, '=');
        if (!eq) continue;
        *eq++ = '\0';
        char *key = trim(entry);
        char *value = trim(eq);
        if (!strcmp(key, "token") && (!cfg->token || !cfg->token[0])) cfg->token = copy_string(value);
        else if (!strcmp(key, "base_url") && (!cfg->base_url || !cfg->base_url[0])) cfg->base_url = copy_string(value);
        else if (!strcmp(key, "cid") && !cfg->cid) cfg->cid = strtoll(value, NULL, 10);
        else if (!strcmp(key, "channel_cid") && !cfg->channel_cid) cfg->channel_cid = strtoll(value, NULL, 10);
    }
    fclose(fp);
    return true;
}

bool parse_cfg(agent_cfg_t *cfg, const char *prog, const char *desc, cli_version_t version, int argc, char **argv, const char *ini_name)
{
    (void)ini_name;
    if (!cfg) return false;
    memset(cfg, 0, sizeof(*cfg));
    cfg->level = LOG_LEVEL_INFO;

    cli_parser_t parser;
    cli_parser(&parser, prog, desc, version, CLI_PARSER_FLAG_NONE);
    cli_subcmd_t *setup = cli_add_subcmd(&parser, NULL, "setup", AGENT_MODE_SETUP, "Run interactive setup");
    cli_subcmd_t *daemon = cli_add_subcmd(&parser, NULL, "daemon", AGENT_MODE_DAEMON, "Run the agent daemon");
    cli_subcmd_t *uninstall = cli_add_subcmd(&parser, NULL, "uninstall", AGENT_MODE_UNINSTALL, "Remove the agent");
    if (!setup || !daemon || !uninstall || !add_common_options(setup) || !add_common_options(daemon) ||
        !cli_add(daemon, NULL, CLI_OPT_KIND_OPTION, CLI_OPT_FLAG_NONE, 0, "level", "Log level (trace, debug, info, warn, error)", VAL_STR,
                 (Value){ .type = VAL_STR, .as.str = "info" }, NULL) ||
        !cli_add(uninstall, NULL, CLI_OPT_KIND_OPTION, CLI_OPT_FLAG_NONE, 'H', "home", "Application home directory", VAL_STR,
                 (Value){ .type = VAL_STR, .as.str = "" }, NULL))
    {
        cli_free(&parser);
        return false;
    }

    int mode = AGENT_MODE_SETUP;
    if (!cli_parse(&parser, argc, argv, &mode))
    {
        cli_free(&parser);
        return false;
    }
    cfg->mode = (agent_mode_t)mode;
    if (cfg->mode == AGENT_MODE_DAEMON)
        cfg->level = parse_level(cli_as_str(&parser, "level", "info"));
    const char *home = cli_as_str(&parser, "home", "");
    cfg->homedir = home[0] ? copy_string(home) : resolve_default_homedir("NodeAgent");
    if (!cfg->homedir) { cli_free(&parser); cfg_clear(cfg); return false; }
    cfg->prefs.homedir = copy_string(cfg->homedir);

    if (cfg->mode != AGENT_MODE_UNINSTALL)
    {
        cfg->token = copy_string(cli_as_str(&parser, "token", ""));
        cfg->base_url = copy_string(cli_as_str(&parser, "base-url", "https://api.telegram.org"));
        cfg->cid = cli_as_ll(&parser, "cid", 0);
        cfg->channel_cid = cli_as_ll(&parser, "channel", 0);
        const Value *no_wizard = cli_get(&parser, "no-wizard");
        cfg->no_wizard = no_wizard && no_wizard->as.i != 0;
        cfg->prefs.token = copy_string(cfg->token);
        cfg->prefs.base_url = copy_string(cfg->base_url);
        if (cfg->cid) cfg->prefs.cid = strnewf("%lld", cfg->cid);
        if (cfg->channel_cid) cfg->prefs.channel_cid = strnewf("%lld", cfg->channel_cid);
    }
    if (cfg->mode == AGENT_MODE_DAEMON && !load_ini(cfg))
    {
        cli_free(&parser);
        cfg_clear(cfg);
        return false;
    }
    if (cfg->mode == AGENT_MODE_DAEMON && (!cfg->token || !cfg->token[0] || !cfg->cid))
    {
        cli_free(&parser);
        cfg_clear(cfg);
        return false;
    }
    cli_free(&parser);
    return true;
}

void cfg_clear(agent_cfg_t *cfg)
{
    if (!cfg) return;
    free(cfg->homedir);
    free(cfg->token);
    free(cfg->base_url);
    free(cfg->prefs.homedir);
    free(cfg->prefs.token);
    free(cfg->prefs.base_url);
    free(cfg->prefs.cid);
    free(cfg->prefs.channel_cid);
    memset(cfg, 0, sizeof(*cfg));
}
