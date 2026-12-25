/*
 * yi-watchdog - single-process replacement for script/wd.sh.
 *
 * The shell watchdog forks ~45 processes every 10 seconds (3 x `top -b -n 2
 * -d 1`, netstat, ps|grep|grep|grep, 16 grep|cut config reads) on a camera
 * with little CPU and RAM. This daemon reads the same facts from /proc and
 * /sys with no helper processes, and keeps the original recovery rules:
 *
 *   - RTSP listener missing on RTSP_PORT            -> restart rtsp
 *   - grabber/server process missing for a stream   -> restart rtsp
 *   - listener up, a client connected, grabber and
 *     server both at 0% CPU for 10 cycles (100 s)   -> restart rtsp
 *   - rmm gone                                      -> sync + reboot
 *   - mqttv4 gone                                   -> service.sh mqtt start
 *   - wlan0 not wpa_state=COMPLETED 6 checks in a row -> reboot, else bounce
 *   - MTU forced to 1500 on eth0/wlan0 every cycle
 *
 * Usage: yi-watchdog [-c system.conf] [-k camera.conf] [-s service.sh]
 *                    [-t interval_secs] [-m sample_ms] [-R root] [-1] [-D] [-d]
 *   -R root   prefix for /proc, /sys and default paths (for tests)
 *   -1        run one cycle and exit
 *   -D        dry run: log restart/reboot/interface actions, do not perform
 *   -d        debug log to stderr
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/reboot.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define COUNTER_LIMIT  10
#define MAX_PROCS      128
#define CONF_MAX       (256 * 1024)

static const char *g_root = "";
static int g_once = 0;
static int g_dry = 0;
static int g_debug = 0;
static int g_interval = 10;
static int g_sample_ms = 1000;
static char g_conf[512] = "/home/yi-hack/etc/system.conf";
static char g_camconf[512] = "/home/yi-hack/etc/camera.conf";
static char g_service[512] = "/home/yi-hack/script/service.sh";

struct proc {
    pid_t pid;
    char name[64];   /* basename of argv[0] */
    char comm[32];   /* /proc/PID/comm */
    unsigned long long ticks;
};

struct snapshot {
    struct proc p[MAX_PROCS];
    int n;
};

struct state {
    char rtsp_alt[32];
    int rtsp_port;
    int use_slot;
    char stream[16];
    int counter_l, counter_h;
    int failsafe;
};

