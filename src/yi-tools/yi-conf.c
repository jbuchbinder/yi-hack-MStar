/*
 * yi-conf - fast key lookup / update for yi-hack .conf files.
 *
 * Replaces the grep|cut (and sed -i) two-to-four process pipelines the shell
 * scripts run for every config read/write.
 *
 * Usage:
 *   yi-conf get <key> [file]          print value of KEY (empty if absent)
 *   yi-conf set <key> <value> [file]  replace KEY's value in place, atomically
 *   yi-conf json <file>               emit the JSON object body get_configs.sh prints
 *
 * Default file: /home/yi-hack/etc/system.conf
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>

#include "yi_conf.h"

#define DEFAULT_CONF "/home/yi-hack/etc/system.conf"

static const char *g_prog = "yi-conf";

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s get|set|json ...\n", g_prog);
        return 2;
    }
    if (strcmp(argv[1], "get") == 0 && (argc == 3 || argc == 4)) {
        return yi_conf_get(argv[2], argc == 4 ? argv[3] : DEFAULT_CONF);
    }
    if (strcmp(argv[1], "set") == 0 && (argc == 4 || argc == 5)) {
        return yi_conf_set(argv[2], argv[3], argc == 5 ? argv[4] : DEFAULT_CONF);
    }
    if (strcmp(argv[1], "json") == 0 && argc == 3) {
        return yi_conf_json_copy(argv[2]);
    }
    fprintf(stderr, "usage: %s get <key> [file] | set <key> <value> [file] | json <file>\n", g_prog);
    return 2;
}
