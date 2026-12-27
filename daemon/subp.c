#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/log.h"
#include "subp.h"

static void subp_set_error(subp_t *subp, DWORD err)
{
    subp->win32_error = err;
    subp->status = SUBP_ERROR;
}

static bool subp_utf8_to_wide(const char *utf8, wchar_t **out_wide)
{
    int len;
    wchar_t *buf;

    if (!utf8 || !out_wide)
    {
        return false;
    }

    len = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    if (len <= 0)
    {
        return false;
    }

    buf = (wchar_t *)malloc((size_t)len * sizeof(wchar_t));
    if (!buf)
    {
        SetLastError(ERROR_OUTOFMEMORY);
        return false;
    }

    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, len) <= 0)
    {
        free(buf);
        return false;
    }

    *out_wide = buf;
    return true;
}

static HANDLE subp_create_job(bool kill_on_close)
{
    HANDLE job;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli;

    job = CreateJobObjectW(NULL, NULL);
    if (!job)
    {
        return NULL;
    }

    if (kill_on_close)
    {
        ZeroMemory(&jeli, sizeof(jeli));
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli)))
        {
            CloseHandle(job);
            return NULL;
        }
    }

    return job;
}

static bool subp_launch_internal(subp_t *subp, const wchar_t *app_name, wchar_t *cmd_line, uint32_t timeout_ms)
{
    SECURITY_ATTRIBUTES sa;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    HANDLE read_pipe = NULL;
    HANDLE write_pipe = NULL;
    HANDLE job = NULL;
    char *buf = NULL;
    size_t cap = 4096;
    size_t len = 0;
    DWORD bytes_read;
    DWORD wait_res;
    DWORD exit_code = 0;
    bool ok = false;

    ZeroMemory(&sa, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0))
    {
        subp_set_error(subp, GetLastError());
        return false;
    }

    if (!SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0))
    {
        subp_set_error(subp, GetLastError());
        CloseHandle(read_pipe);
        CloseHandle(write_pipe);
        return false;
    }

    job = subp_create_job(true);
    if (!job)
    {
        subp_set_error(subp, GetLastError());
        CloseHandle(read_pipe);
        CloseHandle(write_pipe);
        return false;
    }

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;

    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessW(
            app_name,
            cmd_line,
            NULL,
            NULL,
            TRUE,
            CREATE_NO_WINDOW | CREATE_SUSPENDED,
            NULL,
            NULL,
            &si,
            &pi))
    {
        subp_set_error(subp, GetLastError());
        CloseHandle(job);
        CloseHandle(read_pipe);
        CloseHandle(write_pipe);
        return false;
    }

    /* Close parent's write end so ReadFile returns EOF once child exits */
    CloseHandle(write_pipe);
    write_pipe = NULL;

    if (!AssignProcessToJobObject(job, pi.hProcess))
    {
        subp_set_error(subp, GetLastError());
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(job);
        CloseHandle(read_pipe);
        return false;
    }

    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    pi.hThread = NULL;

    buf = (char *)malloc(cap);
    if (!buf)
    {
        subp_set_error(subp, ERROR_OUTOFMEMORY);
        TerminateJobObject(job, 1);
        CloseHandle(pi.hProcess);
        CloseHandle(job);
        CloseHandle(read_pipe);
        return false;
    }
    buf[0] = '\0';

    /* Drain pipe while waiting; prevents deadlock if output exceeds pipe buffer */
    for (;;)
    {
        DWORD avail = 0;

        if (PeekNamedPipe(read_pipe, NULL, 0, NULL, &avail, NULL))
        {
            if (avail > 0)
            {
                if (len + avail + 1 > cap)
                {
                    size_t new_cap = cap * 2;
                    char *new_buf;

                    while (new_cap < len + avail + 1)
                    {
                        new_cap *= 2;
                    }

                    new_buf = (char *)realloc(buf, new_cap);
                    if (!new_buf)
                    {
                        subp_set_error(subp, ERROR_OUTOFMEMORY);
                        free(buf);
                        TerminateJobObject(job, 1);
                        CloseHandle(pi.hProcess);
                        CloseHandle(job);
                        CloseHandle(read_pipe);
                        return false;
                    }
                    buf = new_buf;
                    cap = new_cap;
                }

                if (ReadFile(read_pipe, buf + len, avail, &bytes_read, NULL) && bytes_read > 0)
                {
                    len += bytes_read;
                    buf[len] = '\0';
                }
                continue;
            }
        }
        else
        {
            /* Broken pipe means all write handles are closed */
            break;
        }

        wait_res = WaitForSingleObject(pi.hProcess, (timeout_ms == 0) ? 0 : 10);
        if (wait_res == WAIT_OBJECT_0)
        {
            /* Drain any remaining bytes after process exit */
            while (ReadFile(read_pipe, buf + len, (DWORD)(cap - len - 1), &bytes_read, NULL) && bytes_read > 0)
            {
                len += bytes_read;
                buf[len] = '\0';

                if (cap - len <= 1)
                {
                    size_t new_cap = cap * 2;
                    char *new_buf = (char *)realloc(buf, new_cap);
                    if (!new_buf)
                    {
                        break;
                    }
                    buf = new_buf;
                    cap = new_cap;
                }
            }
            break;
        }
        else if (wait_res == WAIT_TIMEOUT)
        {
            if (timeout_ms != INFINITE)
            {
                if (timeout_ms <= 10)
                {
                    TerminateJobObject(job, 1);
                    subp->output = buf;
                    subp->output_len = len;
                    subp->exit_code = 1;
                    subp->win32_error = ERROR_TIMEOUT;
                    subp->status = SUBP_TIMEOUT;
                    CloseHandle(pi.hProcess);
                    CloseHandle(job);
                    CloseHandle(read_pipe);
                    return false;
                }
                timeout_ms -= 10;
            }
        }
        else
        {
            subp_set_error(subp, GetLastError());
            free(buf);
            TerminateJobObject(job, 1);
            CloseHandle(pi.hProcess);
            CloseHandle(job);
            CloseHandle(read_pipe);
            return false;
        }
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    if (GetExitCodeProcess(pi.hProcess, &exit_code))
    {
        subp->exit_code = exit_code;
    }

    subp->output = buf;
    subp->output_len = len;
    subp->win32_error = 0;
    subp->status = SUBP_OK;
    ok = true;

    CloseHandle(pi.hProcess);
    CloseHandle(job);
    CloseHandle(read_pipe);
    return ok;
}

