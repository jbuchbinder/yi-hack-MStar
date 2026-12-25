#include "validate.h"
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

char *config_params[PARAM_NUM][PARAM_OPTIONS] = {
    { "system", "HTTPD", "bool", "", "", "" , "", "", "" },
    { "system", "TELNETD", "bool", "", "", "" , "", "", "" },
    { "system", "SSHD", "bool", "", "", "" , "", "", "" },
    { "system", "FTPD", "bool", "", "", "" , "", "", "" },
    { "system", "BUSYBOX_FTPD", "bool", "", "", "" , "", "", "" },
    { "system", "MDNSD", "bool", "", "", "" , "", "", "" },
    { "system", "DISABLE_CLOUD", "bool", "", "", "" , "", "", "" },
    { "system", "REC_WITHOUT_CLOUD", "bool", "", "", "" , "", "", "" },
    { "system", "MQTT", "bool", "", "", "" , "", "", "" },
    { "system", "RTSP", "bool", "", "", "" , "", "", "" },
    { "system", "RTSP_ALT", "enum", "standard", "alternative", "go2rtc" , "", "", "" },
    { "system", "RTSP_STREAM", "enum", "high", "low", "both" , "", "", "" },
    { "system", "RTSP_AUDIO", "enum", "no", "pcm", "alaw", "ulaw", "aac", "" },
    { "system", "RTSP_AUDIO_NR_LEVEL", "int", "0", "30", "" , "", "", "" },
    { "system", "SPEAKER_AUDIO", "bool", "", "", "" , "", "", "" },
    { "system", "SNAPSHOT", "bool", "", "", "" , "", "", "" },
    { "system", "SNAPSHOT_VIDEO", "bool", "", "", "" , "", "", "" },
    { "system", "SNAPSHOT_LOW", "bool", "", "", "" , "", "", "" },
    { "system", "TIMELAPSE", "bool", "", "", "" , "", "", "" },
    { "system", "TIMELAPSE_FTP", "bool", "", "", "" , "", "", "" },
    { "system", "TIMELAPSE_FTP_SAME_NAME", "bool", "", "", "" , "", "", "" },
    { "system", "TIMELAPSE_DT", "int", "1", "1440", "" , "", "", "" },
    { "system", "TIMELAPSE_VDT", "string", "1", "1440", "" , "", "", "" },
    { "system", "ONVIF", "bool", "", "", "" , "", "", "" },
    { "system", "ONVIF_WSDD", "bool", "", "", "" , "", "", "" },
    { "system", "ONVIF_PROFILE", "enum", "high", "low", "both" , "", "", "" },
    { "system", "ONVIF_WM_SNAPSHOT", "bool", "", "", "" , "", "", "" },
    { "system", "ONVIF_NETIF", "string", "", "", "" , "", "", "" },
    { "system", "ONVIF_AUDIO_BC", "enum", "NONE", "G711", "AAC" , "", "", "" },
    { "system", "ONVIF_ENABLE_MEDIA2", "bool", "", "", "" , "", "", "" },
    { "system", "ONVIF_FAULT_IF_UNKNOWN", "bool", "", "", "" , "", "", "" },
    { "system", "ONVIF_SYNOLOGY_NVR", "bool", "", "", "" , "", "", "" },
    { "system", "TIME_OSD", "bool", "", "", "" , "", "", "" },
    { "system", "NTPD", "bool", "", "", "" , "", "", "" },
    { "system", "NTP_SERVER", "string", "", "", "" , "", "", "" },
    { "system", "PROXYCHAINSNG", "bool", "", "", "" , "", "", "" },
    { "system", "SWAP_FILE", "bool", "", "", "" , "", "", "" },
    { "system", "SWAP_SWAPPINESS", "int", "0", "100", "" , "", "", "" },
    { "system", "RTSP_PORT", "int", "1", "65535", "" , "", "", "" },
    { "system", "HTTPD_PORT", "int", "1", "65535", "" , "", "", "" },
    { "system", "USERNAME", "string", "", "", "" , "", "", "" },
    { "system", "PASSWORD", "string", "", "", "" , "", "", "" },
    { "system", "TIMEZONE", "string", "", "", "" , "", "", "" },
    { "system", "EVENTS_TIME", "enum", "autodetect", "local", "gmt" , "", "", "" },
    { "system", "FREE_SPACE", "int", "0", "100", "" , "", "", "" },
    { "system", "FTP_UPLOAD", "bool", "", "", "" , "", "", "" },
    { "system", "FTP_HOST", "string", "", "", "" , "", "", "" },
    { "system", "FTP_DIR", "string", "", "", "" , "", "", "" },
    { "system", "FTP_DIR_TREE", "bool", "", "", "" , "", "", "" },
    { "system", "FTP_USERNAME", "string", "", "", "" , "", "", "" },
    { "system", "FTP_PASSWORD", "string", "", "", "" , "", "", "" },
    { "system", "FTP_FILE_DELETE_AFTER_UPLOAD", "bool", "", "", "" , "", "", "" },
    { "system", "SSH_PASSWORD", "string", "", "", "" , "", "", "" },
    { "system", "CRONTAB", "string", "", "", "" , "", "", "" },
    { "system", "DEBUG_LOG", "bool", "", "", "" , "", "", "" },
    { "system", "STATIC_IP", "string", "", "", "" , "", "", "" },
    { "system", "STATIC_MASK", "string", "", "", "" , "", "", "" },
    { "system", "STATIC_GW", "string", "", "", "" , "", "", "" },
    { "system", "STATIC_DNS1", "string", "", "", "" , "", "", "" },
    { "system", "STATIC_DNS2", "string", "", "", "" , "", "", "" },

    { "camera", "SWITCH_ON", "bool", "", "", "" , "", "", "ipc_cmd -t %s" },
    { "camera", "SAVE_VIDEO_ON_MOTION", "bool", "", "", "" , "", "", "ipc_cmd -v %s" },
    { "camera", "MOTION_DETECTION", "bool", "", "", "" , "", "", "ipc_cmd -O %s" },
    { "camera", "SENSITIVITY", "enum", "low", "medium", "high" , "", "", "ipc_cmd -s %s" },
    { "camera", "AI_HUMAN_DETECTION", "bool", "", "", "" , "", "", "ipc_cmd -a %s" },
    { "camera", "AI_VEHICLE_DETECTION", "bool", "", "", "" , "", "", "ipc_cmd -E %s" },
    { "camera", "AI_ANIMAL_DETECTION", "bool", "", "", "" , "", "", "ipc_cmd -N %s" },
    { "camera", "FACE_DETECTION", "bool", "", "", "" , "", "", "ipc_cmd -c %s" },
    { "camera", "BABY_CRYING_DETECT", "bool", "", "", "" , "", "", "ipc_cmd -B %s" },
    { "camera", "LED", "bool", "", "", "" , "", "", "ipc_cmd -l %s" },
    { "camera", "ROTATE", "bool", "", "", "" , "", "", "ipc_cmd -r %s" },
    { "camera", "IR", "bool", "", "", "", "", "", "ipc_cmd -i %s" },
    { "camera", "SOUND_DETECTION", "bool", "", "", "", "", "", "ipc_cmd -b %s" },
    { "camera", "SOUND_SENSITIVITY", "int", "30", "90", "", "", "", "ipc_cmd -n %s" },
    { "camera", "MOTION_TRACKING", "bool", "", "", "", "", "", "ipc_cmd -o %s" },
    { "camera", "CRUISE", "enum", "no", "presets", "360", "", "", "ipc_cmd -C %s" },

    { "ptz", "MOVE", "enum", "right", "left", "down", "up", "stop", "QUERY_STRING=\"action=step&dir=%s\" /home/yi-hack/www/cgi-bin/ptz.sh" },
    { "ptz", "GOTO_PRESET", "int", "0", "7", "", "", "", "/home/yi-hack/script/ptz_presets.sh -a go_preset -n %s" },
    { "ptz", "ADD_PRESET", "string", "", "", "", "", "", "/home/yi-hack/script/ptz_presets.sh -a add_preset -m %s" },
    { "ptz", "SET_HOME_POSITION", "string", "", "", "", "", "", "/home/yi-hack/script/ptz_presets.sh -a set_home_position" },
    { "ptz", "REMOVE_PRESET", "int", "0", "7", "", "", "", "/home/yi-hack/script/ptz_presets.sh -a del_preset -n %s" },
};

