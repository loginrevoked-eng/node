#ifndef UNINSTALL_H
#define UNINSTALL_H

#include <stdbool.h>
#include "../utils/autorun.h"

typedef enum
{
    UNINSTALL_OK = 0,
    UNINSTALL_ERR
} uninstall_status_t;

typedef struct
{
    uninstall_status_t status;
    int err;
    char *msg;
} uninstall_tx_result_t;

typedef enum
{
    UNINSTALL_VERIFY_INSTALLED = 0,
    UNINSTALL_STOP_DAEMON,
    UNINSTALL_REMOVE_AUTORUN,
    UNINSTALL_REMOVE_FILES,
    UNINSTALL_DONE
} uninstall_steps_t;

typedef struct uninstall_ctx_t uninstall_ctx_t;

typedef uninstall_tx_result_t (*uninstall_tx_fn)(uninstall_ctx_t *ctx);

typedef struct
{
    const char *name;
    uninstall_tx_fn commit;
    uninstall_tx_fn rollback;
} uninstall_tx_step_t;

struct uninstall_ctx_t
{
    char *app;
    char *homedir;
    uninstall_steps_t current_step;
};

#define UTX_OK()             ((uninstall_tx_result_t){ UNINSTALL_OK, 0, NULL })
#define UTX_ERR(code, text)  ((uninstall_tx_result_t){ UNINSTALL_ERR, (int)(code), (text) })

uninstall_status_t uninstall_walk(uninstall_ctx_t *ctx);

#endif /* UNINSTALL_H */
