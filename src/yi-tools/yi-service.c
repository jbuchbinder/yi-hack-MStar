/*
 * yi-service - compiled replacement for script/service.sh.
 *
 * Usage: yi-service <name> <action> [param1] [param2]
 *   names:   rtsp onvif wsdd ftpd mqtt mqtt-config mp4record all
 *   actions: start stop status
 *
 * Reproduces the argument handling and configuration-derived command lines of
 * the shell script without invoking sh/grep/cut for every config read and
 * without forking external helpers for status or killall.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static const char *g_prefix = "/home/yi-hack";

struct state {
    char version[64];
    char model[64];
    char serial[64];
    char hw_id[32];
    char tz_tmp[128];
    char username[128];
    char password[128];
    char onvif_userpwd[512];
    char rtsp_userpwd[512];
    char rtsp_port[16];
    char httpd_port[16];
    char d_rtsp[32];
    char d_httpd[32];
    char rtsp_daemon[64];
    char rtsp_audio[32];
    char nr_level[64];
    char onvif_audio_encoder[128];
    char onvif_audio_decoder[128];
    char hg2_audio[16];
    char rtsp_audio_option[80];
    char p_rtsp_port[32];
    char rtsp_user[160];
    char rtsp_password[160];
    char nr_option[80];
    char rtsp_res[16];
    char rtsp_alt[32];
    char rtsp_use_slot[48];
    char onvif_audio_bc[64];
    char rtsp_audio_bc[80];
    char onvif_media2[4];
    char onvif_imaging[4];
    char onvif_empty_if_unknown[4];
    char onvif_fault_if_unknown[4];
    char onvif_fault_if_set[4];
    char onvif_synology[4];
};

static struct state st;

static void copy_str(char *dst, size_t n, const char *src)
{
    size_t l = strlen(src);
    if (l >= n) {
        l = n - 1;
    }
    memcpy(dst, src, l);
    dst[l] = '\0';
}

static char *read_trimmed(const char *path)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long sz = ftell(f);
    if (sz < 0 || sz > 1024 * 1024) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    char *buf = malloc((size_t)sz + 1);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
        buf[--n] = '\0';
    }
    return buf;
}

static void get_config(const char *key, char *out, size_t n)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/etc/system.conf", g_prefix);
    out[0] = '\0';
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return;
    }
    char line[1024];
    size_t klen = strlen(key);
    while (fgets(line, sizeof(line), f) != NULL) {
        if (strncmp(line, key, klen) == 0 && line[klen] == '=') {
            char *v = line + klen + 1;
            size_t l = strlen(v);
            while (l > 0 && (v[l - 1] == '\n' || v[l - 1] == '\r')) {
                v[--l] = '\0';
            }
            copy_str(out, n, v);
            break;
        }
    }
    fclose(f);
}

static int cfg_is(const char *key, const char *value)
{
    char buf[256];
    get_config(key, buf, sizeof(buf));
    return strcmp(buf, value) == 0;
}

/* dd status=none bs=1 count=N skip=OFF if=/tmp/mmap.info | tr \0 0 | cut -c1-M */
static void read_mmap_field(char *out, size_t n, long skip, int len)
{
    out[0] = '\0';
    const char *path = "/tmp/mmap.info";
    const char *root = getenv("YI_PROC_ROOT");
    char full[1024];
    if (root != NULL) {
        snprintf(full, sizeof(full), "%s/tmp/mmap.info", root);
        path = full;
    }
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }
    if (fseek(f, skip, SEEK_SET) != 0) {
        fclose(f);
        return;
    }
    unsigned char buf[64];
    size_t got = fread(buf, 1, (size_t)len, f);
    fclose(f);
    if (got == 0) {
        return;
    }
    if (got >= n) {
        got = n - 1;
    }
    for (size_t i = 0; i < got; i++) {
        out[i] = buf[i] == '\0' ? '0' : (char)buf[i];
    }
    out[got] = '\0';
}

