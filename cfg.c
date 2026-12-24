#include "cfg.h"
#include "utils.h"

#include <ctype.h>
#include <direct.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void cfg_panic(const char *msg)
{
    LOG_ERROR("%s", msg);
    fprintf(stderr, "Fatal: %s\n", msg);
    exit(1);
}

static log_level_t parse_log_level(const char *val, log_level_t fallback)
{
    if (!val || val[0] == '\0')
    {
        return fallback;
    }

    if (isdigit((unsigned char)val[0]))
    {
        return (log_level_t)atoi(val);
    }

    if (_stricmp(val, "trace") == 0)
    {
        return LOG_LEVEL_TRACE;
    }
    if (_stricmp(val, "debug") == 0)
    {
        return LOG_LEVEL_DEBUG;
    }
    if (_stricmp(val, "info") == 0)
    {
        return LOG_LEVEL_INFO;
    }
    if (_stricmp(val, "warn") == 0 || _stricmp(val, "warning") == 0)
    {
        return LOG_LEVEL_WARN;
    }
    if (_stricmp(val, "error") == 0)
    {
        return LOG_LEVEL_ERROR;
    }

    return fallback;
}

static char *resolve_homedir(const char *home_arg, const char *prog)
{
    if (home_arg && home_arg[0] != '\0')
    {
        LOG_DEBUG("Using the home directory supplied on the command line.");
        return _strdup(home_arg);
    }

    if (prog && prog[0] != '\0')
    {
        const char *slash1 = strrchr(prog, '\\');
        const char *slash2 = strrchr(prog, '/');
        const char *base = slash1 > slash2 ? slash1 + 1 : (slash2 ? slash2 + 1 : prog);

        size_t len = strlen(base);
        if (len > 4 && _stricmp(base + len - 4, ".exe") == 0)
        {
            len -= 4;
        }

        if (len > 0)
        {
            char *env_name = (char *)malloc(len + 6);
            if (env_name)
            {
                for (size_t i = 0; i < len; i++)
                {
                    unsigned char ch = (unsigned char)base[i];
                    env_name[i] = isalnum(ch) ? (char)toupper(ch) : '_';
                }
                memcpy(env_name + len, "_HOME", 6);

                const char *env_val = getenv(env_name);
                free(env_name);

                if (env_val && env_val[0] != '\0')
                {
                    LOG_DEBUG("Using the home directory from the application environment setting.");
                    return _strdup(env_val);
                }
            }
        }
    }

    LOG_DEBUG("No home directory was supplied; using the current working directory.");
    return _getcwd(NULL, 0);
}

static bool load_ini_file(const char *path, agent_cfg_t *cfg, bool cli_set_level)
{
    LOG_TRACE("Looking for the application's settings file.");

    FILE *fp = fopen(path, "rb");
    if (!fp)
    {
        LOG_DEBUG("The settings file could not be opened (system error %d).", errno);
        return false;
    }

    LOG_TRACE("Reading the application's saved settings.");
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

        if (strcmp(key, "homedir") == 0 && (!cfg->homedir || cfg->homedir[0] == '\0'))
        {
            free(cfg->homedir);
            cfg->homedir = _strdup(val);
        }
        else if (strcmp(key, "token") == 0 && (!cfg->token || cfg->token[0] == '\0'))
        {
            free(cfg->token);
            cfg->token = _strdup(val);
        }
        else if (strcmp(key, "base_url") == 0 && (!cfg->base_url || cfg->base_url[0] == '\0'))
        {
            free(cfg->base_url);
            cfg->base_url = _strdup(val);
        }
        else if (strcmp(key, "cid") == 0 && cfg->cid == 0)
        {
            cfg->cid = _strtoi64(val, NULL, 10);
        }
        else if (strcmp(key, "channel_cid") == 0 && cfg->channel_cid == 0)
        {
            cfg->channel_cid = _strtoi64(val, NULL, 10);
        }
        else if (strcmp(key, "level") == 0 && !cli_set_level)
        {
            cfg->level = parse_log_level(val, cfg->level);
        }
        else if (strcmp(key, "autorun") == 0)
        {
            cfg->autorun = (atoi(val) != 0);
        }
        else if (strcmp(key, "autorun_scope") == 0)
        {
            cfg->autorun_scope = (autorun_scope_t)atoi(val);
        }
    }

    fclose(fp);
    LOG_INFO("The application's saved settings were loaded.");
    return true;
}

