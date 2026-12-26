# stock_firmware

`scripts/pack_fw.sh` overlays the compiled `build/` tree onto the stock partitions, so each variant
needs its stock `home` and `sys` (rootfs) images here before `scripts/init_sysroot.sh` can run.

## Expected layout

One directory per file prefix (same id as in `scripts/common.sh`, e.g. `y203c`, `y25`, `h201c`):

- `stock_firmware/<id>/home_<id>.jffs2` and `stock_firmware/<id>/sys_<id>.jffs2`
  — raw MTD partition dumps, packed little-endian jffs2 (unpacked with `jefferson`, or mounted via
  the `mtdram`/`mtdblock` kernel modules if `jefferson` is not installed).
- or `stock_firmware/<id>/home_<id>.tgz` and `stock_firmware/<id>/sys_<id>.tgz`
  — tar archives whose top level is the extracted file tree of each partition.

Files are gitignored; only `.gitkeep` is tracked.

## Where to get the images

- **Your own camera** — the preferred source: dump the `home` and `sys`/`rootfs` MTD partitions of
  the device before flashing, so the build keeps that camera's exact stock version.
- **Upstream release assets** — when no dump exists, the release for this repo's `VERSION` at
  https://github.com/roleoroleo/yi-hack-MStar/releases ships `home_<id>` and `sys_<id>` (raw jffs2)
  inside `<id>_<VERSION>.tgz`, already built from that variant's stock partitions:

  ```bash
  curl -sLO https://github.com/roleoroleo/yi-hack-MStar/releases/download/0.5.8/y203c_0.5.8.tgz
  tar xzf y203c_0.5.8.tgz          # -> home_y203c, sys_y203c (Linux jffs2 filesystem, little endian)
  cp home_y203c stock_firmware/y203c/home_y203c.jffs2
  cp sys_y203c  stock_firmware/y203c/sys_y203c.jffs2
  ```

  Same variant, same version; the trade-off is upstream's stock baseline instead of your own dump.
  Replace the two `.jffs2` files with real dumps and rerun `scripts/init_sysroot.sh <id>` and
  `scripts/pack_fw.sh <id>` when you have them.

## Usage

```bash
./scripts/init_sysroot.sh <id>   # unpacks stock_firmware/<id>/ into sysroot/<id>/{home,rootfs}
./scripts/pack_fw.sh <id>        # writes out/<id>/{home_<id>,sys_<id>,<id>_<VERSION>.tgz}
```

Delete an existing `sysroot/<id>` before re-running `init_sysroot.sh` — the script refuses to
extract into a directory that already has `home/` and `rootfs/`.