static void init_config(void)
{
    char p[1024];
    char *v;

    snprintf(p, sizeof(p), "%s/version", g_prefix);
    v = read_trimmed(p);
    if (v != NULL) {
        copy_str(st.version, sizeof(st.version), v);
        free(v);
    }
    snprintf(p, sizeof(p), "%s/model_suffix", g_prefix);
    v = read_trimmed(p);
    if (v != NULL) {
        copy_str(st.model, sizeof(st.model), v);
        free(v);
    }
    if (strcmp(st.model, "y23") == 0) {
        read_mmap_field(st.serial, sizeof(st.serial), 592, 20);
    } else {
        read_mmap_field(st.serial, sizeof(st.serial), 661, 20);
    }
    read_mmap_field(st.hw_id, sizeof(st.hw_id), 661, 4);

    snprintf(p, sizeof(p), "%s/etc/TZ", g_prefix);
    v = read_trimmed(p);
    if (v != NULL) {
        copy_str(st.tz_tmp, sizeof(st.tz_tmp), v);
        free(v);
    }

    get_config("USERNAME", st.username, sizeof(st.username));
    if (st.username[0] != '\0') {
        get_config("PASSWORD", st.password, sizeof(st.password));
        snprintf(st.onvif_userpwd, sizeof(st.onvif_userpwd), "user=%s\npassword=%s",
                 st.username, st.password);
        snprintf(st.rtsp_userpwd, sizeof(st.rtsp_userpwd), "%s:%s@",
                 st.username, st.password);
    }

    char port[32];
    get_config("RTSP_PORT", port, sizeof(port));
    int digits = port[0] != '\0';
    for (const char *c = port; *c; c++) {
        if (!isdigit((unsigned char)*c)) {
            digits = 0;
        }
    }
    copy_str(st.rtsp_port, sizeof(st.rtsp_port), digits ? port : "554");
    get_config("HTTPD_PORT", port, sizeof(port));
    digits = port[0] != '\0';
    for (const char *c = port; *c; c++) {
        if (!isdigit((unsigned char)*c)) {
            digits = 0;
        }
    }
    copy_str(st.httpd_port, sizeof(st.httpd_port), digits ? port : "80");
    if (strcmp(st.rtsp_port, "554") != 0) {
        snprintf(st.d_rtsp, sizeof(st.d_rtsp), ":%s", st.rtsp_port);
    }
    if (strcmp(st.httpd_port, "80") != 0) {
        snprintf(st.d_httpd, sizeof(st.d_httpd), ":%s", st.httpd_port);
    }

    char alt[32];
    get_config("RTSP_ALT", alt, sizeof(alt));
    if (cfg_is("RTSP", "yes")) {
        if (strcmp(alt, "alternative") == 0) {
            copy_str(st.rtsp_daemon, sizeof(st.rtsp_daemon), "rtsp_server_yi");
        } else if (strcmp(alt, "go2rtc") == 0) {
            if (access("/tmp/sd/yi-hack/bin/go2rtc", F_OK) == 0) {
                copy_str(st.rtsp_daemon, sizeof(st.rtsp_daemon), "go2rtc");
            } else {
                copy_str(st.rtsp_daemon, sizeof(st.rtsp_daemon), "rRTSPServer");
            }
        } else {
            copy_str(st.rtsp_daemon, sizeof(st.rtsp_daemon), "rRTSPServer");
        }

        get_config("RTSP_AUDIO", st.rtsp_audio, sizeof(st.rtsp_audio));
        get_config("RTSP_AUDIO_NR_LEVEL", st.nr_level, sizeof(st.nr_level));
        if (strcmp(st.rtsp_audio, "aac") == 0) {
            if (strcmp(alt, "alternative") == 0) {
                copy_str(st.rtsp_audio, sizeof(st.rtsp_audio), "alaw");
                copy_str(st.onvif_audio_encoder, sizeof(st.onvif_audio_encoder),
                         "audio_encoder=alaw");
                st.nr_level[0] = '\0';
            } else {
                copy_str(st.onvif_audio_encoder, sizeof(st.onvif_audio_encoder),
                         "audio_encoder=aac");
            }
            copy_str(st.hg2_audio, sizeof(st.hg2_audio), "-a");
        } else if (strcmp(st.rtsp_audio, "pcm") == 0) {
            copy_str(st.onvif_audio_encoder, sizeof(st.onvif_audio_encoder),
                     "audio_encoder=none");
        } else if (strcmp(st.rtsp_audio, "none") == 0 ||
                   strcmp(st.rtsp_audio, "no") == 0) {
            copy_str(st.rtsp_audio, sizeof(st.rtsp_audio), "no");
            copy_str(st.onvif_audio_encoder, sizeof(st.onvif_audio_encoder),
                     "audio_encoder=none");
        } else {
            snprintf(st.onvif_audio_encoder, sizeof(st.onvif_audio_encoder),
                     "audio_encoder=%s", st.rtsp_audio);
        }
        if (st.rtsp_audio[0] != '\0') {
            snprintf(st.rtsp_audio_option, sizeof(st.rtsp_audio_option), "-a %s",
                     st.rtsp_audio);
        }
        if (st.rtsp_port[0] != '\0') {
            snprintf(st.p_rtsp_port, sizeof(st.p_rtsp_port), "-p %s", st.rtsp_port);
        }
        if (st.username[0] != '\0') {
            snprintf(st.rtsp_user, sizeof(st.rtsp_user), "-u %s", st.username);
        }
        if (st.password[0] != '\0') {
            snprintf(st.rtsp_password, sizeof(st.rtsp_password), "-w %s", st.password);
        }
        if (st.nr_level[0] != '\0') {
            snprintf(st.nr_option, sizeof(st.nr_option), "-n %s", st.nr_level);
        }
        get_config("RTSP_STREAM", st.rtsp_res, sizeof(st.rtsp_res));
        copy_str(st.rtsp_alt, sizeof(st.rtsp_alt), alt);
        if (cfg_is("RTSP_USE_SLOT", "yes")) {
            copy_str(st.rtsp_use_slot, sizeof(st.rtsp_use_slot), "-S -2");
        }
    }

    get_config("ONVIF_AUDIO_BC", st.onvif_audio_bc, sizeof(st.onvif_audio_bc));
    if (st.onvif_audio_bc[0] != '\0') {
        snprintf(st.onvif_audio_decoder, sizeof(st.onvif_audio_decoder),
                 "audio_decoder=%s", st.onvif_audio_bc);
        if (strcmp(st.onvif_audio_bc, "NONE") != 0 &&
            strcmp(st.onvif_audio_bc, "none") != 0) {
            if (strcmp(st.onvif_audio_bc, "G711") == 0) {
                copy_str(st.rtsp_audio_bc, sizeof(st.rtsp_audio_bc), "-b ulaw");
            } else {
                snprintf(st.rtsp_audio_bc, sizeof(st.rtsp_audio_bc), "-b %s",
                         st.onvif_audio_bc);
            }
        }
    } else {
        copy_str(st.onvif_audio_bc, sizeof(st.onvif_audio_bc), "none");
        copy_str(st.onvif_audio_decoder, sizeof(st.onvif_audio_decoder),
                 "audio_decoder=none");
    }
    copy_str(st.onvif_media2, sizeof(st.onvif_media2),
             cfg_is("ONVIF_ENABLE_MEDIA2", "yes") ? "1" : "0");
    copy_str(st.onvif_imaging, sizeof(st.onvif_imaging),
             cfg_is("ONVIF_ENABLE_IMAGING", "yes") ? "1" : "0");
    copy_str(st.onvif_empty_if_unknown, sizeof(st.onvif_empty_if_unknown),
             cfg_is("ONVIF_EMPTY_IF_UNKNOWN", "yes") ? "1" : "0");
    copy_str(st.onvif_fault_if_unknown, sizeof(st.onvif_fault_if_unknown),
             cfg_is("ONVIF_FAULT_IF_UNKNOWN", "yes") ? "1" : "0");
    copy_str(st.onvif_fault_if_set, sizeof(st.onvif_fault_if_set),
             cfg_is("ONVIF_FAULT_IF_SET", "yes") ? "1" : "0");
    copy_str(st.onvif_synology, sizeof(st.onvif_synology),
             cfg_is("ONVIF_SYNOLOGY_NVR", "yes") ? "1" : "0");
}

