#ifndef SUBP_H
#define SUBP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum subp_status
{
    SUBP_OK = 0,
    SUBP_TIMEOUT,
    SUBP_ERROR
} subp_status_t;

typedef struct subp
{
    char *output;
    size_t output_len;
    unsigned long exit_code;
    unsigned long win32_error;
    subp_status_t status;
} subp_t;

typedef struct subp_async
{
    void *process_handle;
    void *job_handle;
    unsigned long pid;
    unsigned long win32_error;
} subp_async_t;

bool subp_launch(subp_t *subp, const char *cmd, uint32_t timeout_ms);
bool subp_launch_with_shell(subp_t *subp, const char *cmd, uint32_t timeout_ms);
void subp_clear(subp_t *subp);

bool subp_spawn_async(subp_async_t *proc, const char *cmd, bool kill_on_close);
bool subp_is_running(subp_async_t *proc);
bool subp_terminate(subp_async_t *proc, uint32_t exit_code);
void subp_detach(subp_async_t *proc);
void subp_close(subp_async_t *proc);

#endif /* SUBP_H */