const char *cfg_mode_name(agent_mode_t mode)
{
    switch (mode)
    {
        case AGENT_MODE_DAEMON:
            return "daemon";
        case AGENT_MODE_UNINSTALL:
            return "uninstall";
        case AGENT_MODE_SETUP:
        default:
            return "setup";
    }
}

void cfg_clear(agent_cfg_t *cfg)
{
    if (!cfg)
    {
        return;
    }

    LOG_TRACE("Releasing memory used by the application settings.");
    free(cfg->homedir);
    free(cfg->token);
    free(cfg->base_url);
    memset(cfg, 0, sizeof(*cfg));
}

static void clear_cli_values(Value *values[], size_t count)
{
    for (size_t i = 0; i < count; i++)
    {
        Value_Clear(values[i]);
    }
}

typedef struct
{
    agent_mode_t mode;
    bool no_wizard;
    bool cli_set_level;
    log_level_t level;
    char *homedir;
    char *token;
    char *base_url;
    long long cid;
    long long channel_cid;
} cmdline_opts_t;

static void parse_cmdline(cmdline_opts_t *out, const char *prog, const char *desc, cli_version_t version, int argc, char **argv)
{
    LOG_TRACE("Reading command-line settings.");
    memset(out, 0, sizeof(*out));
    out->mode = AGENT_MODE_SETUP;
    out->level = LOG_LEVEL_INFO;

    Value opt_daemon = {0};
    Value opt_uninstall = {0};
    Value opt_no_wizard = {0};
    Value opt_home = {0};
    Value opt_token = {0};
    Value opt_cid = {0};
    Value opt_channel = {0};
    Value opt_base_url = {0};
    Value opt_level = {0};
    Value *cli_values[] = {
        &opt_daemon, &opt_uninstall, &opt_no_wizard, &opt_home, &opt_token,
        &opt_cid, &opt_channel, &opt_base_url, &opt_level
    };

    cli_parser_t parser = {0};
    const Value empty_string = { .type = VAL_STR, .as.str = "" };
    const Value false_flag = { .type = VAL_NONE, .as.i = 0 };
    cli_add(&parser, 'd', "daemon", "Run in background daemon mode", VAL_NONE, false_flag, &opt_daemon);
    cli_add(&parser, 'u', "uninstall", "Uninstall agent and remove startup entries", VAL_NONE, false_flag, &opt_uninstall);
    cli_add(&parser, 0, "no-wizard", "Skip setup wizard and run headless setup", VAL_NONE, false_flag, &opt_no_wizard);
    cli_add(&parser, 'H', "home", "Agent home directory path", VAL_STR, empty_string, &opt_home);
    cli_add(&parser, 't', "token", "Telegram bot token", VAL_STR, empty_string, &opt_token);
    cli_add(&parser, 'c', "cid", "Admin Telegram chat ID", VAL_LL, Value_FromLL(0), &opt_cid);
    cli_add(&parser, 'a', "channel", "Announcement channel chat ID", VAL_LL, Value_FromLL(0), &opt_channel);
    cli_add(&parser, 'r', "base-url", "Bot API base URL (defaults to api.telegram.org)", VAL_STR, empty_string, &opt_base_url);
    cli_add(&parser, 'l', "level", "Log level (trace, debug, info, warn, error)", VAL_STR, empty_string, &opt_level);

    if (!cli_parse(&parser, prog, desc, version, argc, argv))
    {
        clear_cli_values(cli_values, sizeof(cli_values) / sizeof(cli_values[0]));
        cfg_panic("Invalid command-line arguments");
    }

    bool daemon = opt_daemon.as.i != 0;
    bool uninstall = opt_uninstall.as.i != 0;

    if (daemon && uninstall)
    {
        clear_cli_values(cli_values, sizeof(cli_values) / sizeof(cli_values[0]));
        cfg_panic("Cannot combine --daemon and --uninstall");
    }

    if (uninstall)
    {
        out->mode = AGENT_MODE_UNINSTALL;
    }
    else if (daemon)
    {
        out->mode = AGENT_MODE_DAEMON;
    }

    out->no_wizard = opt_no_wizard.as.i != 0;
    out->cid = Value_AsLL(&opt_cid, 0);
    out->channel_cid = Value_AsLL(&opt_channel, 0);

    const char *level_arg = Value_AsStr(&opt_level, "");
    if (level_arg[0] != '\0')
    {
        out->cli_set_level = true;
        out->level = parse_log_level(level_arg, LOG_LEVEL_INFO);
    }

    const char *home_arg = Value_AsStr(&opt_home, "");
    out->homedir = resolve_homedir(home_arg, prog);
    if (!out->homedir)
    {
        clear_cli_values(cli_values, sizeof(cli_values) / sizeof(cli_values[0]));
        cfg_panic("Failed to resolve home directory");
    }

    const char *token_arg = Value_AsStr(&opt_token, "");
    if (token_arg[0] != '\0')
    {
        out->token = _strdup(token_arg);
    }

    const char *base_url_arg = Value_AsStr(&opt_base_url, "");
    if (base_url_arg[0] != '\0')
    {
        out->base_url = _strdup(base_url_arg);
    }

    clear_cli_values(cli_values, sizeof(cli_values) / sizeof(cli_values[0]));
    LOG_DEBUG("Command-line settings have been collected.");
}