/* ---- process spawning / scanning ---- */

/*
 * Spawn a command. Each parts[] entry is split on whitespace like unquoted
 * shell variables expand. bg=1 does not wait; stdout_null redirects stdout.
 */
static pid_t spawn_cmd(int bg, int stdout_null, const char *tz_env,
                       const char *extra_env, const char *extra_val,
                       const char *const parts[])
{
    char buf[4096];
    char *argv[128];
    int argc = 0;
    size_t len = 0;
    for (int i = 0; parts[i] != NULL && len + 2 < sizeof(buf); i++) {
        size_t pl = strlen(parts[i]);
        if (pl == 0) {
            continue;
        }
        if (len > 0) {
            buf[len++] = ' ';
        }
        if (len + pl >= sizeof(buf) - 1) {
            pl = sizeof(buf) - len - 2;
        }
        memcpy(buf + len, parts[i], pl);
        len += pl;
    }
    buf[len] = '\0';
    char *p = buf;
    while (*p != '\0' && argc < 127) {
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        argv[argc++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t') {
            p++;
        }
        if (*p != '\0') {
            *p++ = '\0';
        }
    }
    argv[argc] = NULL;
    if (argc == 0) {
        return -1;
    }
    pid_t pid = fork();
    if (pid == 0) {
        if (stdout_null) {
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) {
                dup2(dn, STDOUT_FILENO);
                if (dn > 2) {
                    close(dn);
                }
            }
        }
        if (tz_env != NULL) {
            setenv("TZ", tz_env, 1);
        }
        if (extra_env != NULL && extra_val != NULL) {
            setenv(extra_env, extra_val, 1);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    if (pid > 0 && !bg) {
        int status;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) { }
    }
    return pid;
}

static const char *proc_root(void)
{
    const char *r = getenv("YI_PROC_ROOT");
    return r != NULL ? r : "";
}

