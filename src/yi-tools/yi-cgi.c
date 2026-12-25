/*
 * yi-cgi - compiled CGI handlers for the yi-hack web UI.
 *
 * Installed under the original script names in www/cgi-bin; dispatches on
 * basename(argv[0]):
 *   get_configs.sh   JSON dump of one configuration file
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "yi_conf.h"

static const char *g_error_body = "{\n\"error\":\"true\"\n}\n";

/* Matches validateQueryString's forbidden character class. */
static int bad_query(const char *q)
{
    static const char bad[] = "'!\"@#$%^*(),:;";
    return q != NULL && strpbrk(q, bad) != NULL;
}

static int conf_type_ok(const char *t)
{
    static const char *ok[] = { "system", "camera", "mqtt", "mqtt_advertise",
                                "ptz_presets", "proxychains", NULL };
    for (int i = 0; ok[i] != NULL; i++) {
        if (strcmp(t, ok[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/*
 * Same result as the shell get_conf_type: cut -d= -f1 must be "conf",
 * cut -d= -f2 is the value (so any following '=...' is cut off too).
 */
static const char *get_conf_type(const char *q, char *buf, size_t n)
{
    if (q == NULL) {
        return NULL;
    }
    const char *eq = strchr(q, '=');
    if (eq == NULL || (size_t)(eq - q) != 4 || strncmp(q, "conf", 4) != 0) {
        return NULL;
    }
    const char *v = eq + 1;
    const char *eq2 = strchr(v, '=');
    size_t vlen = eq2 != NULL ? (size_t)(eq2 - v) : strlen(v);
    if (vlen == 0 || vlen >= n) {
        return NULL;
    }
    memcpy(buf, v, vlen);
    buf[vlen] = '\0';
    return buf;
}

static void json_error(void)
{
    printf("Content-type: application/json\r\n\r\n%s", g_error_body);
}

static void print_kv_raw(const char *key, const char *value)
{
    printf("\"%s\":\"%s\",\n", key, value != NULL ? value : "");
}

static const char *prefix_getenv(void)
{
    const char *p = getenv("YI_HACK_PREFIX");
    return (p != NULL && p[0] != '\0') ? p : "/home/yi-hack";
}

static void print_proxychains_json(const char *path)
{
    char *buf = yi_conf_slurp(path, NULL);
    char *servers = NULL;
    size_t slen = 0;
    if (buf != NULL) {
        int in_list = 0;
        const char *p = buf;
        while (*p != '\0') {
            const char *nl = strchr(p, '\n');
            size_t llen = nl != NULL ? (size_t)(nl - p) : strlen(p);
            if (in_list) {
                servers = realloc(servers, slen + llen + 2);
                if (servers != NULL) {
                    memcpy(servers + slen, p, llen);
                    slen += llen;
                    servers[slen++] = ';';
                }
            } else if (llen == strlen("[ProxyList]") &&
                       strncmp(p, "[ProxyList]", llen) == 0) {
                in_list = 1;
            }
            if (nl == NULL) {
                break;
            }
            p = nl + 1;
        }
        free(buf);
    }
    if (servers == NULL) {
        servers = malloc(1);
        if (servers == NULL) {
            return;
        }
        servers[0] = '\0';
    }
    if (slen > 0 && servers[slen - 1] == ';') {
        servers[--slen] = '\0';
    }
    printf("\"PROXYCHAINS_SERVERS\":\"%s\",\n", servers);
    free(servers);
}

static int cgi_get_configs(void)
{
    const char *q = getenv("QUERY_STRING");
    char type[64];

    if (bad_query(q) || get_conf_type(q, type, sizeof(type)) == NULL ||
        !conf_type_ok(type)) {
        printf("Content-type: application/json\r\n\r\n");
        printf("{\n\"error\":\"true\"\n}");
        return 0;
    }

    const char *prefix = prefix_getenv();
    char path[512];
    if (strcmp(type, "mqtt") == 0) {
        snprintf(path, sizeof(path), "%s/etc/mqttv4.conf", prefix);
    } else {
        snprintf(path, sizeof(path), "%s/etc/%s.conf", prefix, type);
    }

    printf("Content-type: application/json\r\n\r\n{\n");
    if (strcmp(type, "proxychains") == 0) {
        print_proxychains_json(path);
    } else {
        yi_conf_json_copy(path);
    }

    if (strcmp(type, "system") == 0) {
        char hp[512], tp[512];
        snprintf(hp, sizeof(hp), "%s/etc/hostname", prefix);
        snprintf(tp, sizeof(tp), "%s/etc/TZ", prefix);
        char *host = yi_conf_read_trimmed(hp);
        char *tz = yi_conf_read_trimmed(tp);
        print_kv_raw("HOSTNAME", host);
        print_kv_raw("TIMEZONE", tz);
        free(host);
        free(tz);
    } else if (strcmp(type, "camera") == 0) {
        char *homever = yi_conf_read_trimmed("/home/homever");
        print_kv_raw("HOMEVER", homever);
        free(homever);
    }

    printf("\"NULL\":\"NULL\"\n}");
    return 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    const char *prog = argv[0];
    const char *slash = strrchr(prog, '/');
    if (slash != NULL) {
        prog = slash + 1;
    }
    if (strcmp(prog, "get_configs.sh") == 0) {
        return cgi_get_configs();
    }
    json_error();
    return 0;
}
