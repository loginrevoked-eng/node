#ifndef FILTERS_H
#define FILTERS_H

#include <stdbool.h>

bool filter_node_id(const char **cmd, void *ctx);
bool filter_username(const char **cmd, void *ctx);
bool filter_machineguid(const char **cmd, void *ctx);
bool filter_machineram(const char **cmd, void *ctx);
bool filter_machinestorage(const char **cmd, void *ctx);
bool filter_machineprocessor(const char **cmd, void *ctx);
bool filter_machinedomain(const char **cmd, void *ctx);
bool filter_machineethadap(const char **cmd, void *ctx);

#endif /* FILTERS_H */
