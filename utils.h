#ifndef UTILS_H
#define UTILS_H

#include <stdbool.h>

bool ensure_dir(const char *path);
char *strnewf(const char *fmt, ...);
char *strappendf(char **dst, const char *fmt, ...);

char *trim_whitespace(char *s);
char *resolve_default_homedir(const char *app_name);

#endif /* UTILS_H */
