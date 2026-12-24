#ifndef RUNTIME_H
#define RUNTIME_H

#include <stdbool.h>
#include <windows.h>

bool runtime_init(void);
void runtime_shutdown(void);
HANDLE runtime_get_stop_handle(void);
void runtime_request_stop(void);

#endif
