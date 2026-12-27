#include "fil.h"

#include <string.h>

#define FIL_MAX_ENTRIES 16

typedef struct
{
    const char *prefix;
    size_t prefix_len;
    fil_fn fn;
    void *ctx;
} fil_entry_t;

static fil_entry_t k_filters[FIL_MAX_ENTRIES];
static size_t k_filter_count = 0;

bool fil_register(const char *prefix, fil_fn fn, void *ctx)
{
    if (!prefix || prefix[0] == '\0' || !fn || k_filter_count >= FIL_MAX_ENTRIES)
    {
        return false;
    }

    k_filters[k_filter_count].prefix = prefix;
    k_filters[k_filter_count].prefix_len = strlen(prefix);
    k_filters[k_filter_count].fn = fn;
    k_filters[k_filter_count].ctx = ctx;
    k_filter_count++;
    return true;
}

bool fil_apply(const char **cmd)
{
    if (!cmd || !*cmd)
    {
        return false;
    }

    bool matched;
    do
    {
        matched = false;
        for (size_t i = 0; i < k_filter_count; ++i)
        {
            if (strncmp(*cmd, k_filters[i].prefix, k_filters[i].prefix_len) == 0)
            {
                *cmd += k_filters[i].prefix_len;
                if (!k_filters[i].fn(cmd, k_filters[i].ctx))
                {
                    return false;
                }
                matched = true;
                break;
            }
        }
    } while (matched);

    return true;
}

void fil_clear(void)
{
    memset(k_filters, 0, sizeof(k_filters));
    k_filter_count = 0;
}