int validate_param(char *file, char *key, char *value)
{
    int i, j;
    long long_low, long_high, long_value;
    int validate = 0;
    int errno;
    char *endptr;

    for (i = 0; i < PARAM_NUM; i++) {
        if (strncasecmp(key, config_params[i][1], 9) == 0) {
            if (strcasecmp(file, config_params[i][0]) != 0) {
                validate = 0;
                break;
            }
            if (strcasecmp("bool", config_params[i][2]) == 0) {
                if ((strcmp(value, "yes") == 0) || (strcmp(value, "no") == 0)) {
                    validate = 1;
                }
                if ((strcmp(value, "on") == 0) || (strcmp(value, "off") == 0)) {
                    validate = 1;
                }
            } else if (strcasecmp("int", config_params[i][2]) == 0) {
                // Convert low limit string to int
                errno = 0;    /* To distinguish success/failure after call */
                long_low = strtol(config_params[i][3], &endptr, 10);
                validate = 1;

                /* Check for various possible errors */
                if ((errno == ERANGE && (long_low == LONG_MAX || long_low == LONG_MIN)) || (errno != 0 && long_low == 0)) {
                    validate = 0;
                }
                if (endptr == config_params[i][3]) {
                    validate = 0;
                }

                if (validate == 0) return validate;

                // Convert high limit string to int
                errno = 0;    /* To distinguish success/failure after call */
                long_high = strtol(config_params[i][4], &endptr, 10);
                validate = 1;

                /* Check for various possible errors */
                if ((errno == ERANGE && (long_high == LONG_MAX || long_high == LONG_MIN)) || (errno != 0 && long_high == 0)) {
                    validate = 0;
                }
                if (endptr == config_params[i][4]) {
                    validate = 0;
                }

                if (validate == 0) return validate;

                // Convert value string to int
                errno = 0;    /* To distinguish success/failure after call */
                long_value = strtol(value, &endptr, 10);
                validate = 1;

                /* Check for various possible errors */
                if ((errno == ERANGE && (long_value == LONG_MAX || long_value == LONG_MIN)) || (errno != 0 && long_value == 0)) {
                    validate = 0;
                }
                if (endptr == value) {
                    validate = 0;
                }

                if ((long_value < long_low) || (long_value > long_high)) {
                    validate = 0;
                }

            } else if (strcasecmp("string", config_params[i][2]) == 0) {
                validate = 1;
                if (strlen(value) >= PARAM_SIZE) {
                    validate = 0;
                }
            } else if (strcasecmp("enum", config_params[i][2]) == 0) {
                validate = 0;
                for (j = 3; j < PARAM_OPTIONS - 1; j++) {
                    if (config_params[i][j][0] == '\0') {
                        break;
                    }
                    if (strcmp(value, config_params[i][j]) == 0 ) {
                        validate = 1;
                        break;
                    }
                }
            }
            break;
        }
    }

    return validate;
}