static int proc_scan(const char *needle, int exact,
                     int (*cb)(pid_t, const char *, const char *, void *), void *ud)
{
    char dir[512];
    snprintf(dir, sizeof(dir), "%s/proc", proc_root());
    DIR *d = opendir(dir);
    if (d == NULL) {
        return 0;
    }
    int hits = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!isdigit((unsigned char)e->d_name[0])) {
            continue;
        }
        pid_t pid = (pid_t)atoi(e->d_name);
        char path[1024];
        char comm[64] = "", arg0[512] = "";
        snprintf(path, sizeof(path), "%s/%s/comm", dir, e->d_name);
        FILE *f = fopen(path, "r");
        if (f != NULL) {
            if (fgets(comm, sizeof(comm), f) != NULL) {
                comm[strcspn(comm, "\r\n")] = '\0';
            }
            fclose(f);
        }
        snprintf(path, sizeof(path), "%s/%s/cmdline", dir, e->d_name);
        f = fopen(path, "r");
        if (f != NULL) {
            size_t n = fread(arg0, 1, sizeof(arg0) - 1, f);
            fclose(f);
            arg0[n] = '\0';
        }
        const char *base = strrchr(arg0, '/');
        base = base != NULL ? base + 1 : arg0;
        int match;
        if (needle == NULL) {
            match = 0;
        } else if (exact) {
            match = strcmp(comm, needle) == 0 || strcmp(base, needle) == 0;
        } else {
            char *cmd = NULL;
            snprintf(path, sizeof(path), "%s/%s/cmdline", dir, e->d_name);
            f = fopen(path, "r");
            if (f != NULL) {
                cmd = malloc(4096);
                if (cmd != NULL) {
                    size_t n = fread(cmd, 1, 4095, f);
                    cmd[n] = '\0';
                    for (size_t i = 0; i < n; i++) {
                        if (cmd[i] == '\0') {
                            cmd[i] = ' ';
                        }
                    }
                }
                fclose(f);
            }
            match = (strstr(comm, needle) != NULL) ||
                    (cmd != NULL && strstr(cmd, needle) != NULL);
            free(cmd);
        }
        if (match) {
            hits++;
            if (cb != NULL) {
                cb(pid, comm, base, ud);
            }
        }
    }
    closedir(d);
    return hits;
}

static int kill_cb(pid_t pid, const char *comm, const char *base, void *ud)
{
    (void)comm;
    (void)base;
    (void)ud;
    if (pid != getpid() && pid > 1) {
        kill(pid, SIGTERM);
    }
    return 0;
}

static void killall_name(const char *name)
{
    proc_scan(name, 1, kill_cb, NULL);
}

static int watchdog_running(void)
{
    return proc_scan("wd.sh", 0, NULL, NULL) > 0 ||
           proc_scan("yi-watchdog", 0, NULL, NULL) > 0;
}

static void start_watchdog(void)
{
    if (watchdog_running()) {
        return;
    }
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        sleep(30);
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, STDOUT_FILENO);
            if (dn > 2) {
                close(dn);
            }
        }
        char path[1024];
        snprintf(path, sizeof(path), "%s/script/wd.sh", g_prefix);
        char *argv[2];
        argv[0] = path;
        argv[1] = NULL;
        execv(path, argv);
        _exit(127);
    }
}

/* ---- rtsp ---- */

