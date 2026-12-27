#include <stdlib.h>
#include <string.h>

#include "../common/log.h"
#include "value.h"

Value Value_FromLL(long long v)
{
    Value val;
    memset(&val, 0, sizeof(val));
    val.type = VAL_LL;
    val.as.ll = v;
    return val;
}

Value Value_FromULL(unsigned long long v)
{
    Value val;
    memset(&val, 0, sizeof(val));
    val.type = VAL_ULL;
    val.as.ull = v;
    return val;
}

Value Value_FromStr(const char *s)
{
    Value val;
    memset(&val, 0, sizeof(val));
    val.type = VAL_STR;
    if (s)
    {
        size_t len = strlen(s);
        val.as.str = (char *)malloc(len + 1);
        if (val.as.str)
        {
            memcpy(val.as.str, s, len + 1);
        }
    }
    LOG_TRACE("Created a text configuration value.");
    return val;
}

Value Value_FromI(int v)
{
    Value val;
    memset(&val, 0, sizeof(val));
    val.type = VAL_I;
    val.as.i = v;
    return val;
}

Value Value_FromU32(uint32_t v)
{
    Value val;
    memset(&val, 0, sizeof(val));
    val.type = VAL_U32;
    val.as.u32 = v;
    return val;
}

bool Value_GetLL(const Value *val, long long *out)
{
    if (!val || val->type != VAL_LL)
    {
        return false;
    }
    if (out)
    {
        *out = val->as.ll;
    }
    return true;
}

bool Value_GetULL(const Value *val, unsigned long long *out)
{
    if (!val || val->type != VAL_ULL)
    {
        return false;
    }
    if (out)
    {
        *out = val->as.ull;
    }
    return true;
}

bool Value_GetStr(const Value *val, const char **out)
{
    if (!val || val->type != VAL_STR)
    {
        return false;
    }
    if (out)
    {
        *out = val->as.str;
    }
    return true;
}

bool Value_GetI(const Value *val, int *out)
{
    if (!val || val->type != VAL_I)
    {
        return false;
    }
    if (out)
    {
        *out = val->as.i;
    }
    return true;
}

bool Value_GetU32(const Value *val, uint32_t *out)
{
    if (!val || val->type != VAL_U32)
    {
        return false;
    }
    if (out)
    {
        *out = val->as.u32;
    }
    return true;
}

long long Value_AsLL(const Value *val, long long fallback)
{
    if (!val || val->type != VAL_LL)
    {
        return fallback;
    }
    return val->as.ll;
}

unsigned long long Value_AsULL(const Value *val, unsigned long long fallback)
{
    if (!val || val->type != VAL_ULL)
    {
        return fallback;
    }
    return val->as.ull;
}

const char *Value_AsStr(const Value *val, const char *fallback)
{
    if (!val || val->type != VAL_STR || !val->as.str)
    {
        return fallback;
    }
    return val->as.str;
}

int Value_AsI(const Value *val, int fallback)
{
    if (!val || val->type != VAL_I)
    {
        return fallback;
    }
    return val->as.i;
}

uint32_t Value_AsU32(const Value *val, uint32_t fallback)
{
    if (!val || val->type != VAL_U32)
    {
        return fallback;
    }
    return val->as.u32;
}

bool Value_IsType(const Value *val, ValueType type)
{
    if (!val)
    {
        return false;
    }
    return val->type == type;
}

void Value_Clear(Value *val)
{
    if (!val)
    {
        return;
    }
    if (val->type == VAL_STR && val->as.str)
    {
        LOG_TRACE("Released a text configuration value.");
        free(val->as.str);
    }
    memset(val, 0, sizeof(*val));
}
