#include "daemon.h"
#include "bot.h"
#include "log/log.h"
#include "subp.h"
#include <stdio.h>
#include <string.h>

#define DAEMON_CMD_TIMEOUT_MS 15000
#define DAEMON_REPLY_MAX 4096

static bool daemon_accept(tg_bot_t *bot, long long admin_cid, tg_message_t *out_msg)
{
    LOG_TRACE("Waiting for the next administrator message.");
    return tg_bot_wait_for_user(bot, admin_cid, out_msg);
}

static bool filter_cmd(const char *input, const char *node_id, const char **command)
{
    if (!input || !node_id || !command)
    {
        return false;
    }

    *command = input;
    static const char prefix[] = "node_id:";
    if (strncmp(input, prefix, sizeof(prefix) - 1) != 0)
    {
        return true;
    }

    const char *target = input + sizeof(prefix) - 1;
    while (*target == ' ' || *target == '\t')
    {
        ++target;
    }
    const char *target_end = target;
    while (*target_end && *target_end != ' ' && *target_end != '\t' && *target_end != '\r' && *target_end != '\n')
    {
        ++target_end;
    }

    size_t target_len = (size_t)(target_end - target);
    if (target_len == 0 || strlen(node_id) != target_len || strncmp(target, node_id, target_len) != 0)
    {
        LOG_DEBUG("The command targets a different node and was skipped.");
        return false;
    }

    while (*target_end == ' ' || *target_end == '\t' || *target_end == '\r' || *target_end == '\n')
    {
        ++target_end;
    }
    *command = target_end;
    return true;
}

static void fmt_response(char *buf, size_t buf_size, const char *node_id, subp_t *proc, bool ok)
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

static void daemon_send_result(tg_bot_t *bot, long long channel_cid, subp_t *proc, bool ok)
{
    LOG_DEBUG("Preparing the command response for channel %lld.", channel_cid);
    char buf[DAEMON_REPLY_MAX];
    fmt_response(buf, sizeof(buf), tg_bot_node_id(), proc, ok);

    if (!tg_bot_send_message(bot, channel_cid, buf))
    {
        LOG_WARN("The command finished, but its response could not be sent to channel %lld.", channel_cid);
    }
}

static void daemon_do(tg_bot_t *bot, long long channel_cid, const tg_message_t *msg)
{
    const char *cmd = msg->text;

    if (strncmp(cmd, "/exec ", 6) == 0)
    {
        cmd += 6;
    }

    if (!filter_cmd(cmd, tg_bot_node_id(), &cmd))
    {
        return;
    }
    if (strncmp(cmd, "/exec ", 6) == 0)
    {
        cmd += 6;
    }

    if (strncmp(cmd, "/upload ", 8) == 0)
    {
        LOG_INFO("Received a file upload request.");
        bool ok = tg_bot_upload_file(bot, channel_cid, cmd + 8);
        tg_bot_send_message(bot, channel_cid, ok ? "uploaded" : "upload failed");
        return;
    }

    LOG_INFO("Received a command request.");
    subp_t proc = {0};
    LOG_DEBUG("Starting the requested command with a 15 second timeout.");
    bool ok = subp_launch_with_shell(&proc, cmd, DAEMON_CMD_TIMEOUT_MS);
    LOG_DEBUG("Command processing finished with status %d and exit code %lu.", (int)proc.status, proc.exit_code);
    daemon_send_result(bot, channel_cid, &proc, ok);
    subp_clear(&proc);
}

static void daemon_loop(tg_bot_t *bot, HANDLE stop_event, long long admin_cid, long long channel_cid)
{
    tg_message_t msg;

    LOG_INFO("The daemon message loop has started.");
    while (WaitForSingleObject(stop_event, 0) != WAIT_OBJECT_0)
    {
        if (!daemon_accept(bot, admin_cid, &msg))
        {
            continue;
        }
        if (channel_cid == 0)
        {
            LOG_WARN("A command was received, but no response channel is configured.");
            continue;
        }
        daemon_do(bot, channel_cid, &msg);
    }
    LOG_INFO("A stop request was received; the daemon message loop is ending.");
}

int daemon_run(const agent_cfg_t *cfg, HANDLE stop_event)
{
    if (!cfg || !cfg->token || cfg->token[0] == '\0' || cfg->cid == 0 || !stop_event)
    {
        LOG_ERROR("Incomplete config or null stop_event");
        return 1;
    }

    LOG_INFO("Starting the daemon for administrator chat %lld.", cfg->cid);
    if (cfg->homedir && cfg->homedir[0] != '\0')
    {
        SetEnvironmentVariableA("USERPROFILE", cfg->homedir);
    }

    tg_bot_t bot = {0};
    if (!tg_bot_init(&bot, cfg->token, cfg->base_url, stop_event))
    {
        LOG_ERROR("Failed to initialize Telegram bot");
        return 1;
    }

    if (!tg_bot_test_connection(&bot))
    {
        LOG_ERROR("Bot connection test failed");
        tg_bot_destroy(&bot);
        return 1;
    }

    daemon_loop(&bot, stop_event, cfg->cid, cfg->channel_cid);

    tg_bot_destroy(&bot);
    LOG_INFO("The daemon stopped cleanly.");
    return 0;
}
