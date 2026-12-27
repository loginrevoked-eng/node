#include "filters.h"
#include "../common/log.h"
#include "bot.h"

#include <ctype.h>
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *skip_ws(const char *s)
{
    return s + strspn(s, " \t\r\n");
}

static size_t read_token(const char *s, const char **out_start, const char **out_next)
{
    const char *p = skip_ws(s);
    size_t len = 0;

    if (*p == '"' || *p == '\'')
    {
        char quote = *p++;
        const char *end = strchr(p, quote);
        if (!end)
        {
            return 0;
        }
        *out_start = p;
        len = (size_t)(end - p);
        *out_next = skip_ws(end + 1);
        return len;
    }

    len = strcspn(p, " \t\r\n");
    *out_start = p;
    *out_next = skip_ws(p + len);
    return len;
}

static bool match_exact_icase(const char **cmd, const char *actual, const char *label)
{
    if (!actual || actual[0] == '\0')
    {
        return false;
    }

    const char *target = NULL;
    const char *next = NULL;
    size_t len = read_token(*cmd, &target, &next);

    if (len == 0 || strlen(actual) != len || _strnicmp(target, actual, len) != 0)
    {
        LOG_DEBUG("Filter '%s' did not match; skipping.", label);
        return false;
    }

    *cmd = next;
    return true;
}

static bool match_size_threshold(const char **cmd, unsigned long long actual_bytes, const char *label)
{
    const char *tok = NULL;
    const char *next = NULL;
    size_t len = read_token(*cmd, &tok, &next);
    if (len == 0 || len >= 64)
    {
        return false;
    }

    char buf[64];
    memcpy(buf, tok, len);
    buf[len] = '\0';

    const char *p = buf;
    enum
    {
        OP_GE,
        OP_GT,
        OP_LE,
        OP_LT,
        OP_EQ
    } op = OP_GE;

    if (strncmp(p, ">=", 2) == 0)
    {
        op = OP_GE;
        p += 2;
    }
    else if (strncmp(p, "<=", 2) == 0)
    {
        op = OP_LE;
        p += 2;
    }
    else if (*p == '>')
    {
        op = OP_GT;
        p += 1;
    }
    else if (*p == '<')
    {
        op = OP_LT;
        p += 1;
    }
    else if (*p == '=')
    {
        op = OP_EQ;
        p += 1;
    }

    char *unit = NULL;
    double val = strtod(p, &unit);
    if (unit == p || val < 0.0)
    {
        return false;
    }

    unsigned long long mult = 1024ULL * 1024ULL * 1024ULL; /* default GB */
    if (*unit != '\0')
    {
        if (_stricmp(unit, "MB") == 0 || _stricmp(unit, "M") == 0)
        {
            mult = 1024ULL * 1024ULL;
        }
        else if (_stricmp(unit, "GB") == 0 || _stricmp(unit, "G") == 0)
        {
            mult = 1024ULL * 1024ULL * 1024ULL;
        }
        else if (_stricmp(unit, "TB") == 0 || _stricmp(unit, "T") == 0)
        {
            mult = 1024ULL * 1024ULL * 1024ULL * 1024ULL;
        }
        else if (_stricmp(unit, "B") == 0)
        {
            mult = 1ULL;
        }
        else
        {
            return false;
        }
    }

    unsigned long long target_bytes = (unsigned long long)(val * (double)mult);
    bool matched = false;
    switch (op)
    {
    case OP_GE:
        matched = (actual_bytes >= target_bytes);
        break;
    case OP_GT:
        matched = (actual_bytes > target_bytes);
        break;
    case OP_LE:
        matched = (actual_bytes <= target_bytes);
        break;
    case OP_LT:
        matched = (actual_bytes < target_bytes);
        break;
    case OP_EQ:
        matched = (actual_bytes == target_bytes);
        break;
    }

    if (!matched)
    {
        LOG_DEBUG("Filter '%s' threshold did not match; skipping.", label);
        return false;
    }

    *cmd = next;
    return true;
}

bool filter_node_id(const char **cmd, void *ctx)
{
    (void)ctx;
    return match_exact_icase(cmd, tg_bot_node_id(), "node_id");
}

bool filter_username(const char **cmd, void *ctx)
{
    (void)ctx;
    char user[256] = {0};
    DWORD len = sizeof(user);
    if (!GetUserNameA(user, &len))
    {
        return false;
    }
    return match_exact_icase(cmd, user, "username");
}

bool filter_machineguid(const char **cmd, void *ctx)
{
    (void)ctx;
    char guid[128] = {0};
    DWORD size = sizeof(guid);
    LONG rc = RegGetValueA(HKEY_LOCAL_MACHINE,
                           "SOFTWARE\\Microsoft\\Cryptography",
                           "MachineGuid",
                           RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
                           NULL,
                           guid,
                           &size);
    if (rc != ERROR_SUCCESS)
    {
        return false;
    }
    return match_exact_icase(cmd, guid, "machineguid");
}

