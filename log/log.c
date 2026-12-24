#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "log.h"

#define LOG_MAX_SINKS 16

static log_level_t g_min_level = LOG_LEVEL_INFO;
static log_sink_t g_sinks[LOG_MAX_SINKS];
static size_t g_sink_count = 0;

typedef struct file_sink_ud_t
{
    char *path;
    FILE *fp;
    CRITICAL_SECTION cs;
} file_sink_ud_t;

typedef struct console_sink_ud_t
{
    CRITICAL_SECTION cs;
} console_sink_ud_t;

static const char *LevelToStr(log_level_t level)
{
    switch (level)
    {
        case LOG_LEVEL_TRACE:
            return "TRACE";

        case LOG_LEVEL_DEBUG:
            return "DEBUG";

        case LOG_LEVEL_INFO:
            return "INFO";

        case LOG_LEVEL_WARN:
            return "WARN";

        case LOG_LEVEL_ERROR:
            return "ERROR";

        case LOG_LEVEL_RAW:
            return "RAW";

        default:
            return "UNKNOWN";
    }
}

static bool ConsoleSinkInit(log_sink_t *sink)
{
    console_sink_ud_t *ctx = (console_sink_ud_t *)calloc(1, sizeof(console_sink_ud_t));
    if (!ctx)
    {
        return false;
    }
    InitializeCriticalSection(&ctx->cs);
    sink->ud = ctx;
    return true;
}

static void ConsoleSinkLock(log_sink_t *sink, bool lock)
{
    console_sink_ud_t *ctx = (console_sink_ud_t *)sink->ud;
    if (!ctx)
    {
        return;
    }
    if (lock)
    {
        EnterCriticalSection(&ctx->cs);
    }
    else
    {
        LeaveCriticalSection(&ctx->cs);
    }
}

static void ConsoleSinkWrite(log_sink_t *sink, const log_event_t *event)
{
    (void)sink;
    FILE *out = (event->level == LOG_LEVEL_WARN || event->level == LOG_LEVEL_ERROR) ? stderr : stdout;
    if (!out)
    {
        return;
    }

    if (event->level == LOG_LEVEL_RAW)
    {
        fprintf(out, "%s", event->message);
    }
    else
    {
        fprintf(out, "[%s] [%s] %s:%d: %s\n",
                event->timestamp, event->level_str, event->file, event->line, event->message);
    }
}

static void ConsoleSinkFlush(log_sink_t *sink)
{
    (void)sink;
    fflush(stdout);
    fflush(stderr);
}

static void ConsoleSinkClose(log_sink_t *sink)
{
    console_sink_ud_t *ctx = (console_sink_ud_t *)sink->ud;
    if (!ctx)
    {
        return;
    }
    DeleteCriticalSection(&ctx->cs);
    free(ctx);
    sink->ud = NULL;
}

log_sink_t log_console_sink(log_level_t min_level)
{
    log_sink_t sink;
    memset(&sink, 0, sizeof(sink));
    sink.min_level = min_level;
    sink.on_init = ConsoleSinkInit;
    sink.on_write = ConsoleSinkWrite;
    sink.on_flush = ConsoleSinkFlush;
    sink.on_close = ConsoleSinkClose;
    sink.lock = ConsoleSinkLock;
    return sink;
}

static bool FileSinkInit(log_sink_t *sink)
{
    file_sink_ud_t *ctx = (file_sink_ud_t *)sink->ud;
    if (!ctx || !ctx->path || ctx->path[0] == '\0')
    {
        return false;
    }

    ctx->fp = fopen(ctx->path, "a");
    if (!ctx->fp)
    {
        free(ctx->path);
        free(ctx);
        sink->ud = NULL;
        return false;
    }

    InitializeCriticalSection(&ctx->cs);
    return true;
}

static void FileSinkLock(log_sink_t *sink, bool lock)
{
    file_sink_ud_t *ctx = (file_sink_ud_t *)sink->ud;
    if (!ctx)
    {
        return;
    }
    if (lock)
    {
        EnterCriticalSection(&ctx->cs);
    }
    else
    {
        LeaveCriticalSection(&ctx->cs);
    }
}

static void FileSinkWrite(log_sink_t *sink, const log_event_t *event)
{
    file_sink_ud_t *ctx = (file_sink_ud_t *)sink->ud;
    if (!ctx || !ctx->fp)
    {
        return;
    }

    if (event->level == LOG_LEVEL_RAW)
    {
        fprintf(ctx->fp, "%s", event->message);
    }
    else
    {
        fprintf(ctx->fp, "[%s] [%s] %s:%d: %s\n",
                event->timestamp, event->level_str, event->file, event->line, event->message);
    }
}

static void FileSinkFlush(log_sink_t *sink)
{
    file_sink_ud_t *ctx = (file_sink_ud_t *)sink->ud;
    if (ctx && ctx->fp)
    {
        fflush(ctx->fp);
    }
}

static void FileSinkClose(log_sink_t *sink)
{
    file_sink_ud_t *ctx = (file_sink_ud_t *)sink->ud;
    if (!ctx)
    {
        return;
    }
    if (ctx->fp)
    {
        fflush(ctx->fp);
        fclose(ctx->fp);
    }
    DeleteCriticalSection(&ctx->cs);
    free(ctx->path);
    free(ctx);
    sink->ud = NULL;
}