static void dbg(const char *fmt, ...)
{
    if (!g_debug) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "yi-watchdog: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}

static void rootpath(char *out, size_t osz, const char *path)
{
    snprintf(out, osz, "%s%s", g_root, path);
}

/* Prefix a device-absolute path unless the caller already rooted it. */
static void rooted(const char *path, char *out, size_t osz)
{
    if (g_root[0] != '\0' && strncmp(path, g_root, strlen(g_root)) == 0) {
        snprintf(out, osz, "%s", path);
    } else {
        snprintf(out, osz, "%s%s", g_root, path);
    }
}

static char *read_file(const char *path, size_t *len)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return NULL;
    }
    size_t cap = 4096, n = 0;
    char *buf = malloc(cap + 1);
    if (buf == NULL) {
        close(fd);
        return NULL;
    }
    for (;;) {
        if (n == cap) {
            if (cap >= CONF_MAX) {
                free(buf);
                close(fd);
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

/* Exact ^KEY[ \t]*= lookup; copies the value into out. 0 on found, -1 else. */
static int conf_get(const char *path, const char *key, char *out, size_t osz)
{
    char real[1024];
    rooted(path, real, sizeof(real));
    char *buf = read_file(real, NULL);
    if (buf == NULL) {
        return -1;
    }
    size_t klen = strlen(key);
    int rc = -1;
    const char *p = buf;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t llen = nl != NULL ? (size_t)(nl - p) : strlen(p);
        if (llen > klen && strncmp(p, key, klen) == 0) {
            size_t i = klen;
            while (i < llen && (p[i] == ' ' || p[i] == '\t')) {
                i++;
            }
            if (i < llen && p[i] == '=') {
                const char *v = p + i + 1;
                size_t vlen = llen - (size_t)(v - p);
                while (vlen > 0 && (v[vlen - 1] == '\r' || v[vlen - 1] == '\n')) {
                    vlen--;
                }
                if (vlen >= osz) {
                    vlen = osz - 1;
                }
                memcpy(out, v, vlen);
                out[vlen] = '\0';
                rc = 0;
                break;
            }
        }
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
    free(buf);
    return rc;
}

static void conf_get_int(const char *path, const char *key, int *out, int defval)
{
    char v[32];
    if (conf_get(path, key, v, sizeof(v)) == 0 && v[0] != '\0') {
        char *end = NULL;
        long n = strtol(v, &end, 10);
        if (end != v && *end == '\0' && n >= 0) {
            *out = (int)n;
            return;
        }
    }
    *out = defval;
}

/* ---- /proc parsing ---- */

/* Sum of utime+stime in clock ticks (fields 14 and 15 after the ')' ). */
static int proc_ticks(pid_t pid, unsigned long long *ticks)
{
    char path[512], buf[1024];
    snprintf(path, sizeof(path), "%s/proc/%ld/stat", g_root, (long)pid);
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return -1;
    }
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) {
        return -1;
    }
    buf[n] = '\0';
    char *rp = strrchr(buf, ')');
    if (rp == NULL) {
        return -1;
    }
    char *p = rp + 1;
    while (*p == ' ') {
        p++;
    }
    if (*p != '\0') {
        p++;                    /* state */
    }
    unsigned long long sum = 0;
    for (int idx = 0; idx <= 11; idx++) {
        while (*p == ' ') {
            p++;
        }
        if (!isdigit((unsigned char)*p) && *p != '-') {
            return -1;
        }
        char *end = NULL;
        long long v = strtoll(p, &end, 10);
        if (idx == 10 || idx == 11) {
            sum += (unsigned long long)v;
        }
        p = end;
    }
    *ticks = sum;
    return 0;
}

static void copy_str(char *dst, size_t dsz, const char *src)
{
    size_t n = strnlen(src, dsz - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void read_comm_cmdline(pid_t pid, char *name, size_t nsz, char *comm, size_t csz)
{
    name[0] = '\0';
    comm[0] = '\0';
    char path[512], buf[256];
    snprintf(path, sizeof(path), "%s/proc/%ld/comm", g_root, (long)pid);
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            buf[n] = '\0';
            buf[strcspn(buf, "\r\n")] = '\0';
            copy_str(comm, csz, buf);
        }
    }
    snprintf(path, sizeof(path), "%s/proc/%ld/cmdline", g_root, (long)pid);
    fd = open(path, O_RDONLY);
    if (fd >= 0) {
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            buf[n] = '\0';
            const char *slash = strrchr(buf, '/');
            copy_str(name, nsz, slash != NULL ? slash + 1 : buf);
        }
    }
    if (name[0] == '\0') {
        copy_str(name, nsz, comm);
    }
}

static void snapshot_procs(struct snapshot *s)
{
    s->n = 0;
    char ppath[256];
    rootpath(ppath, sizeof(ppath), "/proc");
    DIR *d = opendir(ppath);
    if (d == NULL) {
        return;
    }
    struct dirent *de;
    while ((de = readdir(d)) != NULL && s->n < MAX_PROCS) {
        const char *p = de->d_name;
        if (!isdigit((unsigned char)p[0])) {
            continue;
        }
        char *end = NULL;
        long pid = strtol(p, &end, 10);
        if (end == p || *end != '\0' || pid <= 0) {
            continue;
        }
        struct proc *pr = &s->p[s->n];
        pr->pid = (pid_t)pid;
        read_comm_cmdline(pr->pid, pr->name, sizeof(pr->name), pr->comm, sizeof(pr->comm));
        if (proc_ticks(pr->pid, &pr->ticks) != 0) {
            pr->ticks = 0;
        }
        s->n++;
    }
    closedir(d);
}

static int snap_match(const struct proc *pr, const char *name)
{
    return strcmp(pr->name, name) == 0 || strcmp(pr->comm, name) == 0;
}

static pid_t snap_find(const struct snapshot *s, const char *name)
{
    for (int i = 0; i < s->n; i++) {
        if (snap_match(&s->p[i], name)) {
            return s->p[i].pid;
        }
    }
    return -1;
}

/* ---- side effects ---- */

static int run_capture(char *const argv[], char *out, size_t osz)
{
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        return -1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return -1;
    }
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pipefd[1]);
    size_t got = 0;
    while (got + 1 < osz) {
        ssize_t n = read(pipefd[0], out + got, osz - 1 - got);
        if (n <= 0) {
            break;
        }
        got += (size_t)n;
    }
    out[got] = '\0';
    close(pipefd[0]);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        /* retry */
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void service_call(const char *name, const char *action)
{
    char path[1024];
    rooted(g_service, path, sizeof(path));
    if (g_dry) {
        dbg("dry-run: %s %s %s", path, name, action);
        return;
    }
    char *argv[] = { path, (char *)name, (char *)action, NULL };
    pid_t pid = fork();
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execv(argv[0], argv);
        _exit(127);
    }
    if (pid > 0) {
        int status;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
            /* retry */
        }
    }
}

