#ifndef AUTORUN_H
#define AUTORUN_H

#include <stdbool.h>

typedef enum
{
    AUTORUN_USER,
    AUTORUN_MACHINE
} 
autorun_scope_t;

bool autorun_addme(autorun_scope_t scope, const char *app_name, const char *args);
bool autorun_rmme(autorun_scope_t scope, const char *app_name);
bool autorun_iexist(autorun_scope_t scope, const char *app_name);

#endif