bool parse_cfg(agent_cfg_t *cfg, const char *prog, const char *desc, cli_version_t version, int argc, char **argv, const char *ini_name)
{
    if (!cfg)
    {
        cfg_panic("NULL cfg passed to parse_cfg");
    }

    cmdline_opts_t cmd = {0};
    parse_cmdline(&cmd, prog, desc, version, argc, argv);
    LOG_INFO("Preparing settings for %s mode.", cfg_mode_name(cmd.mode));

    memset(cfg, 0, sizeof(*cfg));
    cfg->mode = cmd.mode;
    cfg->level = cmd.level;
    cfg->homedir = cmd.homedir;

    const char *fname = (ini_name && ini_name[0] != '\0') ? ini_name : "config.ini";
    char *ini_path = strnewf("%s\\%s", cfg->homedir, fname);
    if (!ini_path)
    {
        free(cmd.token);
        free(cmd.base_url);
        cfg_clear(cfg);
        cfg_panic("Failed to allocate INI path");
    }

    if (cfg->mode == AGENT_MODE_DAEMON || cfg->mode == AGENT_MODE_UNINSTALL)
    {
        free(cmd.token);
        free(cmd.base_url);

        bool loaded = load_ini_file(ini_path, cfg, cmd.cli_set_level);
        free(ini_path);

        if (!loaded)
        {
            cfg_clear(cfg);
            cfg_panic("INI configuration file not found");
        }

        return true;
    }

    /* Setup mode: keep CLI options and continue when the INI file is not present yet. */
    cfg->no_wizard = cmd.no_wizard;
    cfg->token = cmd.token;
    cfg->base_url = cmd.base_url;
    cfg->cid = cmd.cid;
    cfg->channel_cid = cmd.channel_cid;

    if (!cfg->token || cfg->cid == 0)
    {
        LOG_DEBUG("Some setup values were not supplied on the command line; checking the saved settings.");
    }

    bool loaded = load_ini_file(ini_path, cfg, cmd.cli_set_level);
    free(ini_path);

    if (!loaded)
    {
        LOG_WARN("The settings file '%s' was not found; continuing with the available setup values.", fname);
        return true;
    }

    return true;
}
