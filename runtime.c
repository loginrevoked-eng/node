#include "runtime.h"
#include "log/log.h"

static HANDLE g_stop_event = NULL;
static bool g_handler_registered = false;

static BOOL WINAPI runtime_ctrl_handler(DWORD ctrl_type)
{
    switch (ctrl_type)
    {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            LOG_INFO("Windows requested that the process stop.");
            runtime_request_stop();
            return TRUE;
        default:
            return FALSE;
    }
}

bool runtime_init(void)
{
    if (g_stop_event)
    {
        LOG_DEBUG("The shutdown signal is already initialized.");
        return true;
    }

    LOG_TRACE("Preparing the process shutdown signal.");
    g_stop_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    if (!g_stop_event)
    {
        LOG_ERROR("Failed to create stop event (err=%lu)", GetLastError());
        return false;
    }

    if (!SetConsoleCtrlHandler(runtime_ctrl_handler, TRUE))
    {
        LOG_ERROR("Failed to register console ctrl handler (err=%lu)", GetLastError());
        CloseHandle(g_stop_event);
        g_stop_event = NULL;
        return false;
    }

    g_handler_registered = true;
    LOG_INFO("The process is ready to handle shutdown requests.");
    return true;
}

void runtime_shutdown(void)
{
    LOG_TRACE("Releasing the process shutdown handler and signal.");
    if (g_handler_registered)
    {
        SetConsoleCtrlHandler(runtime_ctrl_handler, FALSE);
        g_handler_registered = false;
    }

    if (g_stop_event)
    {
        CloseHandle(g_stop_event);
        g_stop_event = NULL;
    }
    LOG_DEBUG("The process shutdown resources have been released.");
}

HANDLE runtime_get_stop_handle(void)
{
    return g_stop_event;
}

void runtime_request_stop(void)
{
    if (g_stop_event)
    {
        LOG_DEBUG("Signaling the daemon to stop.");
        SetEvent(g_stop_event);
    }
}
