#!/bin/sh
# Host regression tests for yi-service (compiled script/service.sh).
# Golden command lines and ONVIF config output, using PATH stubs.
set -u
D=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/yisvc.XXXXXX")
trap 'pkill -f "$T/" 2>/dev/null; rm -rf "$T" /tmp/go2rtc.yaml /tmp/onvif_simple_server.conf' EXIT
BIN="$T/yi-service"
PASS=0; FAIL=0
gcc -std=gnu99 -Os -Wall -Wextra -Werror -o "$BIN" "$D/yi-service.c" || exit 1

setup() {
    rm -rf "$T/bin" "$T/etc" "$T/procroot" "$T/model_suffix" "$T/version"
    mkdir -p "$T/bin" "$T/etc" "$T/procroot/proc"
    printf 'y203c\n' > "$T/model_suffix"
    printf '1.0.0\n' > "$T/version"
    printf 'America/New_York\n' > "$T/etc/TZ"
    for cmd in h264grabber_l h264grabber_h h264grabber2_l h264grabber2_h rRTSPServer \
               rtsp_server_yi wsd_simple_server tcpsvd ftpd pure-ftpd mqttv4 \
               mqtt-config ipc2file onvif_notify_server; do
        printf '#!/bin/sh\necho "%s $*" >> "%s/cmd.log"\n' "$cmd" "$T" > "$T/bin/$cmd"
        chmod +x "$T/bin/$cmd"
    done
    : > "$T/cmd.log"
}
expect() { # label expected-file
    if diff -u "$2" "$T/expected" >/dev/null; then
        echo "PASS: $1"; PASS=$((PASS+1))
    else
        echo "FAIL: $1"; diff -u "$2" "$T/expected" | head -20; FAIL=$((FAIL+1))
    fi
}
check() { # label condition-cmd...
    label=$1; shift
    if "$@"; then echo "PASS: $label"; PASS=$((PASS+1)); else echo "FAIL: $label"; FAIL=$((FAIL+1)); fi
}

run() { # query... ; sets $T/cmd.log (sorted)
    PATH="$T/bin:$PATH" YI_HACK_PREFIX="$T" "$BIN" "$@" > "$T/out" 2>/dev/null
    sleep 0.3
    sort "$T/cmd.log" > "$T/got.cmds"
}

# dummy watchdog so rtsp start does not spawn the delayed watchdog
bash -c 'exec -a yi-watchdog sleep 120' & WD_PID=$!
cleanup_wd() { kill "$WD_PID" 2>/dev/null; }
trap 'cleanup_wd; pkill -f "$T/" 2>/dev/null; rm -rf "$T" /tmp/go2rtc.yaml /tmp/onvif_simple_server.conf' EXIT
sleep 0.2

# 1. rtsp standard both
setup
cat > "$T/etc/system.conf" <<'EOF'
RTSP=yes
RTSP_ALT=standard
RTSP_STREAM=both
RTSP_AUDIO=no
RTSP_PORT=554
EOF
run rtsp start
sort > "$T/expected" <<EOF
h264grabber_l -m y203c -r low -f
h264grabber_h -m y203c -r high -f
rRTSPServer -r both -c h264 -C h264 -a no -p 554
EOF
expect "rtsp standard both" "$T/got.cmds"

# 2. rtsp low pcm auth slot
setup
printf 'h305r\n' > "$T/model_suffix"
cat > "$T/etc/system.conf" <<'EOF'
RTSP=yes
RTSP_ALT=standard
RTSP_STREAM=low
RTSP_AUDIO=pcm
RTSP_AUDIO_NR_LEVEL=12
RTSP_PORT=8554
RTSP_USE_SLOT=yes
USERNAME=admin
PASSWORD=secret
EOF
run rtsp start
sort > "$T/expected" <<EOF
h264grabber2_l -S -2 -m h305r -r low -f
rRTSPServer -r low -c h264 -a pcm -p 8554 -u admin -w secret -n 12
EOF
expect "rtsp low pcm auth slot" "$T/got.cmds"

