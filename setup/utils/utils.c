#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/log.h"
#include "utils.h"

#if defined(__MINGW32__)
char *utils_strdup(const char *s)
{
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char *copy = (char *)malloc(len);
    if (copy) memcpy(copy, s, len);
    return copy;
}
#endif

char *strnewf(const char *fmt, ...)
{
    if (!fmt)
    {
        return NULL;
    }

    va_list args;
    va_start(args, fmt);
    int len = _vscprintf(fmt, args);
    va_end(args);

    if (len < 0)
    {
        return NULL;
    }

    size_t size = (size_t)len + 1;
    char *buf = (char *)malloc(size);
    if (!buf)
    {
        return NULL;
    }

    va_start(args, fmt);
    int written = vsprintf_s(buf, size, fmt, args);
    va_end(args);

    if (written < 0)
    {
        free(buf);
        return NULL;
    }

    return buf;
}

char *strappendf(char **dst, const char *fmt, ...)
{
    if (!dst || !fmt)
    {
        return NULL;
    }

    va_list args;
    va_start(args, fmt);
    int add_len = _vscprintf(fmt, args);
    va_end(args);

    if (add_len < 0)
    {
        return NULL;
    }

    size_t cur_len = *dst ? strlen(*dst) : 0;
    size_t add_size = (size_t)add_len + 1;
    char *new_buf = (char *)realloc(*dst, cur_len + add_size);
    if (!new_buf)
    {
        return NULL;
    }

    *dst = new_buf;

    va_start(args, fmt);
    int written = vsprintf_s(*dst + cur_len, add_size, fmt, args);
    va_end(args);

    if (written < 0)
    {
        (*dst)[cur_len] = '\0';
        return NULL;
    }

    return *dst;
}

static bool dir_exists_w(const wchar_t *wpath)
{
    DWORD attrs = GetFileAttributesW(wpath);
    return (attrs != INVALID_FILE_ATTRIBUTES) && ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

bool ensure_dir(const char *path)
{
    LOG_TRACE("Checking whether the requested directory exists.");
    if (!path || path[0] == '\0')
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return false;
    }

    int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if (wlen <= 0)
    {
        return false;
    }

    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath)
    {
        SetLastError(ERROR_OUTOFMEMORY);
        return false;
    }

    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, wlen) <= 0)
    {
        free(wpath);
        return false;
    }

    for (wchar_t *p = wpath; *p != L'\0'; ++p)
    {
        if (*p == L'/')
        {
            *p = L'\\';
        }
    }

    size_t len = wcslen(wpath);
    while (len > 1 && wpath[len - 1] == L'\\')
    {
        if (len == 3 && wpath[1] == L':')
        {
            break;
        }
        wpath[--len] = L'\0';
    }

    DWORD attrs = GetFileAttributesW(wpath);
    if (attrs != INVALID_FILE_ATTRIBUTES)
    {
        free(wpath);
        if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            LOG_DEBUG("The requested directory already exists.");
            return true;
        }
        SetLastError(ERROR_ALREADY_EXISTS);
        return false;
    }

    wchar_t *p = wpath;
    if (p[0] == L'\\' && p[1] == L'\\')
    {
        p += 2;
        while (*p != L'\0' && *p != L'\\')
        {
            ++p;
        }
        if (*p == L'\\')
        {
            ++p;
        }
        while (*p != L'\0' && *p != L'\\')
        {
            ++p;
        }
        if (*p == L'\\')
        {
            ++p;
        }
    }
    else if (p[0] != L'\0' && p[1] == L':')
    {
        p += 2;
        if (*p == L'\\')
        {
            ++p;
        }
    }
    else if (*p == L'\\')
    {
        ++p;
    }

    for (; *p != L'\0'; ++p)
    {
        if (*p == L'\\')
        {
            *p = L'\0';
            if (!dir_exists_w(wpath))
            {
                if (!CreateDirectoryW(wpath, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
                {
                    free(wpath);
                    return false;
                }
            }
            *p = L'\\';
        }
    }

    if (!CreateDirectoryW(wpath, NULL))
    {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS || !dir_exists_w(wpath))
        {
            free(wpath);
            SetLastError(err);
            return false;
        }
    }

    free(wpath);
    LOG_INFO("The requested directory is ready.");
    return true;
}

char *trim_whitespace(char *s)
{
    if (!s)
    {
        return NULL;
    }

    while (*s && isspace((unsigned char)*s))
    {
        s++;
    }

    if (*s == '\0')
    {
        return s;
    }

    char *end = s + strlen(s) - 1;
    while (end > s && isspace((unsigned char)*end))
    {
        *end-- = '\0';
    }

    return s;
}

char *resolve_default_homedir(const char *app_name)
{
    LOG_TRACE("Looking up the standard application data directory.");

    if (!app_name || app_name[0] == '\0')
    {
        LOG_ERROR("An application name is required to build the home directory path.");
        return NULL;
    }

    char appdata[MAX_PATH];
    HRESULT hr = SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, appdata);
    if (FAILED(hr))
    {
        LOG_ERROR("SHGetFolderPathA failed (hr=0x%08lx)", (unsigned long)hr);
        return NULL;
    }

    LOG_DEBUG("The standard application data directory was found.");
    char *path = strnewf("%s\\%s", appdata, app_name);
    if (path)
    {
        LOG_INFO("The default application home directory was resolved.");
    }
    return path;
}