static void start_rtsp(const char *p1, const char *p2)
{
    if (strcmp(p1, "low") == 0 || strcmp(p1, "high") == 0 ||
        strcmp(p1, "both") == 0) {
        copy_str(st.rtsp_res, sizeof(st.rtsp_res), p1);
    }
    if (strcmp(p2, "no") == 0 || strcmp(p2, "yes") == 0 ||
        strcmp(p2, "alaw") == 0 || strcmp(p2, "ulaw") == 0 ||
        strcmp(p2, "pcm") == 0 || strcmp(p2, "aac") == 0) {
        copy_str(st.rtsp_audio, sizeof(st.rtsp_audio), p2);
        snprintf(st.rtsp_audio_option, sizeof(st.rtsp_audio_option), "-a %s", p2);
    }

    char grab_l[128], grab_h[128];
    if (st.rtsp_use_slot[0] == '\0') {
        copy_str(grab_l, sizeof(grab_l), "h264grabber_l");
        copy_str(grab_h, sizeof(grab_h), "h264grabber_h");
    } else {
        snprintf(grab_l, sizeof(grab_l), "h264grabber2_l %s", st.rtsp_use_slot);
        snprintf(grab_h, sizeof(grab_h), "h264grabber2_h %s", st.rtsp_use_slot);
    }

    if (strcmp(st.rtsp_alt, "go2rtc") == 0) {
        FILE *f = fopen("/tmp/go2rtc.yaml", "w");
        if (f != NULL) {
            fprintf(f, "streams:\n");
            if (strcmp(st.rtsp_res, "high") == 0 || strcmp(st.rtsp_res, "both") == 0) {
                fprintf(f, "  ch0_0.h264:\n");
                fprintf(f, "    - exec:%s -m %s -r high#killsignal=15#killtimeout=5#backchannel=0\n",
                        grab_h, st.model);
            }
            if (strcmp(st.rtsp_res, "low") == 0 || strcmp(st.rtsp_res, "both") == 0) {
                fprintf(f, "  ch0_1.h264:\n");
                fprintf(f, "    - exec:%s -m %s -r low#killsignal=15#killtimeout=5#backchannel=0\n",
                        grab_l, st.model);
            }
            fprintf(f, "\napi:\n  listen: \"\"\n");
            fprintf(f, "\nwebrtc:\n  listen: \"\"\n");
            fprintf(f, "\nrtsp:\n  listen: \":%s\"\n", st.rtsp_port);
            if (st.username[0] != '\0') {
                fprintf(f, "  username: \"%s\"\n", st.username);
                fprintf(f, "  password: \"%s\"\n", st.password);
            }
            fclose(f);
        }
        const char *parts[] = { "/tmp/sd/yi-hack/bin/go2rtc", "-c", "/tmp/go2rtc.yaml",
                                "-d", NULL };
        spawn_cmd(0, 0, NULL, "GOMEMLIMIT", "4MiB", parts);
        return;
    }

    if (strcmp(st.rtsp_alt, "alternative") == 0) {
        char *cl = read_trimmed("/tmp/lowres");
        char *ch = read_trimmed("/tmp/highres");
        char codec_low[64] = "", codec_high[64] = "";
        if (cl != NULL && cl[0] != '\0') {
            snprintf(codec_low, sizeof(codec_low), "-c %s", cl);
        }
        if (ch != NULL && ch[0] != '\0') {
            snprintf(codec_high, sizeof(codec_high), "-C %s", ch);
        }
        free(cl);
        free(ch);

        const char *g_al_low[] = { grab_l, "-m", st.model, "-r", "low", "-f", NULL };
        const char *g_al_high[] = { grab_h, "-m", st.model, "-r", "high", "-f", NULL };
        if (strcmp(st.rtsp_res, "low") == 0) {
            spawn_cmd(1, 0, NULL, NULL, NULL, g_al_low);
            sleep(1);
            const char *d[] = { st.rtsp_daemon, "-m", st.model, "-r", "low",
                                codec_low, st.rtsp_audio_option, st.p_rtsp_port,
                                st.rtsp_user, st.rtsp_password, st.rtsp_audio_bc,
                                st.nr_option, NULL };
            spawn_cmd(1, 1, NULL, NULL, NULL, d);
        } else if (strcmp(st.rtsp_res, "high") == 0) {
            spawn_cmd(1, 0, NULL, NULL, NULL, g_al_high);
            sleep(1);
            const char *d[] = { st.rtsp_daemon, "-m", st.model, "-r", "high",
                                codec_high, st.rtsp_audio_option, st.p_rtsp_port,
                                st.rtsp_user, st.rtsp_password, st.rtsp_audio_bc,
                                st.nr_option, NULL };
            spawn_cmd(1, 1, NULL, NULL, NULL, d);
        } else if (strcmp(st.rtsp_res, "both") == 0) {
            spawn_cmd(1, 0, NULL, NULL, NULL, g_al_low);
            spawn_cmd(1, 0, NULL, NULL, NULL, g_al_high);
            sleep(1);
            const char *d[] = { st.rtsp_daemon, "-m", st.model, "-r", "both",
                                codec_low, codec_high, st.rtsp_audio_option,
                                st.p_rtsp_port, st.rtsp_user, st.rtsp_password,
                                st.rtsp_audio_bc, st.nr_option, NULL };
            spawn_cmd(1, 1, NULL, NULL, NULL, d);
        }
        start_watchdog();
        return;
    }

    char codec_low[32] = "h264", codec_high[32] = "h264";
    if (strcmp(st.model, "H305R") == 0) {
        copy_str(codec_high, sizeof(codec_high), "h265");
    }
    const char *g_low[] = { grab_l, "-m", st.model, "-r", "low", "-f", NULL };
    const char *g_high[] = { grab_h, "-m", st.model, "-r", "high", "-f", NULL };
    if (strcmp(st.rtsp_res, "low") == 0) {
        spawn_cmd(1, 0, NULL, NULL, NULL, g_low);
        const char *d[] = { st.rtsp_daemon, "-r", "low", "-c", codec_low,
                            st.rtsp_audio_option, st.p_rtsp_port, st.rtsp_user,
                            st.rtsp_password, st.rtsp_audio_bc, st.nr_option, NULL };
        spawn_cmd(1, 1, NULL, NULL, NULL, d);
    } else if (strcmp(st.rtsp_res, "high") == 0) {
        spawn_cmd(1, 0, NULL, NULL, NULL, g_high);
        const char *d[] = { st.rtsp_daemon, "-r", "high", "-C", codec_high,
                            st.rtsp_audio_option, st.p_rtsp_port, st.rtsp_user,
                            st.rtsp_password, st.rtsp_audio_bc, st.nr_option, NULL };
        spawn_cmd(1, 1, NULL, NULL, NULL, d);
    } else if (strcmp(st.rtsp_res, "both") == 0) {
        spawn_cmd(1, 0, NULL, NULL, NULL, g_low);
        spawn_cmd(1, 0, NULL, NULL, NULL, g_high);
        const char *d[] = { st.rtsp_daemon, "-r", "both", "-c", codec_low,
                            "-C", codec_high, st.rtsp_audio_option, st.p_rtsp_port,
                            st.rtsp_user, st.rtsp_password, st.rtsp_audio_bc,
                            st.nr_option, NULL };
        spawn_cmd(1, 1, NULL, NULL, NULL, d);
    }
    start_watchdog();
}

static void stop_rtsp(void)
{
    killall_name("wd.sh");
    killall_name("yi-watchdog");
    if (st.rtsp_daemon[0] != '\0') {
        killall_name(st.rtsp_daemon);
    }
}

/* ---- onvif ---- */