# 3. onvif configuration file (both profiles, user, G711)
setup
cat > "$T/etc/system.conf" <<'EOF'
RTSP=yes
RTSP_ALT=standard
RTSP_STREAM=high
ONVIF_PROFILE=both
ONVIF_WM_SNAPSHOT=yes
ONVIF_AUDIO_BC=G711
ONVIF_ENABLE_MEDIA2=yes
ONVIF_ENABLE_IMAGING=no
ONVIF_EMPTY_IF_UNKNOWN=yes
ONVIF_FAULT_IF_UNKNOWN=no
ONVIF_FAULT_IF_SET=yes
ONVIF_SYNOLOGY_NVR=no
RTSP_AUDIO=aac
USERNAME=admin
PASSWORD=pw
HTTPD_PORT=8080
RTSP_PORT=8554
EOF
PATH="$T/bin:$PATH" YI_HACK_PREFIX="$T" "$BIN" onvif start null null >/dev/null 2>&1
cat > "$T/expected" <<'EOF'
model=Yi Hack
manufacturer=Yi
firmware_ver=1.0.0
hardware_id=AAAA
serial_num=AAAAAAAAAAAAAAAAAAAA
ifs=wlan0
port=8080
scope=onvif://www.onvif.org/Profile/Streaming
scope=onvif://www.onvif.org/Profile/T
scope=onvif://www.onvif.org/hardware
scope=onvif://www.onvif.org/name
adv_enable_media2=1
adv_enable_imaging=0
adv_empty_if_unknown=1
adv_fault_if_unknown=0
adv_fault_if_set=1
adv_synology_nvr=0

user=admin
password=pw

#Profile 0
name=Profile_0
width=1920
height=1080
url=rtsp://admin:pw@%s:8554/ch0_0.h264
snapurl=http://admin:pw@%s:8080/cgi-bin/snapshot.sh?res=high&watermark=yes
type=H264
audio_encoder=aac
audio_decoder=G711

#Profile 1
name=Profile_1
width=640
height=360
url=rtsp://admin:pw@%s:8554/ch0_1.h264
snapurl=http://admin:pw@%s:8080/cgi-bin/snapshot.sh?res=low&watermark=yes
type=H264
audio_encoder=aac
audio_decoder=G711

#EVENT
events=3
#Event 0
topic=tns1:VideoSource/MotionAlarm
source_name=Source
source_type=tt:ReferenceToken
source_value=VideoSourceToken
input_file=/tmp/onvif_notify_server/motion_alarm
#Event 1
topic=tns1:RuleEngine/MyRuleDetector/PeopleDetect
source_name=VideoSourceConfigurationToken
source_type=xsd:string
source_value=VideoSourceToken
input_file=/tmp/onvif_notify_server/human_detection
#Event 2
topic=tns1:RuleEngine/MyRuleDetector/VehicleDetect
source_name=VideoSourceConfigurationToken
source_type=xsd:string
source_value=VideoSourceToken
input_file=/tmp/onvif_notify_server/vehicle_detection
#Event 3
topic=tns1:RuleEngine/MyRuleDetector/DogCatDetect
source_name=VideoSourceConfigurationToken
source_type=xsd:string
source_value=VideoSourceToken
input_file=/tmp/onvif_notify_server/animal_detection
#Event 4
topic=tns1:RuleEngine/MyRuleDetector/BabyCryingDetect
source_name=VideoSourceConfigurationToken
source_type=xsd:string
source_value=VideoSourceToken
input_file=/tmp/onvif_notify_server/baby_crying
#Event 5
topic=tns1:AudioAnalytics/Audio/DetectedSound
source_name=AudioSourceConfigurationToken
source_type=tt:ReferenceToken
source_value=AudioSourceToken
input_file=/tmp/onvif_notify_server/sound_detection
EOF
# /tmp/mmap.info may not exist on the host: normalize the two fields
sed -i 's/^hardware_id=.*/hardware_id=AAAA/; s/^serial_num=.*/serial_num=AAAAAAAAAAAAAAAAAAAA/' "$T/expected"
sed -i 's/^hardware_id=.*/hardware_id=AAAA/; s/^serial_num=.*/serial_num=AAAAAAAAAAAAAAAAAAAA/' /tmp/onvif_simple_server.conf
if diff -u "$T/expected" /tmp/onvif_simple_server.conf >/dev/null; then
    echo "PASS: onvif conf"; PASS=$((PASS+1))