int extract_param(char *param, char *file, char *key, int index)
{
    int i;
    int ret = -1;

    for (i = 0; i < PARAM_NUM; i++) {
        if (strcasecmp(key, config_params[i][1]) == 0) {
            if (strcasecmp(file, config_params[i][0]) != 0) {
                break;
            }
            strcpy(param, config_params[i][index]);
            ret = 0;
            break;
        }
    }

    return ret;
}

static void run_argv(const char *path, char *const argv[], char *envs[], int envc)
{
    int i;
    pid_t pid = fork();
    if (pid == 0) {
        for (i = 0; i < envc; i++) {
            char *eq = strchr(envs[i], '=');
            if (eq != NULL) {
                *eq = '\0';
                setenv(envs[i], eq + 1, 1);
                *eq = '=';
            }
        }
        if (path != NULL) {
            execv(path, argv);
        } else {
            execvp(argv[0], argv);
        }
        _exit(127);
    }
    if (pid > 0) {
        int status;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) { }
    }
}

void run_script(const char *path, const char *arg)
{
    char *argv[3];
    char *envs[1];

    argv[0] = (char *)path;
    argv[1] = (char *)(arg != NULL ? arg : "");
    argv[2] = NULL;
    run_argv(path, argv, envs, 0);
}

/*
 * Execute an ipc_cmd-style command template (e.g. "ipc_cmd -t %s" or
 * QUERY_STRING="action=step&dir=%s" /home/yi-hack/www/cgi-bin/ptz.sh")
 * directly with fork/exec instead of spawning /bin/sh via system().
 */
void run_command_pattern(const char *pattern, const char *arg)
{
    char buf[512];
    char *argv[20];
    char *envs[8];
    int argc = 0, envc = 0;

    if (strstr(pattern, "%s") != NULL) {
        if (snprintf(buf, sizeof(buf), pattern, arg != NULL ? arg : "") >= (int)sizeof(buf)) {
            return;
        }
    } else {
        if (snprintf(buf, sizeof(buf), "%s", pattern) >= (int)sizeof(buf)) {
            return;
        }
    }

    char *p = buf;
    while (*p != '\0' && argc < 19) {
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        char *start = p;
        char *w = p;
        char *r = p;
        char quote = '\0';
        while (*r != '\0') {
            char c = *r;
            if (quote != '\0') {
                if (c == quote) {
                    quote = '\0';
                } else {
                    *w++ = c;
                }
                r++;
            } else if (c == '"' || c == '\'') {
                quote = c;
                r++;
            } else if (c == ' ' || c == '\t') {
                break;
            } else {
                *w++ = c;
                r++;
            }
        }
        int more = (*r != '\0');
        *w = '\0';
        p = more ? r + 1 : r;

        char *eq = strchr(start, '=');
        char *c;
        int is_env = 0;
        if (eq != NULL && eq != start && argc == 0) {
            is_env = 1;
            for (c = start; c < eq; c++) {
                if (!((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') ||
                      (*c >= '0' && *c <= '9') || *c == '_')) {
                    is_env = 0;
                    break;
                }
            }
        }
        if (is_env && envc < 8) {
            envs[envc++] = start;
        } else if (!is_env) {
            argv[argc++] = start;
        }
    }

    if (argc == 0) {
        return;
    }
    argv[argc] = NULL;
    run_argv(NULL, argv, envs, envc);
}
