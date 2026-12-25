/*
 * yi-cgi - compiled CGI handlers for the yi-hack web UI.
 *
 * Installed under the original script names in www/cgi-bin; dispatches on
 * basename(argv[0]):
 *   get_configs.sh   JSON dump of one configuration file
 *   links.sh         stream/snapshot URL list
 *   service.sh       service start/stop/status (status answered in-process)
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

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
 * Same result as cut -d SEP -f IDX (1-based) on a single line:
 * if the line contains no separator, the whole line is returned.
 */
static void cut_field(const char *line, char sep, int idx, char *out, size_t n)
{
    const char *p = line;
    int field = 1;
    if (strchr(line, sep) == NULL) {
        snprintf(out, n, "%s", line);
        return;
    }
    while (field < idx) {
        const char *q = strchr(p, sep);
        if (q == NULL) {
            out[0] = '\0';
            return;
        }
        p = q + 1;
        field++;
    }
    const char *end = strchr(p, sep);
    size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
    if (len >= n) {
        len = n - 1;
    }
    memcpy(out, p, len);
    out[len] = '\0';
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

/* Value of KEY in a .conf file (malloc'd, NULL when absent). */
static char *conf_lookup(const char *path, const char *key)
{
    char *buf = yi_conf_slurp(path, NULL);
    if (buf == NULL) {
        return NULL;
    }
    char *result = NULL;
    const char *p = buf;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t llen = nl != NULL ? (size_t)(nl - p) : strlen(p);
        if (yi_conf_line_key(p, llen, key, strlen(key))) {
            size_t vlen = 0;
            const char *v = yi_conf_line_value(p, llen, &vlen);
            if (v != NULL) {
                result = malloc(vlen + 1);
                if (result != NULL) {
                    memcpy(result, v, vlen);
                    result[vlen] = '\0';
                }
            }
            break;
        }
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
    free(buf);
    return result;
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

static void copy_str(char *dst, size_t n, const char *src)
{
    size_t l = strlen(src);
    if (l >= n) {
        l = n - 1;
    }
    memcpy(dst, src, l);
    dst[l] = '\0';
}

/* IPv4 address of an interface as ifconfig reports it, or "". */
static const char *local_ip(const char *ifname)
{
    static char buf[64];
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct ifreq ifr;
    buf[0] = '\0';
    if (fd < 0) {
        return buf;
    }
    memset(&ifr, 0, sizeof(ifr));
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ifname);
    if (ioctl(fd, SIOCGIFADDR, &ifr) == 0) {
        struct sockaddr_in *sin = (struct sockaddr_in *)&ifr.ifr_addr;
        snprintf(buf, sizeof(buf), "%s", inet_ntoa(sin->sin_addr));
    }
    close(fd);
    return buf;
}

/* Same as the shell case: empty or non-digit falls back to def. */
static int port_value(const char *val, int def)
{
    if (val == NULL || val[0] == '\0') {
        return def;
    }
    for (const char *p = val; *p != '\0'; p++) {
        if (!isdigit((unsigned char)*p)) {
            return def;
        }
    }
    int n = atoi(val);
    return n > 0 ? n : def;
}

static int cgi_links(void)
{
    const char *prefix = prefix_getenv();
    char path[512];
    snprintf(path, sizeof(path), "%s/etc/system.conf", prefix);

    char *v_rtsp = conf_lookup(path, "RTSP");
    char *v_port = conf_lookup(path, "RTSP_PORT");
    char *v_httpd = conf_lookup(path, "HTTPD_PORT");
    char *v_stream = conf_lookup(path, "RTSP_STREAM");
    char *v_audio = conf_lookup(path, "RTSP_AUDIO");

    int rtsp_port = port_value(v_port, 554);
    int httpd_port = port_value(v_httpd, 8080);
    const char *ip = local_ip("wlan0");
    char d_rtsp[16] = "", d_httpd[16] = "";
    if (rtsp_port != 554) {
        snprintf(d_rtsp, sizeof(d_rtsp), ":%d", rtsp_port);
    }
    if (httpd_port != 80) {
        snprintf(d_httpd, sizeof(d_httpd), ":%d", httpd_port);
    }

    printf("Content-type: application/json\r\n\r\n{\n");
    if (v_rtsp != NULL && strcmp(v_rtsp, "yes") == 0) {
        const char *stream = v_stream != NULL ? v_stream : "";
        if (strcmp(stream, "low") == 0) {
            printf("\"low_res_stream\":\"rtsp://%s%s/ch0_1.h264\",\n", ip, d_rtsp);
        } else if (strcmp(stream, "high") == 0) {
            printf("\"high_res_stream\":\"rtsp://%s%s/ch0_0.h264\",\n", ip, d_rtsp);
        } else if (strcmp(stream, "both") == 0) {
            printf("\"low_res_stream\":\"rtsp://%s%s/ch0_1.h264\",\n", ip, d_rtsp);
            printf("\"high_res_stream\":\"rtsp://%s%s/ch0_0.h264\",\n", ip, d_rtsp);
        }
        if (v_audio == NULL ||
            (strcmp(v_audio, "no") != 0 && strcmp(v_audio, "none") != 0)) {
            printf("\"audio_stream\":\"rtsp://%s%s/ch0_2.h264\",\n", ip, d_rtsp);
        }
    }
    printf("\"low_res_snapshot\":\"http://%s%s/cgi-bin/snapshot.sh?res=low&watermark=yes\",\n",
           ip, d_httpd);
    printf("\"high_res_snapshot\":\"http://%s%s/cgi-bin/snapshot.sh?res=high&watermark=yes\"\n",
           ip, d_httpd);
    printf("}");

    free(v_rtsp);
    free(v_port);
    free(v_httpd);
    free(v_stream);
    free(v_audio);
    return 0;
}

/* True when a process's comm or any argv string contains needle (ps|grep). */
static int proc_contains(const char *needle)
{
    const char *root = getenv("YI_PROC_ROOT");
    char dir[512];
    if (root == NULL) {
        root = "";
    }
    snprintf(dir, sizeof(dir), "%s/proc", root);
    DIR *d = opendir(dir);
    if (d == NULL) {
        return 0;
    }
    int found = 0;
    struct dirent *e;
    while (!found && (e = readdir(d)) != NULL) {
        if (!isdigit((unsigned char)e->d_name[0])) {
            continue;
        }
        char p[1024];
        char buf[4096];
        snprintf(p, sizeof(p), "%s/%s/comm", dir, e->d_name);
        FILE *f = fopen(p, "r");
        if (f != NULL) {
            if (fgets(buf, sizeof(buf), f) != NULL && strstr(buf, needle) != NULL) {
                found = 1;
            }
            fclose(f);
        }
        if (found) {
            break;
        }
        snprintf(p, sizeof(p), "%s/%s/cmdline", dir, e->d_name);
        f = fopen(p, "r");
        if (f != NULL) {
            size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            buf[n] = '\0';
            char *arg = buf;
            while (arg < buf + n) {
                if (strstr(arg, needle) != NULL) {
                    found = 1;
                    break;
                }
                arg += strlen(arg) + 1;
            }
        }
    }
    closedir(d);
    return found;
}

/* p1/p2 NULL means the wrapper did not pass that parameter for this name. */
static void run_service_script(const char *prefix, const char *name,
                               const char *action, const char *p1, const char *p2)
{
    char script[512];
    snprintf(script, sizeof(script), "%s/script/service.sh", prefix);
    pid_t pid = fork();
    if (pid == 0) {
        char *argv[6];
        int n = 0;
        argv[n++] = script;
        argv[n++] = (char *)name;
        argv[n++] = (char *)action;
        if (p2 != NULL) {
            argv[n++] = (char *)p1;
            argv[n++] = (char *)p2;
        } else if (p1 != NULL) {
            argv[n++] = (char *)p1;
        }
        argv[n] = NULL;
        execv(script, argv);
        _exit(127);
    }
    if (pid > 0) {
        int status;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) { }
    }
}