static void kill_name(const struct snapshot *s, const char *name)
{
    pid_t self = getpid();
    for (int i = 0; i < s->n; i++) {
        if (s->p[i].pid == self || !snap_match(&s->p[i], name)) {
            continue;
        }
        if (g_dry) {
            dbg("dry-run: kill %ld (%s)", (long)s->p[i].pid, name);
        } else {
            kill(s->p[i].pid, SIGTERM);
        }
    }
}

static void reboot_camera(void)
{
    if (g_dry) {
        dbg("dry-run: reboot");
        return;
    }
    sync();
    sync();
    reboot(RB_AUTOBOOT);
}

static void interface_updown(const char *ifname, int up)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return;
    }
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ifname);
    if (ioctl(fd, SIOCGIFFLAGS, &ifr) == 0) {
        if (up) {
            ifr.ifr_flags |= IFF_UP;
        } else {
            ifr.ifr_flags &= ~IFF_UP;
        }
        ioctl(fd, SIOCSIFFLAGS, &ifr);
    }
    close(fd);
}

/* ---- checks ---- */

/* Count LISTEN (state 0A) and ESTABLISHED (state 01) sockets on local port. */
static void tcp_sockets(int port, int *listening, int *established)
{
    *listening = 0;
    *established = 0;
    const char *files[2] = { "/proc/net/tcp", "/proc/net/tcp6" };
    for (int f = 0; f < 2; f++) {
        char path[512];
        rootpath(path, sizeof(path), files[f]);
        char *buf = read_file(path, NULL);
        if (buf == NULL) {
            continue;
        }
        char *save = NULL;
        char *line = strtok_r(buf, "\n", &save);
        if (line != NULL) {
            line = strtok_r(NULL, "\n", &save);   /* skip header */
        }
        while (line != NULL) {
            char *tok = strtok(line, " ");
            char *local = NULL, *st = NULL;
            for (int i = 0; tok != NULL; i++) {
                if (i == 1) {
                    local = tok;
                } else if (i == 3) {
                    st = tok;
                    break;
                }
                tok = strtok(NULL, " ");
            }
            if (local != NULL && st != NULL) {
                const char *colon = strrchr(local, ':');
                if (colon != NULL) {
                    unsigned int p = (unsigned int)strtoul(colon + 1, NULL, 16);
                    unsigned int s = (unsigned int)strtoul(st, NULL, 16);
                    if ((int)p == port) {
                        if (s == 0x0A) {
                            (*listening)++;
                        } else if (s == 0x01) {
                            (*established)++;
                        }
                    }
                }
            }
            line = strtok_r(NULL, "\n", &save);
        }
        free(buf);
    }
}

static void restart_rtsp(struct state *st, const struct snapshot *snap)
{
    const char *server;
    if (strcmp(st->rtsp_alt, "alternative") == 0) {
        server = "rtsp_server_yi";
    } else if (strcmp(st->rtsp_alt, "go2rtc") == 0) {
        server = "go2rtc";
    } else {
        server = "rRTSPServer";
    }
    dbg("restarting rtsp (%s)", server);
    kill_name(snap, server);
    if (strcmp(st->rtsp_alt, "standard") == 0) {
        kill_name(snap, "h264grabber");
        kill_name(snap, "h264grabber2");
    }
    kill_name(snap, st->use_slot ? "h264grabber2_l" : "h264grabber_l");
    kill_name(snap, st->use_slot ? "h264grabber2_h" : "h264grabber_h");
    if (!g_dry) {
        sleep(1);
    }
    /* Any restart invalidates pending "stuck" counts on both streams. */
    st->counter_l = 0;
    st->counter_h = 0;
    service_call("rtsp", "start");
}

/* Sample live pids for ticks delta over the sample window. */
static int cpu_active_struct(pid_t pid, unsigned long long *t0, int phase)
{
    unsigned long long t = 0;
    if (pid < 0) {
        return -1;
    }
    if (proc_ticks(pid, &t) != 0) {
        return -1;              /* exited */
    }
    if (phase == 0) {
        *t0 = t;
        return 0;
    }
    return t > *t0 ? 1 : 0;     /* 1 = used CPU this window */
}

