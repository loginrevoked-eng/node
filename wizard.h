#ifndef WIZARD_H
#define WIZARD_H

#include <stdbool.h>
#include "setup.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    WIZARD_STEP_TOKEN = 0,
    WIZARD_STEP_CID,
    WIZARD_STEP_PATHS,
    WIZARD_STEP_AUTORUN,
    WIZARD_STEP_REVIEW
}
wizard_step_t;

typedef struct wizard_ctx wizard_ctx_t;

bool wizard_run(wizard_prefs_t *prefs);

#ifdef __cplusplus
}
#endif

#endif