bool filter_machineram(const char **cmd, void *ctx)
{
    (void)ctx;
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms))
    {
        return false;
    }
    return match_size_threshold(cmd, (unsigned long long)ms.ullTotalPhys, "machineram");
}

bool filter_machinestorage(const char **cmd, void *ctx)
{
    (void)ctx;
    DWORD drives = GetLogicalDrives();
    if (drives == 0)
    {
        return false;
    }

    unsigned long long total_bytes = 0;
    char root[4] = "A:\\";
    for (int i = 0; i < 26; ++i)
    {
        if ((drives & (1U << i)) == 0)
        {
            continue;
        }
        root[0] = (char)('A' + i);
        if (GetDriveTypeA(root) == DRIVE_FIXED)
        {
            ULARGE_INTEGER total_free, total_size, free_avail;
            if (GetDiskFreeSpaceExA(root, &free_avail, &total_size, &total_free))
            {
                total_bytes += total_size.QuadPart;
            }
        }
    }

    return match_size_threshold(cmd, total_bytes, "machinestorage");
}

bool filter_machineprocessor(const char **cmd, void *ctx)
{
    (void)ctx;
    const char *target = NULL;
    const char *next = NULL;
    size_t len = read_token(*cmd, &target, &next);
    if (len == 0)
    {
        return false;
    }

    char cpu[256] = {0};
    DWORD size = sizeof(cpu);
    LONG rc = RegGetValueA(HKEY_LOCAL_MACHINE,
                           "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                           "ProcessorNameString",
                           RRF_RT_REG_SZ,
                           NULL,
                           cpu,
                           &size);
    if (rc != ERROR_SUCCESS)
    {
        return false;
    }

    const char *trimmed = skip_ws(cpu);
    size_t actual_len = strlen(trimmed);
    while (actual_len > 0 && isspace((unsigned char)trimmed[actual_len - 1]))
    {
        actual_len--;
    }

    if (actual_len != len || _strnicmp(target, trimmed, len) != 0)
    {
        LOG_DEBUG("Filter 'machineprocessor' did not match; skipping.");
        return false;
    }

    *cmd = next;
    return true;
}

bool filter_machinedomain(const char **cmd, void *ctx)
{
    (void)ctx;
    char domain[256] = {0};
    DWORD size = sizeof(domain);
    if (!GetComputerNameExA(ComputerNameDnsDomain, domain, &size) || domain[0] == '\0')
    {
        size = sizeof(domain);
        if (!GetComputerNameExA(ComputerNamePhysicalDnsDomain, domain, &size) || domain[0] == '\0')
        {
            LOG_DEBUG("Machine is not joined to a domain; skipping.");
            return false;
        }
    }
    return match_exact_icase(cmd, domain, "machinedomain");
}

bool filter_machineethadap(const char **cmd, void *ctx)
{
    (void)ctx;
    const char *target = NULL;
    const char *next = NULL;
    size_t len = read_token(*cmd, &target, &next);
    if (len == 0)
    {
        return false;
    }

    ULONG buf_len = 16384;
    PIP_ADAPTER_ADDRESSES addrs = (PIP_ADAPTER_ADDRESSES)malloc(buf_len);
    if (!addrs)
    {
        return false;
    }

    ULONG flags = GAA_FLAG_SKIP_UNICAST | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = GetAdaptersAddresses(AF_UNSPEC, flags, NULL, addrs, &buf_len);
    if (rc == ERROR_BUFFER_OVERFLOW)
    {
        PIP_ADAPTER_ADDRESSES resized = (PIP_ADAPTER_ADDRESSES)realloc(addrs, buf_len);
        if (!resized)
        {
            free(addrs);
            return false;
        }
        addrs = resized;
        rc = GetAdaptersAddresses(AF_UNSPEC, flags, NULL, addrs, &buf_len);
    }

    if (rc != NO_ERROR)
    {
        free(addrs);
        return false;
    }

    bool matched = false;
    for (PIP_ADAPTER_ADDRESSES cur = addrs; cur != NULL; cur = cur->Next)
    {
        if (cur->IfType != IF_TYPE_ETHERNET_CSMACD)
        {
            continue;
        }

        char friendly[256] = {0};
        char desc[256] = {0};
        if (cur->FriendlyName)
        {
            WideCharToMultiByte(CP_UTF8, 0, cur->FriendlyName, -1, friendly, sizeof(friendly), NULL, NULL);
        }
        if (cur->Description)
        {
            WideCharToMultiByte(CP_UTF8, 0, cur->Description, -1, desc, sizeof(desc), NULL, NULL);
        }

        if ((strlen(friendly) == len && _strnicmp(target, friendly, len) == 0) ||
            (strlen(desc) == len && _strnicmp(target, desc, len) == 0))
        {
            matched = true;
            break;
        }
    }

    free(addrs);

    if (!matched)
    {
        LOG_DEBUG("Filter 'machineethadap' did not match; skipping.");
        return false;
    }

    *cmd = next;
    return true;
}
