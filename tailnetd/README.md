# tailnetd

Minimal Tailscale forwarder for the yi-hack-MStar camera firmware.

`tailnetd` joins the camera to a Tailscale tailnet with
[tailscale-rs](https://github.com/tailscale/tailscale-rs) (Tailscale's official
Rust implementation) and forwards a list of TCP ports from the camera's
tailnet address to the same port on `127.0.0.1` (web UI on 80, RTSP on 554 by
default).

It runs in the tailscale-rs userspace stack (smoltcp netstack), so on the
camera it needs **no `/dev/net/tun`**, no kernel module, no `ip`/`iptables` and
no root privileges. The binary is static (armv7 musl), ~6.3 MB, and lives on
the SD card — the flash image does not change to carry it.

## Status and caveats

This is a prototype built on experimental upstream software:

- tailscale-rs is pre-1.0 and upstream says not to build production software
  with it until its cryptography is audited. 32-bit ARM is not a supported
  platform there either (CI covers x86_64 and aarch64 only, upstream closed
  the armv7 CI request as not planned); the armv7 build here works in testing
  but is not covered by their CI.
- No Tailscale Serve/Funnel, no MagicDNS/DNS forwarding, no subnet router or
  exit node, no SSH/Taildrop, no HTTPS certs. Reach the camera by its tailnet
  IP (or add your own DNS), and restrict access with ACLs/tags on the tailnet.
- Direct connections are a work in progress upstream; traffic may fall back to
  DERP relays (higher latency, lower throughput). The control-plane client
  panics when the network goes away (upstream issue #439); `tailnetd` is built
  with `panic = "abort"` and the boot script supervises it, so the process is
  restarted 10 s after such a panic.
- tailscale-rs binds its UDP sockets with the kernel default receive buffer
  (upstream issue #527). The camera sets `rmem_max` to 160 KiB in
  `/etc/init.d/rcS`, so heavy downloads over the tunnel can throttle TCP until
  the upstream fix (or a local patch of `ts_runtime` with `socket2`) lands.
- Memory/CPU on the 64 MiB camera is unmeasured on real hardware; community
  measurements on comparable low-end routers put peak RSS around 7.5–8.6 MB.
  DERP/direct throughput on the Cortex-A7 has not been benchmarked either.

## Build

```sh
./scripts/build-tailnetd.sh            # -> out/tailnetd/tailnetd
```

Requirements on the build host: `docker`, `rustup` with a toolchain that has
the `armv7-unknown-linux-musleabihf` target (the script adds the target if
missing).

The script builds inside a Debian bookworm container
(`tailnetd/Dockerfile`: `build-essential`, `gcc-arm-linux-gnueabihf`,
`libc6-dev-armhf-cross`), using the host toolchain (mounted at
`/mnt/rustup`/`/mnt/cargo`) and its bundled `rust-lld` for the static link:

- `aws-lc-sys` C/asm is compiled with gcc 12 for armv7 hard-float
  (`-march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard`). The MStar vendor
  toolchain (linaro gcc 4.8.3 / binutils 2.24) cannot assemble it:
  `aesv8-armx.S` uses `.cfi_offset d8...`, which the old assembler rejects.
- The static musl link is done by `rust-lld` with
  `-C link-self-contained=yes` (set only for the armv7 musl target, not as a
  global `RUSTFLAGS`, which would break the host build scripts).
- The release profile is `opt-level = "z"`, LTO, `codegen-units = 1`,
  `panic = "abort"`, `strip = true` (6,566,204 B stripped).

Why not the vendor glibc 2.19 sysroot: a binary linked against the old linaro
sysroot with the old linaro driver does run on glibc 2.18/2.19, but binaries
linked by newer binutils against that same sysroot segfault at startup inside
glibc 2.19's `_dl_relocate_object`. The static musl build avoids the host
glibc question entirely and is the artifact to use.

## Install on the camera

The firmware side (`/home/yi-hack/script/tailnet.sh`, started from
`system.sh`) supervises the binary from the SD card:

```
/tmp/sd/yi-hack/bin/tailnetd                    the binary (copy from out/tailnetd/)
/tmp/sd/yi-hack/etc? -> no; config lives in /home/yi-hack/etc/tailnet.conf
/tmp/sd/yi-hack/tailscale/tsrs_keys.json        node keys and state (created on first run)
/tmp/sd/yi-hack/tailnetd.log                    daemon log (auth URL appears here)
```

Steps:

1. Copy `out/tailnetd/tailnetd` to `/tmp/sd/yi-hack/bin/tailnetd` on a FAT32
   SD card inserted in the camera (the `yi-hack/bin` directory already exists
   if you keep other SD utilities there).
2. Open the camera web UI -> **Tailnet** page:
   - *Enabled*: on
   - *Auth key*: a Tailscale auth key (use a tagged key, e.g.
     `tag:camera`, to avoid key expiry), or leave empty to link interactively
   - *Hostname*: the name the camera gets on the tailnet
   - *Ports*: `80,554` (web UI and RTSP) by default
3. Save and reboot the camera. With an auth key the node links on the first
   boot. Without one, the control runner logs a login URL in
   `/tmp/sd/yi-hack/tailnetd.log`; open it in a browser to approve the node.
   Clear the auth key from the UI once the camera is linked (the state in
   `tsrs_keys.json` is then used).
4. Find the camera in the Tailscale admin console and reach it at
   `http://<tailnet-ip>/` or `rtsp://<tailnet-ip>:554/ch0_0.h264`.

The **Tailnet** page also shows whether the binary is installed on the SD card
and whether the daemon process is running (answered by `cgi-bin/tailnet.sh`).

The node keys on the SD card are the camera's tailnet identity: anyone who
copies the SD card can impersonate the node. Keep the card with the camera
and delete `tsrs_keys.json` (and remove the node in the admin console) when
decommissioning it.

## Manual run

```sh
tailnetd --key-file /tmp/sd/yi-hack/tailscale/tsrs_keys.json \
         --ports 80,554 --hostname yi-9fus [--auth-key tskey-auth-...] \
         [--control-url https://controlplane.tailscale.com]
```

Run with `RUST_LOG=debug` for verbose logs. `--help` lists every option.
