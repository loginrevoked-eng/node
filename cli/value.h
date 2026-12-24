#ifndef VALUE_H
#define VALUE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum ValueType
{
    VAL_NONE = 0,
    VAL_LL,
    VAL_ULL,
    VAL_STR,
    VAL_I,
    VAL_U32
} ValueType;

typedef struct Value
{
    ValueType type;
    union
    {
        long long ll;
        unsigned long long ull;
        char *str;
        int i;
        uint32_t u32;
    } as;
} Value;

Value Value_FromLL(long long v);
Value Value_FromULL(unsigned long long v);
Value Value_FromStr(const char *s);
Value Value_FromI(int v);
Value Value_FromU32(uint32_t v);

bool Value_GetLL(const Value *val, long long *out);
bool Value_GetULL(const Value *val, unsigned long long *out);
bool Value_GetStr(const Value *val, const char **out);
bool Value_GetI(const Value *val, int *out);
bool Value_GetU32(const Value *val, uint32_t *out);

long long Value_AsLL(const Value *val, long long fallback);
unsigned long long Value_AsULL(const Value *val, unsigned long long fallback);
const char *Value_AsStr(const Value *val, const char *fallback);
int Value_AsI(const Value *val, int fallback);
uint32_t Value_AsU32(const Value *val, uint32_t fallback);

bool Value_IsType(const Value *val, ValueType type);
void Value_Clear(Value *val);

#endif