else
    echo "FAIL: onvif conf"; diff -u "$T/expected" /tmp/onvif_simple_server.conf | head -20; FAIL=$((FAIL+1))
fi
check "onvif conf mode 600" test "$(stat -c %a /tmp/onvif_simple_server.conf)" = 600

# 4. all start keeps the shell's quirk: ftpd not started, onvif profiles absent
setup
cat > "$T/etc/system.conf" <<'EOF'
RTSP=yes
RTSP_ALT=standard
RTSP_STREAM=low
RTSP_AUDIO=no
ONVIF_PROFILE=low
ONVIF_WM_SNAPSHOT=no
ONVIF_AUDIO_BC=G711
HTTPD_PORT=80
BUSYBOX_FTPD=yes
EOF
run all start
sort > "$T/expected" <<EOF
h264grabber_l -m y203c -r low -f
ipc2file 
mqtt-config 
mqttv4 
onvif_notify_server --conf_file /tmp/onvif_simple_server.conf
rRTSPServer -r low -c h264 -a no -p 554 -b ulaw
wsd_simple_server --pid_file /var/run/wsd_simple_server.pid --if_name wlan0 --xaddr http://%s/onvif/device_service -m $(hostname) -n Yi
EOF
expect "all start command set" "$T/got.cmds"
check "all start omits ftpd" sh -c "! grep -q tcpsvd '$T/got.cmds'"
check "all start onvif has no profile" sh -c "! grep -q 'name=Profile' /tmp/onvif_simple_server.conf"
check "all start onvif has no watermark" sh -c "! grep -q watermark /tmp/onvif_simple_server.conf"

# 5. ftpd selection
setup
printf 'BUSYBOX_FTPD=no\n' > "$T/etc/system.conf"
run ftpd start
printf 'pure-ftpd -B\n' > "$T/expected"
expect "ftpd pure default" "$T/got.cmds"
setup
printf 'BUSYBOX_FTPD=no\n' > "$T/etc/system.conf"
run ftpd start busybox
printf 'tcpsvd -vE 0.0.0.0 21 ftpd -w\n' > "$T/expected"
expect "ftpd busybox param" "$T/got.cmds"

# 6. status via /proc fixture
setup
mkdir -p "$T/procroot/proc/101"
printf 'rRTSPServer\n' > "$T/procroot/proc/101/comm"
printf 'rRTSPServer\0' > "$T/procroot/proc/101/cmdline"
PATH="$T/bin:$PATH" YI_PROC_ROOT="$T/procroot" YI_HACK_PREFIX="$T" "$BIN" rtsp status > "$T/out"
check "status started" grep -qx started "$T/out"
PATH="$T/bin:$PATH" YI_PROC_ROOT="$T/procroot" YI_HACK_PREFIX="$T" "$BIN" mqtt status > "$T/out"
check "status stopped" grep -qx stopped "$T/out"

# 7. stop kills matching process (argv0 basename match)
setup
printf 'RTSP=yes\nRTSP_ALT=standard\nRTSP_STREAM=low\n' > "$T/etc/system.conf"
bash -c 'exec -a rRTSPServer sleep 60' & P=$!
sleep 0.2
PATH="$T/bin:$PATH" YI_HACK_PREFIX="$T" "$BIN" rtsp stop >/dev/null 2>&1
sleep 0.2
if kill -0 "$P" 2>/dev/null; then echo "FAIL: rtsp stop"; FAIL=$((FAIL+1)); kill "$P"; else echo "PASS: rtsp stop kills daemon"; PASS=$((PASS+1)); fi

# 8. too few args is a silent no-op
setup
PATH="$T/bin:$PATH" YI_HACK_PREFIX="$T" "$BIN" > "$T/out"
check "no args exits silently" test ! -s "$T/out"
check "no args exit 0" test $? -eq 0

cmp_done=1
[ "$FAIL" -eq 0 ] || cmp_done=0
echo "== $PASS passed, $FAIL failed"
exit $((1 - cmp_done))
