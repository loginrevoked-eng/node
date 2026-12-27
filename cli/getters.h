#ifndef GETTERS_H
#define GETTERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cli.h"
#include "value.h"

const Value *cli_get(const cli_parser_t *parser, const char *key);
const Value *cli_get_array(const cli_parser_t *parser, const char *key, size_t *out_count);
bool cli_has(const cli_parser_t *parser, const char *key);

bool cli_get_ll(const cli_parser_t *parser, const char *key, long long *out);
bool cli_get_ull(const cli_parser_t *parser, const char *key, unsigned long long *out);
bool cli_get_str(const cli_parser_t *parser, const char *key, const char **out);
bool cli_get_i(const cli_parser_t *parser, const char *key, int *out);
bool cli_get_u32(const cli_parser_t *parser, const char *key, uint32_t *out);

long long cli_as_ll(const cli_parser_t *parser, const char *key, long long fallback);
unsigned long long cli_as_ull(const cli_parser_t *parser, const char *key, unsigned long long fallback);
const char *cli_as_str(const cli_parser_t *parser, const char *key, const char *fallback);
int cli_as_i(const cli_parser_t *parser, const char *key, int fallback);
uint32_t cli_as_u32(const cli_parser_t *parser, const char *key, uint32_t fallback);

const char *cli_opt_name(const cli_opt_t *opt);
const Value *cli_opt_value(const cli_opt_t *opt);
const Value *cli_opt_array(const cli_opt_t *opt, size_t *out_count);

#endif
