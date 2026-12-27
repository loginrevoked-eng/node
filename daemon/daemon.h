#ifndef DAEMON_H
#define DAEMON_H

#include "../common/cfg.h"
#include <windows.h>

int daemon_run(const agent_cfg_t *cfg, HANDLE stop_event);

#endif /* DAEMON_H */