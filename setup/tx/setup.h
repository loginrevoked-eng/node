#ifndef SETUP_H
#define SETUP_H

#include <stdbool.h>
#include "../utils/utils.h"
#include "../../daemon/subp.h"

typedef enum
{
    SETUP_OK = 0,
    SETUP_ERR
} setup_status_t;

typedef struct
{
    setup_status_t status;
    int err;
    char *msg;
} setup_tx_result_t;

typedef enum
{
    SETUP_VERIFY_NOT_INSTALLED = 0,
    SETUP_COLLECT_PREFS,
    SETUP_PREPARE_DIR,
    SETUP_INSTALL_BIN,
    SETUP_WRITE_CONFIG,
    SETUP_REGISTER_AUTORUN,
    SETUP_WRITE_MANIFEST,
    SETUP_RUN_DAEMON,
    SETUP_DONE
} setup_steps_t;

typedef struct
{
    char *homedir;
    char *token;
    char *base_url;
    char *cid;
    char *channel_cid;
    bool autorun;
    autorun_scope_t autorun_scope;
} setup_prefs_t;

typedef struct
{
    /* Created directories (NULL if pre-existing or not created) */
    char *homedir;
    char *bin_dir;
    char *logs_dir;

    /* Installed files (NULL if not written) */
    char *installed_bin_path;
    char *config_path;
    char *manifest_path;

    /* Startup registration (autorun_entry == NULL if not registered) */
    autorun_scope_t autorun_scope;
    char *autorun_entry;

    /* Running daemon state (daemon_pid == 0 if not started) */
    subp_async_t daemon_proc;
    unsigned long daemon_pid;
} setup_manifest_t;

typedef struct setup_ctx_t setup_ctx_t;

typedef setup_tx_result_t (*setup_tx_fn)(setup_ctx_t *ctx);

typedef struct
{
    const char *name;
    setup_tx_fn commit;
    setup_tx_fn rollback;
} setup_tx_step_t;

struct setup_ctx_t
{
    char *app;
    bool no_wizard;
    setup_prefs_t prefs;
    setup_steps_t current_step;
    setup_manifest_t manifest;
};

#define TX_OK()             ((setup_tx_result_t){ SETUP_OK, 0, NULL })
#define TX_ERR(code, text)  ((setup_tx_result_t){ SETUP_ERR, (int)(code), (text) })

setup_tx_result_t tx_verify_not_installed(setup_ctx_t *ctx);

setup_tx_result_t tx_collect_prefs(setup_ctx_t *ctx);

setup_tx_result_t tx_prepare_dir(setup_ctx_t *ctx);
setup_tx_result_t rollback_dir(setup_ctx_t *ctx);

setup_tx_result_t tx_install_bin(setup_ctx_t *ctx);
setup_tx_result_t rollback_bin(setup_ctx_t *ctx);

setup_tx_result_t tx_write_config(setup_ctx_t *ctx);
setup_tx_result_t rollback_config(setup_ctx_t *ctx);

setup_tx_result_t tx_register_autorun(setup_ctx_t *ctx);
setup_tx_result_t rollback_autorun(setup_ctx_t *ctx);

setup_tx_result_t tx_write_manifest(setup_ctx_t *ctx);
setup_tx_result_t rollback_manifest(setup_ctx_t *ctx);

setup_tx_result_t tx_run_daemon(setup_ctx_t *ctx);
setup_tx_result_t rollback_daemon(setup_ctx_t *ctx);

setup_status_t setup_walk(setup_ctx_t *ctx);

#endif /* SETUP_H */