static void check_rtsp_standard(struct state *st, struct snapshot *snap)
{
    int listen_cnt = 0, est_cnt = 0;
    tcp_sockets(st->rtsp_port, &listen_cnt, &est_cnt);
    dbg("tcp port %d: listen=%d established=%d", st->rtsp_port, listen_cnt, est_cnt);

    const char *grab_l = st->use_slot ? "h264grabber2_l" : "h264grabber_l";
    const char *grab_h = st->use_slot ? "h264grabber2_h" : "h264grabber_h";

    pid_t pid_l = snap_find(snap, grab_l);
    pid_t pid_h = snap_find(snap, grab_h);
    pid_t pid_s = snap_find(snap, "rRTSPServer");

    unsigned long long t_l = 0, t_h = 0, t_s = 0;
    int have_l = cpu_active_struct(pid_l, &t_l, 0) == 0;
    int have_h = cpu_active_struct(pid_h, &t_h, 0) == 0;
    int have_s = cpu_active_struct(pid_s, &t_s, 0) == 0;
    if (!g_dry) {
        usleep((useconds_t)g_sample_ms * 1000);
    }
    int act_l = have_l ? cpu_active_struct(pid_l, &t_l, 1) : -1;
    int act_h = have_h ? cpu_active_struct(pid_h, &t_h, 1) : -1;
    int act_s = have_s ? cpu_active_struct(pid_s, &t_s, 1) : -1;

    if (listen_cnt == 0) {
        restart_rtsp(st, snap);
        return;
    }
    if ((strcmp(st->stream, "low") == 0 || strcmp(st->stream, "both") == 0) &&
        (act_l < 0 || act_s < 0)) {
        dbg("no running processes for low res, restarting");
        st->counter_l = 0;
        restart_rtsp(st, snap);
        return;
    }
    if ((strcmp(st->stream, "high") == 0 || strcmp(st->stream, "both") == 0) &&
        (act_h < 0 || act_s < 0)) {
        dbg("no running processes for high res, restarting");
        st->counter_h = 0;
        restart_rtsp(st, snap);
        return;
    }
    if (est_cnt > 0) {
        if (act_l == 0 && act_s == 0) {
            st->counter_l++;
            dbg("possible locked low-res process (%d/%d)", st->counter_l, COUNTER_LIMIT);
            if (st->counter_l >= COUNTER_LIMIT) {
                dbg("restarting locked low-res processes");
                st->counter_l = 0;
                restart_rtsp(st, snap);
                return;
            }
        } else {
            st->counter_l = 0;
        }
        if (act_h == 0 && act_s == 0) {
            st->counter_h++;
            dbg("possible locked high-res process (%d/%d)", st->counter_h, COUNTER_LIMIT);
            if (st->counter_h >= COUNTER_LIMIT) {
                dbg("restarting locked high-res processes");
                st->counter_h = 0;
                restart_rtsp(st, snap);
                return;
            }
        } else {
            st->counter_h = 0;
        }
    }
}

static void check_rtsp_alt(struct state *st, struct snapshot *snap)
{
    int listen_cnt = 0, est_cnt = 0;
    tcp_sockets(st->rtsp_port, &listen_cnt, &est_cnt);
    const char *server = strcmp(st->rtsp_alt, "go2rtc") == 0 ? "go2rtc" : "rtsp_server_yi";
    const char *grab_l = st->use_slot ? "h264grabber2_l" : "h264grabber_l";
    const char *grab_h = st->use_slot ? "h264grabber2_h" : "h264grabber_h";
    int have_l = snap_find(snap, grab_l) >= 0;
    int have_h = snap_find(snap, grab_h) >= 0;
    int have_s = snap_find(snap, server) >= 0;

    if (listen_cnt == 0) {
        restart_rtsp(st, snap);
        return;
    }
    if ((strcmp(st->stream, "low") == 0 || strcmp(st->stream, "both") == 0) &&
        (!have_l || !have_s)) {
        dbg("no running processes for low res, restarting");
        restart_rtsp(st, snap);
        return;
    }
    if ((strcmp(st->stream, "high") == 0 || strcmp(st->stream, "both") == 0) &&
        (!have_h || !have_s)) {
        dbg("no running processes for high res, restarting");
        restart_rtsp(st, snap);
        return;
    }
}

static void check_rmm(struct snapshot *snap)
{
    if (snap_find(snap, "rmm") < 0) {
        dbg("check_rmm failed, reboot!");
        reboot_camera();
    }
}

static void check_mqtt(struct snapshot *snap)
{
    if (snap_find(snap, "mqttv4") < 0) {
        dbg("check_mqtt failed, restart it!");
        service_call("mqtt", "start");
    }
}