static void start_onvif(const char *p1, const char *p2)
{
    char watermark[64] = "";
    if (strcmp(p2, "null") == 0) {
        char wm[32];
        get_config("ONVIF_WM_SNAPSHOT", wm, sizeof(wm));
        snprintf(watermark, sizeof(watermark), "&watermark=%s", wm);
    } else if (strcmp(p2, "yes") == 0) {
        copy_str(watermark, sizeof(watermark), "&watermark=yes");
    }

    char profile[32] = "";
    if (strcmp(p1, "null") == 0) {
        get_config("ONVIF_PROFILE", profile, sizeof(profile));
    } else if (strcmp(p1, "low") == 0 || strcmp(p1, "high") == 0 ||
               strcmp(p1, "both") == 0) {
        copy_str(profile, sizeof(profile), p1);
    }

    char prof0[2048] = "", prof1[2048] = "";
    if (strcmp(profile, "high") == 0 || strcmp(profile, "both") == 0) {
        snprintf(prof0, sizeof(prof0),
                 "name=Profile_0\nwidth=1920\nheight=1080\n"
                 "url=rtsp://%s%%s%s/ch0_0.h264\n"
                 "snapurl=http://%s%%s%s/cgi-bin/snapshot.sh?res=high%s\n"
                 "type=H264\n%s\n%s",
                 st.rtsp_userpwd, st.d_rtsp, st.rtsp_userpwd, st.d_httpd,
                 watermark, st.onvif_audio_encoder, st.onvif_audio_decoder);
    }
    if (strcmp(profile, "low") == 0 || strcmp(profile, "both") == 0) {
        snprintf(prof1, sizeof(prof1),
                 "name=Profile_1\nwidth=640\nheight=360\n"
                 "url=rtsp://%s%%s%s/ch0_1.h264\n"
                 "snapurl=http://%s%%s%s/cgi-bin/snapshot.sh?res=low%s\n"
                 "type=H264\n%s\n%s",
                 st.rtsp_userpwd, st.d_rtsp, st.rtsp_userpwd, st.d_httpd,
                 watermark, st.onvif_audio_encoder, st.onvif_audio_decoder);
    }

    const char *conf = "/tmp/onvif_simple_server.conf";
    FILE *f = fopen(conf, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "model=Yi Hack\n");
    fprintf(f, "manufacturer=Yi\n");
    fprintf(f, "firmware_ver=%s\n", st.version);
    fprintf(f, "hardware_id=%s\n", st.hw_id);
    fprintf(f, "serial_num=%s\n", st.serial);
    fprintf(f, "ifs=wlan0\n");
    fprintf(f, "port=%s\n", st.httpd_port);
    fprintf(f, "scope=onvif://www.onvif.org/Profile/Streaming\n");
    fprintf(f, "scope=onvif://www.onvif.org/Profile/T\n");
    fprintf(f, "scope=onvif://www.onvif.org/hardware\n");
    fprintf(f, "scope=onvif://www.onvif.org/name\n");
    fprintf(f, "adv_enable_media2=%s\n", st.onvif_media2);
    fprintf(f, "adv_enable_imaging=%s\n", st.onvif_imaging);
    fprintf(f, "adv_empty_if_unknown=%s\n", st.onvif_empty_if_unknown);
    fprintf(f, "adv_fault_if_unknown=%s\n", st.onvif_fault_if_unknown);
    fprintf(f, "adv_fault_if_set=%s\n", st.onvif_fault_if_set);
    fprintf(f, "adv_synology_nvr=%s\n", st.onvif_synology);
    fprintf(f, "\n");
    if (st.onvif_userpwd[0] != '\0') {
        fprintf(f, "%s\n\n", st.onvif_userpwd);
    }
    if (prof0[0] != '\0') {
        fprintf(f, "#Profile 0\n%s\n\n", prof0);
    }
    if (prof1[0] != '\0') {
        fprintf(f, "#Profile 1\n%s\n\n", prof1);
    }
    if (strcmp(st.model, "h201c") == 0 || strcmp(st.model, "h305r") == 0 ||
        strcmp(st.model, "y30") == 0 || strcmp(st.model, "h307") == 0) {
        fprintf(f, "#PTZ\nptz=1\nzoom=0\nmax_step_x=360\nmax_step_y=180\n"
                   "get_position=/home/yi-hack/bin/ipc_cmd -g\n"
                   "is_moving=/home/yi-hack/bin/ipc_cmd -u\n"
                   "move_left=/home/yi-hack/bin/ipc_cmd -m left\n"
                   "move_right=/home/yi-hack/bin/ipc_cmd -m right\n"
                   "move_up=/home/yi-hack/bin/ipc_cmd -m up\n"
                   "move_down=/home/yi-hack/bin/ipc_cmd -m down\n"
                   "move_stop=/home/yi-hack/bin/ipc_cmd -m stop\n"
                   "move_preset=/home/yi-hack/bin/ipc_cmd -p %%d\n"
                   "goto_home_position=/home/yi-hack/bin/ipc_cmd -p 0\n"
                   "set_preset=/home/yi-hack/script/ptz_presets.sh -a add_preset -n %%d -m %%s\n"
                   "set_home_position=/home/yi-hack/script/ptz_presets.sh -a set_home_position\n"
                   "remove_preset=/home/yi-hack/script/ptz_presets.sh -a del_preset -n %%d\n"
                   "jump_to_abs=/home/yi-hack/bin/ipc_cmd -j %%f,%%f\n"
                   "jump_to_rel=/home/yi-hack/bin/ipc_cmd -J %%f,%%f\n"
                   "get_presets=/home/yi-hack/script/ptz_presets.sh -a get_presets\n\n");
    }
    fprintf(f, "#EVENT\nevents=3\n"
               "#Event 0\ntopic=tns1:VideoSource/MotionAlarm\n"
               "source_name=Source\nsource_type=tt:ReferenceToken\n"
               "source_value=VideoSourceToken\n"
               "input_file=/tmp/onvif_notify_server/motion_alarm\n"
               "#Event 1\ntopic=tns1:RuleEngine/MyRuleDetector/PeopleDetect\n"
               "source_name=VideoSourceConfigurationToken\nsource_type=xsd:string\n"
               "source_value=VideoSourceToken\n"
               "input_file=/tmp/onvif_notify_server/human_detection\n"
               "#Event 2\ntopic=tns1:RuleEngine/MyRuleDetector/VehicleDetect\n"
               "source_name=VideoSourceConfigurationToken\nsource_type=xsd:string\n"
               "source_value=VideoSourceToken\n"
               "input_file=/tmp/onvif_notify_server/vehicle_detection\n"
               "#Event 3\ntopic=tns1:RuleEngine/MyRuleDetector/DogCatDetect\n"
               "source_name=VideoSourceConfigurationToken\nsource_type=xsd:string\n"
               "source_value=VideoSourceToken\n"
               "input_file=/tmp/onvif_notify_server/animal_detection\n"
               "#Event 4\ntopic=tns1:RuleEngine/MyRuleDetector/BabyCryingDetect\n"
               "source_name=VideoSourceConfigurationToken\nsource_type=xsd:string\n"
               "source_value=VideoSourceToken\n"
               "input_file=/tmp/onvif_notify_server/baby_crying\n"
               "#Event 5\ntopic=tns1:AudioAnalytics/Audio/DetectedSound\n"
               "source_name=AudioSourceConfigurationToken\nsource_type=tt:ReferenceToken\n"
               "source_value=AudioSourceToken\n"
               "input_file=/tmp/onvif_notify_server/sound_detection\n");
    fclose(f);
    chmod(conf, 0600);
    const char *ipc[] = { "ipc2file", NULL };
    spawn_cmd(0, 0, NULL, NULL, NULL, ipc);
    mkdir("/tmp/onvif_notify_server", 0755);
    const char *notify[] = { "onvif_notify_server", "--conf_file", conf, NULL };
    spawn_cmd(0, 0, NULL, NULL, NULL, notify);
}