log_sink_t log_file_sink(const char *file_path, log_level_t min_level)
{
    log_sink_t sink;
    memset(&sink, 0, sizeof(sink));
    sink.min_level = min_level;
    sink.on_init = FileSinkInit;
    sink.on_write = FileSinkWrite;
    sink.on_flush = FileSinkFlush;
    sink.on_close = FileSinkClose;
    sink.lock = FileSinkLock;

    if (file_path && file_path[0] != '\0')
    {
        file_sink_ud_t *ctx = (file_sink_ud_t *)calloc(1, sizeof(file_sink_ud_t));
        if (ctx)
        {
            ctx->path = _strdup(file_path);
            sink.ud = ctx;
        }
    }

    return sink;
}

void log_init(log_level_t min_level)
{
    log_close();
    g_min_level = min_level;
}

void log_set_level(log_level_t min_level)
{
    g_min_level = min_level;
}

bool log_add_sink(log_sink_t sink)
{
    if (!sink.on_write || g_sink_count >= LOG_MAX_SINKS)
    {
        if (sink.on_close)
        {
            sink.on_close(&sink);
        }
        return false;
    }

    if (sink.on_init && !sink.on_init(&sink))
    {
        return false;
    }

    g_sinks[g_sink_count++] = sink;
    return true;
}

bool log_remove_sink(log_sink_write_fn on_write, void *ud)
{
    if (!on_write)
    {
        return false;
    }

    for (size_t i = 0; i < g_sink_count; i++)
    {
        if (g_sinks[i].on_write == on_write && g_sinks[i].ud == ud)
        {
            if (g_sinks[i].lock)
            {
                g_sinks[i].lock(&g_sinks[i], true);
            }
            if (g_sinks[i].on_flush)
            {
                g_sinks[i].on_flush(&g_sinks[i]);
            }
            if (g_sinks[i].lock)
            {
                g_sinks[i].lock(&g_sinks[i], false);
            }
            if (g_sinks[i].on_close)
            {
                g_sinks[i].on_close(&g_sinks[i]);
            }

            for (size_t j = i; j + 1 < g_sink_count; j++)
            {
                g_sinks[j] = g_sinks[j + 1];
            }
            g_sink_count--;
            memset(&g_sinks[g_sink_count], 0, sizeof(g_sinks[g_sink_count]));
            return true;
        }
    }

    return false;
}

void log_flush(void)
{
    for (size_t i = 0; i < g_sink_count; i++)
    {
        log_sink_t *s = &g_sinks[i];
        if (s->lock)
        {
            s->lock(s, true);
        }
        if (s->on_flush)
        {
            s->on_flush(s);
        }
        if (s->lock)
        {
            s->lock(s, false);
        }
    }
}

void log_msg(log_level_t level, const char *file, int line, const char *fmt, ...)
{
    if (level != LOG_LEVEL_RAW && level < g_min_level)
    {
        return;
    }

    if (g_sink_count == 0)
    {
        return;
    }

    time_t now = time(NULL);
    struct tm tm_info;
#ifdef _WIN32
    localtime_s(&tm_info, &now);
#else
    localtime_r(&now, &tm_info);
#endif

    char time_buf[32];
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_info);

    const char *lvl_str = LevelToStr(level);

    va_list args;
    va_start(args, fmt);
    int needed = vsnprintf(NULL, 0, fmt, args);
    va_end(args);

    if (needed < 0)
    {
        return;
    }

    char stack_buf[512];
    char *msg_buf = stack_buf;
    if ((size_t)needed + 1 > sizeof(stack_buf))
    {
        msg_buf = (char *)malloc((size_t)needed + 1);
        if (!msg_buf)
        {
            return;
        }
    }

    va_start(args, fmt);
    vsnprintf(msg_buf, (size_t)needed + 1, fmt, args);
    va_end(args);

    for (size_t i = 0; i < g_sink_count; i++)
    {
        log_sink_t *s = &g_sinks[i];
        if (level == LOG_LEVEL_RAW || level >= s->min_level)
        {
            log_event_t ev;
            ev.level = level;
            ev.level_str = lvl_str;
            ev.timestamp = time_buf;
            ev.file = file;
            ev.line = line;
            ev.message = msg_buf;
            ev.ud = s->ud;

            if (s->lock)
            {
                s->lock(s, true);
            }
            s->on_write(s, &ev);
            if (s->on_flush && level >= LOG_LEVEL_WARN)
            {
                s->on_flush(s);
            }
            if (s->lock)
            {
                s->lock(s, false);
            }
        }
    }

    if (msg_buf != stack_buf)
    {
        free(msg_buf);
    }
}

void log_close(void)
{
    for (size_t i = 0; i < g_sink_count; i++)
    {
        log_sink_t *s = &g_sinks[i];
        if (s->lock)
        {
            s->lock(s, true);
        }
        if (s->on_flush)
        {
            s->on_flush(s);
        }
        if (s->lock)
        {
            s->lock(s, false);
        }
        if (s->on_close)
        {
            s->on_close(s);
        }
    }
    memset(g_sinks, 0, sizeof(g_sinks));
    g_sink_count = 0;
}