bool subp_launch(subp_t *subp, const char *cmd, uint32_t timeout_ms)
{
    wchar_t *wcmd = NULL;
    bool res;

    if (!subp || !cmd)
    {
        LOG_ERROR("A process request is missing its output record or command.");
        return false;
    }

    LOG_TRACE("Starting a process with a %u millisecond timeout.", timeout_ms);
    ZeroMemory(subp, sizeof(*subp));

    if (!subp_utf8_to_wide(cmd, &wcmd))
    {
        subp_set_error(subp, GetLastError());
        return false;
    }

    res = subp_launch_internal(subp, NULL, wcmd, timeout_ms);
    free(wcmd);
    LOG_DEBUG("The process finished with status %d and exit code %lu.", (int)subp->status, subp->exit_code);
    return res;
}

bool subp_launch_with_shell(subp_t *subp, const char *cmd, uint32_t timeout_ms)
{
    wchar_t comspec[MAX_PATH];
    wchar_t *wcmd = NULL;
    wchar_t *full_cmd = NULL;
    size_t full_len;
    DWORD env_len;
    bool res;

    if (!subp || !cmd)
    {
        LOG_ERROR("A shell process request is missing its output record or command.");
        return false;
    }

    LOG_TRACE("Starting a command through the Windows shell with a %u millisecond timeout.", timeout_ms);
    ZeroMemory(subp, sizeof(*subp));

    env_len = GetEnvironmentVariableW(L"ComSpec", comspec, MAX_PATH);
    if (env_len == 0 || env_len >= MAX_PATH)
    {
        wcscpy_s(comspec, MAX_PATH, L"cmd.exe");
    }

    if (!subp_utf8_to_wide(cmd, &wcmd))
    {
        subp_set_error(subp, GetLastError());
        return false;
    }

    /* /S /C "..." preserves inner quotes cleanly in cmd.exe */
    full_len = wcslen(comspec) + wcslen(wcmd) + 16;
    full_cmd = (wchar_t *)malloc(full_len * sizeof(wchar_t));
    if (!full_cmd)
    {
        free(wcmd);
        subp_set_error(subp, ERROR_OUTOFMEMORY);
        return false;
    }

    swprintf_s(full_cmd, full_len, L"\"%s\" /S /C \"%s\"", comspec, wcmd);
    free(wcmd);

    res = subp_launch_internal(subp, comspec, full_cmd, timeout_ms);
    free(full_cmd);
    LOG_DEBUG("The shell command finished with status %d and exit code %lu.", (int)subp->status, subp->exit_code);
    return res;
}

