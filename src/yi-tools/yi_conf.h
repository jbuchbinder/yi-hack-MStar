#ifndef YI_CONF_H
#define YI_CONF_H

#include <stddef.h>

/* Shared .conf helpers (yi-conf / yi-cgi). */

char *yi_conf_slurp(const char *path, size_t *len);
int yi_conf_line_key(const char *line, size_t llen, const char *key, size_t klen);
const char *yi_conf_line_value(const char *line, size_t llen, size_t *vlen);

/* Print the value of KEY plus a newline (empty line if absent). */
int yi_conf_get(const char *key, const char *path);
/* Replace KEY's value atomically; returns 0 on success. */
int yi_conf_set(const char *key, const char *value, const char *path);
/* Print the JSON object body get_configs.sh's sed command prints (no braces). */
int yi_conf_json_copy(const char *path);

/* Read a small file and strip trailing CR/LF; NULL if unreadable. */
char *yi_conf_read_trimmed(const char *path);

#endif