static void stop_onvif(void)
{
    killall_name("onvif_notify_server");
    killall_name("ipc2file");
    killall_name("onvif_simple_server");
}

/* ---- wsdd / ftpd ---- */

static void start_wsdd(void)
{
    char host[256] = "";
    gethostname(host, sizeof(host) - 1);
    host[sizeof(host) - 1] = '\0';
    char xaddr[512];
    snprintf(xaddr, sizeof(xaddr), "http://%%s%s/onvif/device_service", st.d_httpd);
    const char *parts[] = { "wsd_simple_server", "--pid_file",
                            "/var/run/wsd_simple_server.pid", "--if_name", "wlan0",
                            "--xaddr", xaddr, "-m", host, "-n", "Yi", NULL };
    spawn_cmd(0, 0, NULL, NULL, NULL, parts);
}

static void stop_wsdd(void)
{
    killall_name("wsd_simple_server");
}

static void ftpd_daemon(const char *p1, char *out, size_t n)
{
    if (strcmp(p1, "null") == 0) {
        copy_str(out, n, cfg_is("BUSYBOX_FTPD", "yes") ? "busybox" : "pure-ftpd");
    } else {
        copy_str(out, n, p1);
    }
}

static void start_ftpd(const char *p1)
{
    char daemon[64];
    ftpd_daemon(p1, daemon, sizeof(daemon));
    if (strcmp(daemon, "busybox") == 0) {
        const char *parts[] = { "tcpsvd", "-vE", "0.0.0.0", "21", "ftpd", "-w", NULL };
        spawn_cmd(1, 1, NULL, NULL, NULL, parts);
    } else if (strcmp(daemon, "pure-ftpd") == 0) {
        const char *parts[] = { "pure-ftpd", "-B", NULL };
        spawn_cmd(0, 0, NULL, NULL, NULL, parts);
    }
}

static void stop_ftpd(const char *p1)
{
    char daemon[64];
    ftpd_daemon(p1, daemon, sizeof(daemon));
    if (strcmp(daemon, "busybox") == 0) {
        killall_name("tcpsvd");
    } else if (strcmp(daemon, "pure-ftpd") == 0) {
        killall_name("pure-ftpd");
    }
}

/* ---- mp4record ---- */