void subp_clear(subp_t *subp)
{
    if (!subp)
    {
        return;
    }

    LOG_TRACE("Releasing captured process output.");
    if (subp->output)
    {
        free(subp->output);
    }

    ZeroMemory(subp, sizeof(*subp));
}

bool subp_spawn_async(subp_async_t *proc, const char *cmd, bool kill_on_close)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    wchar_t *wcmd = NULL;
    HANDLE job = NULL;

    if (!proc || !cmd)
    {
        LOG_ERROR("An asynchronous process request is missing its output record or command.");
        return false;
    }

    LOG_TRACE("Starting an asynchronous process.");
    ZeroMemory(proc, sizeof(*proc));

    if (!subp_utf8_to_wide(cmd, &wcmd))
    {
        proc->win32_error = GetLastError();
        return false;
    }

    job = subp_create_job(kill_on_close);
    if (!job)
    {
        proc->win32_error = GetLastError();
        free(wcmd);
        return false;
    }

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessW(
            NULL,
            wcmd,
            NULL,
            NULL,
            FALSE,
            CREATE_NO_WINDOW | CREATE_SUSPENDED,
            NULL,
            NULL,
            &si,
            &pi))
    {
        proc->win32_error = GetLastError();
        CloseHandle(job);
        free(wcmd);
        return false;
    }

    free(wcmd);

    if (!AssignProcessToJobObject(job, pi.hProcess))
    {
        proc->win32_error = GetLastError();
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(job);
        return false;
    }

    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    proc->process_handle = (void *)pi.hProcess;
    proc->job_handle = (void *)job;
    proc->pid = pi.dwProcessId;
    proc->win32_error = 0;
    LOG_INFO("An asynchronous process started with process ID %lu.", proc->pid);
    return true;
}

bool subp_is_running(subp_async_t *proc)
{
    DWORD res;

    if (!proc || !proc->process_handle)
    {
        return false;
    }

    res = WaitForSingleObject((HANDLE)proc->process_handle, 0);
    return (res == WAIT_TIMEOUT);
}

bool subp_terminate(subp_async_t *proc, uint32_t exit_code)
{
    if (!proc)
    {
        return false;
    }

    LOG_DEBUG("Requesting termination of an asynchronous process.");
    if (proc->job_handle)
    {
        if (!TerminateJobObject((HANDLE)proc->job_handle, exit_code))
        {
            proc->win32_error = GetLastError();
            return false;
        }
        return true;
    }

    if (proc->process_handle)
    {
        if (!TerminateProcess((HANDLE)proc->process_handle, exit_code))
        {
            proc->win32_error = GetLastError();
            return false;
        }
        return true;
    }

    return false;
}

void subp_detach(subp_async_t *proc)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli;

    if (!proc)
    {
        return;
    }

    LOG_INFO("Detaching from the asynchronous process so it can continue running.");
    /* Clear KILL_ON_JOB_CLOSE before closing the job handle so the process survives */
    if (proc->job_handle)
    {
        ZeroMemory(&jeli, sizeof(jeli));
        SetInformationJobObject(
            (HANDLE)proc->job_handle,
            JobObjectExtendedLimitInformation,
            &jeli,
            sizeof(jeli));
        CloseHandle((HANDLE)proc->job_handle);
        proc->job_handle = NULL;
    }

    if (proc->process_handle)
    {
        CloseHandle((HANDLE)proc->process_handle);
        proc->process_handle = NULL;
    }

    proc->pid = 0;
}

void subp_close(subp_async_t *proc)
{
    if (!proc)
    {
        return;
    }

    LOG_TRACE("Closing asynchronous process handles.");
    if (proc->job_handle)
    {
        CloseHandle((HANDLE)proc->job_handle);
        proc->job_handle = NULL;
    }

    if (proc->process_handle)
    {
        CloseHandle((HANDLE)proc->process_handle);
        proc->process_handle = NULL;
    }

    proc->pid = 0;
}
