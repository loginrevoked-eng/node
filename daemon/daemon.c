#include "daemon.h"
#include "../common/log.h"
#include "bot.h"
#include "fil.h"
#include "filters.h"
#include "subp.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define DAEMON_CMD_TIMEOUT_MS 15000
#define DAEMON_REPLY_MAX 4096

static const char *skip_ws(const char *s)
{
    return s + strspn(s, " \t\r\n");
}

static bool daemon_register_filters(void)
{
    fil_clear();

    return fil_register("node_id:", filter_node_id, NULL) &&
           fil_register("username:", filter_username, NULL) &&
           fil_register("machineguid:", filter_machineguid, NULL) &&
           fil_register("machineram:", filter_machineram, NULL) &&
           fil_register("machinestorage:", filter_machinestorage, NULL) &&
           fil_register("machineprocessor:", filter_machineprocessor, NULL) &&
           fil_register("machinedomain:", filter_machinedomain, NULL) &&
           fil_register("machineethadap:", filter_machineethadap, NULL);
}

static const char *parse_cmd(const char *text)
{
    if (!text)
    {
        return NULL;
    }

    const char *cmd = skip_ws(text);
    if (!fil_apply(&cmd) || *cmd == '\0')
    {
        return NULL;
    }

    return cmd;
}

static void fmt_result(char *buf, size_t buf_size, const char *node_id, const subp_t *proc, bool ok)
{
    const char *out = (proc->output && proc->output_len > 0) ? proc->output : "(no output)";

    if (!ok || proc->status != SUBP_OK)
    {
        snprintf(buf, buf_size, "node_id: %s\nstatus=%d exit=%lu err=%lu\n%.3800s",
                 node_id, (int)proc->status, proc->exit_code, proc->win32_error, out);
    }
    else
    {
        snprintf(buf, buf_size, "node_id: %s\n%.3950s", node_id, out);
    }
}

static void daemon_exec(tg_bot_t *bot, long long channel_cid, const char *text)
{
    const char *cmd = parse_cmd(text);
    if (!cmd)
    {
        return;
    }

    LOG_INFO("Received command request.");

    subp_t proc = {0};
    bool ok = subp_launch_with_shell(&proc, cmd, DAEMON_CMD_TIMEOUT_MS);
    LOG_DEBUG("Command finished with status %d and exit code %lu.", (int)proc.status, proc.exit_code);

    char reply[DAEMON_REPLY_MAX];
    fmt_result(reply, sizeof(reply), tg_bot_node_id(), &proc, ok);

    if (!tg_bot_send_message(bot, channel_cid, reply))
    {
        LOG_WARN("Command finished, but response could not be sent to channel %lld.", channel_cid);
    }

    subp_clear(&proc);
}

static void daemon_loop(tg_bot_t *bot, HANDLE stop_event, long long admin_cid, long long channel_cid)
{
    tg_message_t msg;

    LOG_INFO("Daemon message loop started.");
    while (WaitForSingleObject(stop_event, 0) != WAIT_OBJECT_0)
    {
        LOG_TRACE("Waiting for next administrator message.");
        if (!tg_bot_wait_for_user(bot, admin_cid, &msg))
        {
            continue;
        }
        if (channel_cid == 0)
        {
            LOG_WARN("Command received, but no response channel is configured.");
            continue;
        }
        daemon_exec(bot, channel_cid, msg.text);
    }
    LOG_INFO("Stop request received; daemon message loop ending.");
}

int daemon_run(const agent_cfg_t *cfg, HANDLE stop_event)
{
    if (!cfg || !cfg->token || cfg->token[0] == '\0' || cfg->cid == 0 || !stop_event)
    {
        LOG_ERROR("Incomplete config or null stop_event.");
        return 1;
    }

    LOG_INFO("Starting daemon for administrator chat %lld.", cfg->cid);
    if (cfg->homedir && cfg->homedir[0] != '\0')
    {
        SetEnvironmentVariableA("USERPROFILE", cfg->homedir);
    }

    tg_bot_t bot = {0};
    if (!tg_bot_init(&bot, cfg->token, cfg->base_url, stop_event))
    {
        LOG_ERROR("Failed to initialize Telegram bot.");
        return 1;
    }

    if (!tg_bot_test_connection(&bot))
    {
        LOG_ERROR("Bot connection test failed.");
        tg_bot_destroy(&bot);
        return 1;
    }

    if (!daemon_register_filters())
    {
        LOG_ERROR("Failed to register daemon filters.");
        tg_bot_destroy(&bot);
        return 1;
    }

    daemon_loop(&bot, stop_event, cfg->cid, cfg->channel_cid);

    fil_clear();
    tg_bot_destroy(&bot);
    LOG_INFO("Daemon stopped cleanly.");
    return 0;
}