static void start_mp4record(void)
{
    int time_osd = cfg_is("TIME_OSD", "yes");
    char tz_env[64] = "";
    if (time_osd) {
        /* TZP=$(TZ=$TZ_TMP date +%z); TZP=${TZP:0:3}:${TZP:3:2}; TZ=GMT$TZP */
        time_t now = time(NULL);
        struct tm lt;
        setenv("TZ", st.tz_tmp, 1); /* empty TZ means UTC, like TZ= date */
        tzset();
        localtime_r(&now, &lt);
        long off_min = lt.tm_gmtoff / 60;
        int sign = off_min < 0 ? -1 : 1;
        int abs_min = off_min < 0 ? -(int)off_min : (int)off_min;
        snprintf(tz_env, sizeof(tz_env), "GMT%c%02d:%02d", sign < 0 ? '-' : '+',
                 abs_min / 60, abs_min % 60);
        unsetenv("TZ");
        tzset();
    }
    pid_t pid = fork();
    if (pid == 0) {
        if (chdir("/home/app") != 0) {
            /* the shell script keeps going in the old cwd when cd fails */
        }
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, STDOUT_FILENO);
            if (dn > 2) {
                close(dn);
            }
        }
        if (time_osd) {
            setenv("TZ", tz_env, 1);
        }
        char *argv[2];
        argv[0] = "mp4record";
        argv[1] = NULL;
        execvp("./mp4record", argv);
        _exit(127);
    }
}

/* ---- dispatch ---- */

static void status_name(const char *pattern)
{
    if (pattern != NULL && proc_scan(pattern, 0, NULL, NULL) > 0) {
        printf("started\n");
    } else {
        printf("stopped\n");
    }
}

int main(int argc, char **argv)
{
    const char *envp = getenv("YI_HACK_PREFIX");
    if (envp != NULL && envp[0] != '\0') {
        g_prefix = envp;
    }
    if (argc < 3) {
        return 0;
    }
    const char *name = argv[1];
    const char *action = argv[2];
    const char *p1 = "null";
    const char *p2 = "null";
    if (argc == 4) {
        p1 = argv[3];
    }
    if (argc == 5) {
        p2 = argv[4];
    }

    init_config();

    if (strcmp(action, "start") == 0) {
        if (strcmp(name, "rtsp") == 0) {
            start_rtsp(p1, p2);
        } else if (strcmp(name, "onvif") == 0) {
            start_onvif(p1, p2);
        } else if (strcmp(name, "wsdd") == 0) {
            start_wsdd();
        } else if (strcmp(name, "ftpd") == 0) {
            start_ftpd(p1);
        } else if (strcmp(name, "mqtt") == 0) {
            const char *parts[] = { "mqttv4", NULL };
            spawn_cmd(1, 1, NULL, NULL, NULL, parts);
        } else if (strcmp(name, "mqtt-config") == 0) {
            const char *parts[] = { "mqtt-config", NULL };
            spawn_cmd(1, 1, NULL, NULL, NULL, parts);
        } else if (strcmp(name, "mp4record") == 0) {
            start_mp4record();
        } else if (strcmp(name, "all") == 0) {
            /* the shell calls these with no arguments ($1/$2 expand to "") */
            start_rtsp("", "");
            start_onvif("", "");
            start_wsdd();
            start_ftpd("");
            const char *mqtt[] = { "mqttv4", NULL };
            spawn_cmd(1, 1, NULL, NULL, NULL, mqtt);
            const char *mqttc[] = { "mqtt-config", NULL };
            spawn_cmd(1, 1, NULL, NULL, NULL, mqttc);
            start_mp4record();
        }
    } else if (strcmp(action, "stop") == 0) {
        if (strcmp(name, "rtsp") == 0) {
            stop_rtsp();
        } else if (strcmp(name, "onvif") == 0) {
            stop_onvif();
        } else if (strcmp(name, "wsdd") == 0) {
            stop_wsdd();
        } else if (strcmp(name, "ftpd") == 0) {
            stop_ftpd(p1);
        } else if (strcmp(name, "mqtt-config") == 0) {
            killall_name("mqtt-config");
        } else if (strcmp(name, "mqtt") == 0) {
            killall_name("mqttv4");
        } else if (strcmp(name, "mp4record") == 0) {
            killall_name("mp4record");
        } else if (strcmp(name, "all") == 0) {
            stop_rtsp();
            stop_onvif();
            stop_wsdd();
            stop_ftpd("");
            killall_name("mqtt-config");
            killall_name("mqttv4");
            killall_name("mp4record");
        }
    } else if (strcmp(action, "status") == 0) {
        if (strcmp(name, "rtsp") == 0 || strcmp(name, "all") == 0) {
            status_name("rRTSPServer");
        } else if (strcmp(name, "onvif") == 0) {
            status_name("onvif_notify_server");
        } else if (strcmp(name, "wsdd") == 0) {
            status_name("wsd_simple_server");
        } else if (strcmp(name, "ftpd") == 0) {
            status_name("ftpd");
        } else if (strcmp(name, "mqtt") == 0) {
            status_name("mqttv4");
        } else if (strcmp(name, "mqtt-config") == 0) {
            status_name("mqtt-config");
        } else if (strcmp(name, "mp4record") == 0) {
            status_name("mp4record");
        }
    }
    return 0;
}
