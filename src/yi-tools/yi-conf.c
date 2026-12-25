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
 *
 * Build (target): arm-linux-gnueabihf-gcc -std=gnu99 -Os -ffunction-sections
 *                 -fdata-sections -Wl,--gc-sections -o yi-conf yi-conf.c
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DEFAULT_CONF "/home/yi-hack/etc/system.conf"
#define MAX_CONF     (256 * 1024)

static const char *g_prog = "yi-conf";

static void die(const char *msg)
{
    fprintf(stderr, "%s: %s: %s\n", g_prog, msg, strerror(errno));
    exit(2);
}

static char *slurp(const char *path, size_t *len)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return NULL;
    }
    size_t cap = 8192, n = 0;
    char *buf = malloc(cap + 1);
    if (buf == NULL) {
        close(fd);
        return NULL;
    }
    for (;;) {
        if (n == cap) {
            if (cap >= MAX_CONF) {
                free(buf);
                close(fd);
                errno = EFBIG;
                return NULL;
            }
            cap *= 2;
            char *nb = realloc(buf, cap + 1);
            if (nb == NULL) {
                free(buf);
                close(fd);
                return NULL;
            }
            buf = nb;
        }
        ssize_t r = read(fd, buf + n, cap - n);
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            free(buf);
            close(fd);
            return NULL;
        }
        if (r == 0) {
            break;
        }
        n += (size_t)r;
    }
    close(fd);
    buf[n] = '\0';
    if (len != NULL) {
        *len = n;
    }
    return buf;
}

/* Exact key match: the line starts with KEY, optionally spaces, then '='. */
static int line_key(const char *line, size_t llen, const char *key, size_t klen)
{
    if (llen < klen + 1 || strncmp(line, key, klen) != 0) {
        return 0;
    }
    size_t i = klen;
    while (i < llen && (line[i] == ' ' || line[i] == '\t')) {
        i++;
    }
    return i < llen && line[i] == '=';
}

/* Returns pointer to the value and its length (trailing CR/LF stripped). */
static const char *line_value(const char *line, size_t llen, size_t *vlen)
{
    const char *eq = memchr(line, '=', llen);
    if (eq == NULL) {
        return NULL;
    }
    const char *v = eq + 1;
    size_t n = llen - (size_t)(v - line);
    while (n > 0 && (v[n - 1] == '\n' || v[n - 1] == '\r')) {
        n--;
    }
    *vlen = n;
    return v;
}

static int cmd_get(const char *key, const char *path)
{
    char *buf = slurp(path, NULL);
    if (buf == NULL) {
        return 1;               /* missing file: behave like empty grep output */
    }
    const char *p = buf;
    int rc = 0;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t llen = nl != NULL ? (size_t)(nl - p) : strlen(p);
        if (line_key(p, llen, key, strlen(key))) {
            size_t vlen = 0;
            const char *v = line_value(p, llen, &vlen);
            if (v != NULL) {
                fwrite(v, 1, vlen, stdout);
            }
            fputc('\n', stdout);
            rc = 0;
            break;
        }
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
    free(buf);
    return rc;
}

static int cmd_set(const char *key, const char *value, const char *path)
{
    size_t len = 0;
    char *buf = slurp(path, &len);
    if (buf == NULL) {
        die("cannot read config");
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        die("stat");
    }
    char *nb = malloc(len + strlen(key) + strlen(value) + 3);
    if (nb == NULL) {
        die("out of memory");
    }
    size_t out = 0;
    int found = 0;
    const char *p = buf;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t llen = nl != NULL ? (size_t)(nl - p) : strlen(p);
        if (!found && line_key(p, llen, key, strlen(key))) {
            out += (size_t)snprintf(nb + out, strlen(key) + strlen(value) + 3,
                                    "%s=%s", key, value);
            nb[out++] = '\n';
            found = 1;
        } else {
            memcpy(nb + out, p, llen);
            out += llen;
            if (nl != NULL) {
                nb[out++] = '\n';
            }
        }
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
    if (!found) {
        /* Match sed -i: an absent key is left absent. */
        free(nb);
        free(buf);
        fprintf(stderr, "%s: key %s not found in %s\n", g_prog, key, path);
        return 1;
    }
    char tmp[512];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp.%ld", path, (long)getpid()) >= (int)sizeof(tmp)) {
        die("path too long");
    }
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, st.st_mode & 0777);
    if (fd < 0) {
        die("cannot create temp file");
    }
    size_t off = 0;
    while (off < out) {
        ssize_t w = write(fd, nb + off, out - off);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) {
                continue;
            }
            close(fd);
            unlink(tmp);
            die("write");
        }
        off += (size_t)w;
    }
    if (fsync(fd) != 0 || close(fd) != 0 || rename(tmp, path) != 0) {
        unlink(tmp);
        die("cannot replace config");
    }
    free(nb);
    free(buf);
    return 0;
}

static void json_escaped(const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (c == '"' || c == '\\') {
            fputc('\\', stdout);
            fputc(c, stdout);
        } else if (c == '\n' || c == '\r') {
            /* line terminators never reach here */
        } else {
            fputc(c, stdout);
        }
    }
}

/* Same body get_configs.sh produces with its sed: skip comments/blanks. */
static int cmd_json(const char *path)
{
    char *buf = slurp(path, NULL);
    if (buf == NULL) {
        return 1;
    }
    const char *p = buf;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t llen = nl != NULL ? (size_t)(nl - p) : strlen(p);
        while (llen > 0 && p[llen - 1] == '\r') {
            llen--;
        }
        const char *eq = memchr(p, '=', llen);
        if (llen > 0 && p[0] != '#' && eq != NULL) {
            size_t klen = (size_t)(eq - p);
            size_t vlen = 0;
            const char *v = line_value(p, llen, &vlen);
            fputc('"', stdout);
            json_escaped(p, klen);
            fputs("\":\"", stdout);
            json_escaped(v, vlen);
            fputs("\",\n", stdout);
        }
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
    free(buf);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s get|set|json ...\n", g_prog);
        return 2;
    }
    if (strcmp(argv[1], "get") == 0 && (argc == 3 || argc == 4)) {
        return cmd_get(argv[2], argc == 4 ? argv[3] : DEFAULT_CONF);
    }
    if (strcmp(argv[1], "set") == 0 && (argc == 4 || argc == 5)) {
        return cmd_set(argv[2], argv[3], argc == 5 ? argv[4] : DEFAULT_CONF);
    }
    if (strcmp(argv[1], "json") == 0 && argc == 3) {
        return cmd_json(argv[2]);
    }
    fprintf(stderr, "usage: %s get <key> [file] | set <key> <value> [file] | json <file>\n", g_prog);
    return 2;
}
