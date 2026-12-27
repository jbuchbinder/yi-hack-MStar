<p align="center">
	<img height="200" src="https://user-images.githubusercontent.com/39277388/85948999-59034780-b954-11ea-8fb3-c4c88727cf5b.png">
</p>

<p align="center">
	<a target="_blank" href="https://github.com/roleoroleo/yi-hack-MStar/releases">
		<img src="https://img.shields.io/github/downloads/roleoroleo/yi-hack-MStar/total.svg" alt="Releases Downloads">
	</a>
</p>

# Custom firmware for Yi camera based on MStar platform
This firmware is based on the work done by TheCrypt0
https://github.com/TheCrypt0/yi-hack-v4
It's a clone made for Yi cameras based on MStar platform.

**But you can't choose between TheCrypt0 and MStar: if your cam is based on Hi3518e Chipset then you have to use TheCrypt0, if your cam is based on MStar Infinity Chipset then you have to use MStar.**

I have no time to support the project, so feel free to clone/fork this git and modify it as you want.

## Table of Contents
- [Table of Contents](#table-of-contents)
- [Installation](#installation)
- [Contributing](#contributing-and-bug-reports)
- [Features](#features)
- [RTSP Server](#rtsp-server)
- [Performance](#performance)
- [Supported cameras](#supported-cameras)
- [Is my cam supported?](#is-my-cam-supported)
- [Home Assistant integration](#home-assistant-integration)
- [Tailnet (Tailscale) forwarder](#tailnet-tailscale-forwarder)
- [Build your own firmware](#build-your-own-firmware)
- [Unbricking](#unbricking)
- [License](#license)
- [Acknowledgments](#acknowledgments)
- [Disclaimer](#disclaimer)
- [Donation](#donation)

## Installation

### Install Procedure
1. Check if your cam is supported in the "Supported cameras" section and note the file prefix.
2. Format an SD Card as FAT32. It's recommended to format the card in the camera using the camera's native format function. If the card is already formatted, remove all the files.
3. Download the latest release from [the Releases page](https://github.com/roleoroleo/yi-hack-MStar/releases) based on the file prefix.
4. Extract the contents of the archive to the root of your SD card (for example home_y203c and sys_y203c).
5. Insert the SD Card and reboot the camera.
6. The yellow light will come ON and flash for roughly 30 seconds, which means the firmware is being flashed successfully. The camera will boot up.
7. The yellow light will come ON again for the final stage of flashing. This will take up to 2 minutes.
8. Blue light should come ON indicating that your WiFi connection has been successful (if not disable using app).
9. Go in the browser and access the web interface of the camera as a website (http://IP-CAM) where IP-CAM is the IP address of your cam and you can find it using the mobile app (Camera Settings --> Network Info --> IP Address). If the mobile app can't be paired, you may look for the IP on your router's portal (see connected devices).
10. Done.

### Online Update Procedure
1. Go to the "Maintenance" web page
2. Check if a new release is available
3. Click "Upgrade Firmware"
4. Wait for cam reboot

### Manual Update Procedure
Check the wiki: https://github.com/roleoroleo/yi-hack-MStar/wiki/Manual-firmware-upgrade


### Optional Utilities
Several [optional utilities](https://github.com/roleoroleo/yi-hack-utils) are avaiable, some supporting experimental features like text-to-speech.


## Contributing and Bug Reports
See [CONTRIBUTING](CONTRIBUTING.md)

---

## Features
This custom firmware contains features replicated from the [yi-hack-MStar](https://github.com/roleoroleo/yi-hack-MStar) project and similar to the [yi-hack-v4](https://github.com/TheCrypt0/yi-hack-v4) project.

- FEATURES
  - RTSP server - allows a RTSP stream of the video (high and/or low resolution) and audio (thanks to @PieVo for the work on MStar platform).
    - rtsp://IP-CAM/ch0_0.h264             (high res)
    - rtsp://IP-CAM/ch0_1.h264             (low res)
    - rtsp://IP-CAM/ch0_2.h264             (only audio)
  - ONVIF server (with support for stream, snapshot, ptz, presets, events and WS-Discovery) - standardized interfaces for IP cameras.
  - Snapshot service - allows to get a jpg with a web request.
    - http://IP-CAM/cgi-bin/snapshot.sh?res=low&watermark=yes        (select resolution: low or high, and watermark: yes or no)
    - http://IP-CAM/cgi-bin/snapshot.sh                              (default high without watermark)
  - Timelapse feature
  - MQTT events - Motion detection and baby crying detection through mqtt protocol.
  - MQTT configuration
  - Web server - web configuration interface.
  - SSH server - dropbear.
  - Telnet server - busybox.
  - FTP server.
  - FTP push: export mp4 video to an FTP server (thanks to @Catfriend1).
  - Authentication for HTTP, RTSP and ONVIF server.
  - Proxychains-ng - Disabled by default. Useful if the camera is region locked.
  - Original watermark image removed.
  - The possibility to change some camera settings (copied from official app):
    - camera on/off
    - video saving mode
    - detection sensitivity
    - motion detections (it depends on your cam and your plan)
    - baby crying detection
    - status led
    - ir led
    - rotate
    - ...
  - Management of motion detect events and videos through a web page.
  - View recorded video through a web page (thanks to @BenjaminFaal).
  - PTZ support through a web page (if the cam supports it).
  - PTZ presets.
  - The possibility to disable all the cloud features.
  - Swap File on SD.
  - Online firmware upgrade.
  - Load/save/reset configuration.
  - Tailnet (Tailscale) forwarder - optional SD-card daemon that links the camera to a tailnet in userspace and forwards TCP ports (web UI, RTSP); configured from the "Tailnet" web page.

- ADDITIONAL FEATURES
  - Google Drive synchronization - https://github.com/roleoroleo/yi-hack-MStar.gdrive
  - Microsoft OneDrive synchronization - https://github.com/denven/yihack-onedrive-uploader  
  - rsync synchronization thanks to @hetzbh - https://github.com/hermitcrabslab/yi-cams-backup

## RTSP Server
I wrote a daemon that reads the video stream directly from the kernel driver memory and sends it to an application based on live555.
I was inspired by the following topic:
- @andy2301 - [Ideas for the RSTP rtsp and rtsp2301](https://github.com/xmflsct/yi-hack-1080p/issues/5#issuecomment-294326131)

The RTSP server code derives from live555 - http://www.live555.com/ and from the archive rtsp2303_srcbin_20170414-1630.zip posted in the link above.

### RTSP audio support (many thanks to @PieVo for adding it)
The datapath of the audio is as follows:
Mic -> ADC -> Kernel sound driver -> TinyAlsa lib -> OMX ALSA plugin -> Camera application (rmm)

To maintain audio support for the original Yi application, the audio should be cloned at one of the steps with the following in mind:
- Kernel driver can be used by 1 "sink"
- TinyAlsa can only openend by one "sink"
- OMX libs are closed source and are not compatible with the "available" I1 SDK.

Audio support is implemented by replacing the original TinyAlsa library with a version that copies the read audio frames to a pipe. This pipe is read by the RTSP server. The RTSP server uses a patched WAVFileSource to read the audio data from the pipe. (Since it tries to read the WAV header 2x I saw no (quick) other way than to hardcode the PCM format into the WAVFileSource code.)

Additionally:
- The OMX ALSA library reads audio in 16-bit 16000Hz stereo, one channel is just empty. To reduce streaming bandwidth the TinyAlsa replacement library converts the stereo data to mono.
- To reduce streaming bandwidth even further, the 16-bit PCM data is converted to 8-bit uLaw and finally results in 128kbit/s.

## Performance
The performance of the cam is not so good (CPU, RAM, etc...).
If you enable all the services you may have some problems.
For example, enabling both rtsp streams is not recommended.
Disable cloud is recommended to save resources.

To reduce the CPU cost of the shell control plane, a few hot helpers are
compiled ARM binaries built by `src/yi-tools` during the standard build:

- `bin/yi-conf` replaces the `grep|cut` config reads used by the scripts
  (`get_config`).
- `bin/yi-watchdog` is the RTSP/MQTT/Wi-Fi watchdog; `script/wd.sh` is a
  thin wrapper that `exec`s it.
- `bin/yi-service` implements the service control plane (`rtsp`, `onvif`,
  `wsdd`, `ftpd`, `mqtt`, `mqtt-config`, `mp4record`, `all` start/stop/status);
  `script/service.sh` is a thin wrapper that `exec`s it.
- `script/yi-tls-bridge.sh` only dispatches to `bin/yi-tls-bridge` (`-S`
  supervisor, `-H` hint), which runs the TLS bridge/DNS/CA/key state machine.
- `www/cgi-bin/get_configs.sh`, `links.sh`, `service.sh`,
  `camera_settings.sh` and `snapshot.sh` are compiled handlers (the original
  shell sources remain under `src/www/httpd/cgi-bin/` as the fallback).
- The Tailnet page's status endpoint `www/cgi-bin/tailnet.sh` is a compiled
  handler in the same ELF (there is no shell source for it); it reports
  whether the tailnet service is enabled, whether `tailnetd` is on the SD card
  and whether the process is running.

## Supported cameras
Currently this project supports only the following cameras:

| Camera | Firmware | File prefix | Remarks |
| --- | --- | --- | --- |
| **Yi 1080p Home 4FUS** | 4.5.0* | y203c | - |
| **Yi 1080p Home 6FUS** | 4.5.0* | y203c | - |
| **Yi 1080p Home 9FUS** | 4.5.0* | y203c | - |
| **Yi 1080p Home BFUS** | 4.5.0* | y203c | - |
| **Yi 1080p Dome 6FUS** | 4.6.0* | h201c | Thanks to @skylarhays |
| **Yi 1080p Dome BFUS** | 4.6.0* | h201c | Thanks to @skylarhays |
| **Yi 1080p Dome 4FCN** | 4.6.0* | h201c | - |
| **Yi 1080p Home 4FUS** | 4.2.0* | y25 | - |
| **Yi 1080p Home 9FUS** | 4.2.0* | y25 | - |
| **XiaoYi Camera Y3 9FCN**| 4.2.0* | y25 | - |
| **Yi 1080p Home 6FUS** | 2.1.0* | y23 | - |
| **Yi 1080p Home 6FCN** | unknown | y203c | - |
| **Yi 1080p Home 4FCN** | unknown | y23 | - |
| **Yi 1080p Home 5FCN** | 2.1.0* | y23 | - |
| **YI Dome Camera X** | 4.0.0* | y30 | Experimental - https://github.com/roleoroleo/yi-hack-MStar/issues/262 |
| **YI Home Camera H7** | 4.4.0* | h307 | Experimental |
| **ieGeek IE80** | 8.0.0* | h305r | Experimental |


This firmware completely overwrite the original firmware.
So, USE AT YOUR OWN RISK.

**Do not try to use a fw on an unlisted model**

**Do not try to force the fw loading renaming the files**

## Is my cam supported?
If you want to know if your cam is supported, please check the serial number (first 4 letters) and the firmware version.
If both numbers appear in the same row in the table above, your cam is supported.
If not, check the other projects related to Yi cams:
- https://github.com/TheCrypt0/yi-hack-v4 and previous
- https://github.com/roleoroleo/yi-hack-Allwinner
- https://github.com/roleoroleo/yi-hack-Allwinner-v2

## Home Assistant integration
Are you using Home Assistant? Do you want to integrate your cam? Try these custom integrations:
- https://github.com/roleoroleo/yi-hack_ha_integration
- https://github.com/AlexxIT/WebRTC

You can also use the [web services](https://github.com/roleoroleo/yi-hack-MStar/wiki/Web-services-description) in Home Assistant -- here's one way to do that. (This example requires the nanotts optional utility to be installed on the camera.) Set up a rest_command in your configuration.yaml to call one of the [web services](https://github.com/roleoroleo/yi-hack-MStar/wiki/Web-services-description). 
```
rest_command:
  camera_announce:
    url: http://[camera address]/cgi-bin/speak.sh?lang={{language}}&voldb={{volume}}
    method: POST
    payload: "{{message}}"
```
Create an automation and use yaml in the action to send data to the web service. 
```
service: rest_command.camera_announce
data:
  language: en-US
  message: "All your base are belong to us."
  volume: '-8'
``` 

## Tailnet (Tailscale) forwarder
The web UI has a **Tailnet** page that can link the camera to a
[Tailscale](https://tailscale.com) tailnet through an optional forwarder
daemon, `tailnetd`, kept on the SD card (it is not part of the flash image).

- `tailnetd` is built from source in [`tailnetd/`](tailnetd/README.md) with
  `./scripts/build-tailnetd.sh` and copied to the SD card as
  `/tmp/sd/yi-hack/bin/tailnetd`. It is a static armv7 musl binary (~6.3 MB)
  using [tailscale-rs](https://github.com/tailscale/tailscale-rs) in userspace
  mode: no `/dev/net/tun`, no kernel module, no root needed.
- Configuration lives in `/home/yi-hack/etc/tailnet.conf` and is edited on the
  Tailnet page: enable/disable, Tailscale auth key (or leave empty to link via
  the login URL printed in `/tmp/sd/yi-hack/tailnetd.log`), the hostname to
  request and the comma separated TCP ports to forward from the tailnet to
  `127.0.0.1` (default `80,554` = web UI and RTSP).
- `/home/yi-hack/script/tailnet.sh` starts the daemon at boot (from
  `system.sh`) under a restart loop; node keys are kept on the SD card in
  `/tmp/sd/yi-hack/tailscale/tsrs_keys.json`. The page shows whether the
  binary is present on the SD card and whether the daemon is running.
- Limitations: tailscale-rs is experimental upstream (no MagicDNS/Serve/Funnel,
  no subnet router/exit node, 32-bit ARM is not an upstream-supported target,
  network-loss panics are handled by restarting the daemon, UDP receive
  buffers are not tuned yet). Use ACLs/tags on the tailnet to restrict who can
  reach the forwarded ports. Details and manual usage are in
  [`tailnetd/README.md`](tailnetd/README.md).

## Build your own firmware
If you want to build your own firmware, clone this git and compile using a linux machine.

### What you need

1. **Toolchain** — the vendor cross compiler from the MStar MSC3XX SDK
   (`arm-linux-gnueabihf-4.8.3-201404`, glibc 2.19). The scripts expect it at
   `/opt/yi/arm-linux-gnueabihf-4.8.3-201404`; if yours is unpacked elsewhere, link it instead of
   editing the ~30 scripts that use that path, e.g. for a toolchain at
   `/opt/arm-linux-gnueabihf-4.8.3-201404`:
   `mkdir -p /opt/yi && ln -s /opt/arm-linux-gnueabihf-4.8.3-201404 /opt/yi/arm-linux-gnueabihf-4.8.3-201404`.
2. **Image tools** — the stock jffs2 images are unpacked with `jefferson`
   (`pip install jefferson`) or mounted with `mtdram`/`mtdblock` (kernel modules, root). Packing needs
   `mkfs.jffs2` / `jffs2dump` (mtd-utils) and `7za` (p7zip-full).
3. **Build host** — the vendor gcc is 32-bit, so on a 64-bit host it needs the i386 runtime libs.
   A Debian bookworm container image works well (the community image
   https://hub.docker.com/r/borodiliz/yi-hack also exists); the set used for this fork is:

   ```dockerfile
   FROM debian:bookworm
   ENV DEBIAN_FRONTEND=noninteractive
   RUN dpkg --add-architecture i386 && apt-get update -qq && apt-get install -y -qq --no-install-recommends \
       build-essential autoconf automake libtool cmake pkg-config wget curl \
       ca-certificates bzip2 xz-utils rsync file python3 perl patch bison flex \
       texinfo unzip git gawk sed gettext libtool-bin yui-compressor libxml2-utils \
       libc6:i386 libstdc++6:i386 zlib1g:i386 \
       mtd-utils p7zip-full python3-pip python3-setuptools \
       && pip3 install --no-cache-dir --break-system-packages jefferson
   ```

   Run the scripts inside it as root, with the repo and `/opt` mounted. Because root inside the
   container is not the checkout owner, git refuses the submodules unless `safe.directory` is forced:

   ```bash
   docker run --rm --network none --user 0:0 \
     -e GIT_CONFIG_COUNT=1 -e GIT_CONFIG_KEY_0=safe.directory -e GIT_CONFIG_VALUE_0='*' \
     -v "$PWD":/work -v /opt:/opt -w /work yi-mstar-build:bookworm bash -c './scripts/compile.sh'
   ```

   The container writes files as root; afterwards return them to your user, e.g.
   `chown -R 1000:1000 out sysroot build stock_firmware`.
4. **Optional: the `tailnetd` forwarder** — built separately from the image with
   `./scripts/build-tailnetd.sh`, which needs `docker` and a `rustup` toolchain with the
   `armv7-unknown-linux-musleabihf` target on the host (it uses the `tailnetd/Dockerfile` image
   `yi-armv7-rust:bookworm`; the vendor toolchain is not used for it). Output:
   `out/tailnetd/tailnetd`, copied to the SD card — see [Tailnet (Tailscale) forwarder](#tailnet-tailscale-forwarder)
   and [`tailnetd/README.md`](tailnetd/README.md).

### Stock firmware sources
`pack_fw.sh` does not build an image from nothing: it overlays `build/` onto the stock partitions,
so it needs the original `home` and `sys` (rootfs) partition images for the target variant. Two
sources work:

- **Dump from your own camera (preferred)** — this is the only way to keep the device's exact
  stock version. Put the images in `stock_firmware/<file prefix>/` as `home_<id>.jffs2` and
  `sys_<id>.jffs2` (raw MTD dumps), or as `home_<id>.tgz` / `sys_<id>.tgz` holding the extracted
  directory trees. See `stock_firmware/README.md`.
- **Upstream release images (fallback when no dump exists)** — the release asset
  `<id>_<VERSION>.tgz` from https://github.com/roleoroleo/yi-hack-MStar/releases (use the tag that
  matches `VERSION` in this repo) contains the raw jffs2 files `home_<id>` and `sys_<id>` for that
  variant, built from that variant's stock partitions:

  ```bash
  curl -sLO https://github.com/roleoroleo/yi-hack-MStar/releases/download/0.5.8/y203c_0.5.8.tgz
  tar xzf y203c_0.5.8.tgz
  cp home_y203c stock_firmware/y203c/home_y203c.jffs2
  cp sys_y203c  stock_firmware/y203c/sys_y203c.jffs2
  ```

  Same variant and version, so the overlay produces an equivalent image; the trade-off is that the
  base is upstream's stock baseline instead of your camera's dump. Swap in real dumps and rerun the
  extraction/packing steps whenever you have them.

### Pick the variant
Use the "Supported cameras" table with both the serial prefix (first 4 characters) and the stock
firmware version — one prefix can match two rows (e.g. 9FUS with 4.5.0* → y203c, 9FUS with 4.2.0*
→ y25). Never flash files from another row.

### Procedure (one variant)
1. `git submodule update --init` (once per checkout).
2. `./scripts/compile.sh` — builds every module into `build/`. It deletes `build/` first, and the
   module-filter argument does not change that, so always compile all modules and recompile after
   any commit (an older `build/` silently ships stale files).
3. `./scripts/init_sysroot.sh <id>` — unpacks `stock_firmware/<id>/` into
   `sysroot/<id>/{home,rootfs}`. Delete `sysroot/<id>` first to re-extract (the script refuses an
   existing directory). With `jefferson` on PATH it unpacks the jffs2 images (both the modern layout,
   which writes the tree directly to the destination, and the older `fs_1/` layout); without it the
   images are mounted through `mtdram`/`mtdblock` and need root.
4. `./scripts/pack_fw.sh <id>` — overlays `build/rootfs` + `build/home`, drops `iperf`/`back.bin`,
   patches `init.sh`, refreshes `defaults.7z`, `version` and `model_suffix`, and writes
   `out/<id>/home_<id>`, `out/<id>/sys_<id>` and `<id>_<VERSION>.tgz`.
5. Verify the result by unpacking it (not from the pack log): `jffs2dump -c -e out/<id>/home_<id>`
   (and `sys_<id>`) exits 0; in the unpacked home tree check `yi-hack/version` equals `VERSION`,
   `model_suffix` equals `<id>`, `yi-hack/bin/yi-{conf,service,watchdog,tls-bridge}` and
   `www/cgi-bin/*.sh` are ARM EABI5 ELF files, `zcat www/js/jquery.min.js.gz` shows the expected
   jQuery version, and the speak page is linked; the tailnet pieces are present too:
   `yi-hack/etc/tailnet.conf` (defaults `TAILNET_ENABLE=no`, `TAILNET_PORTS=80,554`), an executable
   `yi-hack/script/tailnet.sh` called from `system.sh`, `www/pages/tailnet.html.gz`, the
   `?page=tailnet` nav link in `www/index.html.gz` and the `www/cgi-bin/tailnet.sh` ELF; in the
   sys tree `etc/init.d/yi-hack` exists and `bin/iperf` does not.
6. Flash: FAT32 SD card with all files removed, copy `home_<id>` and `sys_<id>` to the card root
   (or extract the tgz there), insert and power on. Back up the camera partitions first — the
   firmware overwrites the stock system.

`*_all.sh` wrappers (`init_sysroot.all.sh`, `pack_fw.all.sh`) loop over every variant in
`scripts/common.sh` and therefore need stock images for all of them.

### Host-side tests
`sh src/yi-tools/test-cgi.sh` compiles `yi-cgi.c` with the host gcc and checks the compiled
`get_configs.sh` / `service.sh` / `tailnet.sh` handlers (including parity with the shell config
fallbacks) against an isolated fixture; run it after touching `src/yi-tools/` or
`src/www/httpd/cgi-bin/`.


### Dev tips
- If you kill the "rmm" process, the watchdog will reset the camera. This can be prevented by kicking it yourself in a seperate shell: while [ 1 ] ; do sleep 1; echo .; echo V > /dev/watchdog; done
- The "rmm" process can be started with a different set of OMX Libraries by setting environment variables OMX_LIB_PATH and LD_LIBRARY_PATH. That way you dont have to overwrite the original files and possibly brick the system. For instance: OMX_LIB_PATH=/tmp/sd/test/ms LD_LIBRARY_PATH=/home/lib:/lib:/usr/lib:/usr/local/lib:/tmp/sd/test/ms:/home/app/locallib /home/app/rmm
- The I1 SDK is not compatible with this camera. When using the OMX libraries from the system with the headers from the SDK, most applications end up with a "Floating point exception". Possibly the headers do not match the libraries or one of the kernel interfaces.

## Unbricking
If your camera doesn't start repeat the hack as described above (with a lower/higher version) .
You can use the same procedure even if you have a backup copy of the original partitions.
If the bootloader works correctly the camera will restart.

----

## License
[GPLv3](https://choosealicense.com/licenses/gpl-3.0/)

## Acknowledgments
Special thanks to the following people for the previous projects I started from.
- @TheCrypt0 - [https://github.com/TheCrypt0/yi-hack-v4](https://github.com/TheCrypt0/yi-hack-v4)
- @andy2301 - [Ideas for the RTSP](https://github.com/xmflsct/yi-hack-1080p/issues/5#issuecomment-298093437)
- All the people who worked on the previous projects "yi-hack".

## DISCLAIMER
**NOBODY BUT YOU IS RESPONSIBLE FOR ANY USE OR DAMAGE THIS SOFTWARE MAY CAUSE. THIS IS INTENDED FOR EDUCATIONAL PURPOSES ONLY. USE AT YOUR OWN RISK.**

## Donation
If you like this project, you can buy roleo a beer :)

Click [here](https://www.paypal.com/cgi-bin/webscr?cmd=_donations&business=JBYXDMR24FW7U&currency_code=EUR&source=url) or use the below QR code to donate via PayPal
<p align="center">
  <img src="https://github.com/roleoroleo/yi-hack-MStar/assets/39277388/35b9db58-4013-4bf9-845c-2028a769662d"/>
</p>