static int cgi_service(void)
{
    const char *q = getenv("QUERY_STRING");
    if (bad_query(q)) {
        printf("Content-type: application/json\r\n\r\n");
        printf("{\n\"error\":\"true\"\n}");
        return 0;
    }
    if (q == NULL) {
        q = "";
    }

    char name[128] = "none", action[128] = "none";
    char p1[128] = "none", p2[128] = "none";
    for (int i = 1; i <= 4; i++) {
        char field[512], key[256], val[256];
        cut_field(q, '&', i, field, sizeof(field));
        cut_field(field, '=', 1, key, sizeof(key));
        cut_field(field, '=', 2, val, sizeof(val));
        if (strcmp(key, "name") == 0) {
            copy_str(name, sizeof(name), val);
        } else if (strcmp(key, "action") == 0) {
            copy_str(action, sizeof(action), val);
        } else if (strcmp(key, "param1") == 0) {
            copy_str(p1, sizeof(p1), val);
        } else if (strcmp(key, "param2") == 0) {
            copy_str(p2, sizeof(p2), val);
        }
    }

    const char *prefix = prefix_getenv();
    if (strcmp(action, "status") == 0) {
        const char *proc = NULL;
        if (strcmp(name, "rtsp") == 0) {
            proc = "rRTSPServer";
        } else if (strcmp(name, "onvif") == 0) {
            proc = "onvif_notify_server";
        } else if (strcmp(name, "wsdd") == 0) {
            proc = "wsd_simple_server";
        } else if (strcmp(name, "ftpd") == 0) {
            proc = "ftpd";
        } else if (strcmp(name, "mqtt") == 0) {
            proc = "mqttv4";
        } else if (strcmp(name, "mqtt-config") == 0) {
            proc = "mqtt-config";
        } else if (strcmp(name, "mp4record") == 0) {
            proc = "mp4record";
        }
        printf("Content-type: application/json\r\n\r\n{\n");
        if (proc != NULL) {
            printf("\"status\": \"%s\"\n", proc_contains(proc) ? "started" : "stopped");
        }
        printf("}");
        return 0;
    }

    if (strcmp(action, "start") == 0) {
        if (strcmp(name, "rtsp") == 0 || strcmp(name, "onvif") == 0) {
            run_service_script(prefix, name, action, p1, p2);
        } else if (strcmp(name, "ftpd") == 0) {
            run_service_script(prefix, name, action, p1, NULL);
        } else if (strcmp(name, "wsdd") == 0 || strcmp(name, "mqtt") == 0 ||
                   strcmp(name, "mqtt-config") == 0 ||
                   strcmp(name, "mp4record") == 0 || strcmp(name, "all") == 0) {
            run_service_script(prefix, name, action, NULL, NULL);
        }
    } else if (strcmp(action, "stop") == 0) {
        if (strcmp(name, "rtsp") == 0 || strcmp(name, "onvif") == 0 ||
            strcmp(name, "wsdd") == 0 || strcmp(name, "ftpd") == 0 ||
            strcmp(name, "mqtt-config") == 0 || strcmp(name, "mqtt") == 0 ||
            strcmp(name, "mp4record") == 0 || strcmp(name, "all") == 0) {
            run_service_script(prefix, name, action, NULL, NULL);
        }
    }
    printf("Content-type: application/json\r\n\r\n{\n}");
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
    if (strcmp(prog, "links.sh") == 0) {
        return cgi_links();
    }
    if (strcmp(prog, "service.sh") == 0) {
        return cgi_service();
    }
    json_error();
    return 0;
}