static void check_wifi(struct state *st)
{
    char out[512];
    char *status_argv[] = { "wpa_cli", "-i", "wlan0", "status", NULL };
    out[0] = '\0';
    run_capture(status_argv, out, sizeof(out));
    if (strstr(out, "wpa_state=COMPLETED") != NULL) {
        st->failsafe = 0;       /* only CONSECUTIVE failures count */
        return;
    }
    st->failsafe++;
    dbg("wifi connection lost (%d/6)", st->failsafe);
    if (st->failsafe >= 6) {
        dbg("wifi could not be restored, rebooting");
        reboot_camera();
        return;
    }
    if (g_dry) {
        dbg("dry-run: bounce wlan0 and wpa_cli reconfigure");
        return;
    }
    sleep(2);
    interface_updown("wlan0", 0);
    sleep(1);
    interface_updown("wlan0", 1);
    sleep(1);
    char *reconf_argv[] = { "wpa_cli", "-i", "wlan0", "reconfigure", NULL };
    run_capture(reconf_argv, out, sizeof(out));
}

static void write_mtu(const char *ifname)
{
    char path[256], val[] = "1500\n";
    snprintf(path, sizeof(path), "%s/sys/class/net/%s/mtu", g_root, ifname);
    int fd = open(path, O_WRONLY);
    if (fd >= 0) {
        if (write(fd, val, sizeof(val) - 1) < 0) {
            /* ignore: interface may be gone */
        }
        close(fd);
    }
}

int main(int argc, char **argv)
{
    int opt;
    while ((opt = getopt(argc, argv, "c:k:s:R:t:m:1Dd")) != -1) {
        switch (opt) {
        case 'c': snprintf(g_conf, sizeof(g_conf), "%s", optarg); break;
        case 'k': snprintf(g_camconf, sizeof(g_camconf), "%s", optarg); break;
        case 's': snprintf(g_service, sizeof(g_service), "%s", optarg); break;
        case 'R': g_root = optarg; break;
        case 't': g_interval = atoi(optarg); break;
        case 'm': g_sample_ms = atoi(optarg); break;
        case '1': g_once = 1; break;
        case 'D': g_dry = 1; break;
        case 'd': g_debug = 1; break;
        default: fprintf(stderr, "usage: yi-watchdog [-c conf] [-k camconf] [-s service.sh] [-R root] [-t secs] [-m ms] [-1] [-D] [-d]\n");
                 return 2;
        }
    }
    if (g_interval < 0 || g_sample_ms < 0) {
        fprintf(stderr, "yi-watchdog: negative interval\n");
        return 2;
    }

    struct state st;
    memset(&st, 0, sizeof(st));
    char buf[64];
    if (conf_get(g_conf, "RTSP", buf, sizeof(buf)) == 0 && strcmp(buf, "no") == 0) {
        return 0;
    }
    if (conf_get(g_conf, "RTSP_ALT", st.rtsp_alt, sizeof(st.rtsp_alt)) != 0 || st.rtsp_alt[0] == '\0') {
        snprintf(st.rtsp_alt, sizeof(st.rtsp_alt), "standard");
    }
    conf_get_int(g_conf, "RTSP_PORT", &st.rtsp_port, 554);
    if (st.rtsp_port < 1 || st.rtsp_port > 65535) {
        st.rtsp_port = 554;
    }
    if (conf_get(g_conf, "RTSP_USE_SLOT", buf, sizeof(buf)) == 0 && strcmp(buf, "yes") == 0) {
        st.use_slot = 1;
    }
    dbg("starting: alt=%s port=%d use_slot=%d", st.rtsp_alt, st.rtsp_port, st.use_slot);

    for (;;) {
        struct snapshot snap;
        snapshot_procs(&snap);
        if (conf_get(g_camconf, "SWITCH_ON", buf, sizeof(buf)) == 0 && strcmp(buf, "yes") == 0) {
            if (conf_get(g_conf, "RTSP_STREAM", st.stream, sizeof(st.stream)) != 0) {
                st.stream[0] = '\0';
            }
            if (strcmp(st.rtsp_alt, "standard") == 0) {
                check_rtsp_standard(&st, &snap);
            } else {
                check_rtsp_alt(&st, &snap);
            }
        } else {
            dbg("camera is switched off, no rtsp restart needed");
        }
        check_rmm(&snap);
        check_mqtt(&snap);
        check_wifi(&st);
        write_mtu("eth0");
        write_mtu("wlan0");
        if (g_once) {
            break;
        }
        /* Always sleep: the shell watchdog skipped this while a counter was
         * non-zero, which spun the loop at full CPU exactly when a stream was
         * suspected stuck. */
        if (g_interval > 0) {
            sleep((unsigned int)g_interval);
        }
    }
    return 0;
}
