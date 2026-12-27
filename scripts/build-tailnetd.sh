#!/bin/sh
# Build the static armv7 (musl) tailnetd binary for the camera SD card.
#
# Usage: scripts/build-tailnetd.sh [output-dir]
#
# Runs cargo inside a Debian bookworm container (arm-linux-gnueabihf-gcc for
# the aws-lc C code, rust-lld from the host toolchain for the musl link), so
# the host needs docker and a rustup toolchain that has the
# armv7-unknown-linux-musleabihf target. Default output:
#   out/tailnetd/tailnetd
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
IMAGE=${TAILNETD_BUILD_IMAGE:-yi-armv7-rust:bookworm}
OUT_DIR=${1:-$ROOT/out/tailnetd}
RUSTUP_HOME=${RUSTUP_HOME:-$HOME/.rustup}
CARGO_HOME=${CARGO_HOME:-$HOME/.cargo}

command -v docker >/dev/null 2>&1 || { echo "ERROR: docker is required" >&2; exit 1; }
command -v rustup >/dev/null 2>&1 || { echo "ERROR: rustup is required (rust toolchain with the armv7 musl target)" >&2; exit 1; }

if ! rustup target list --installed 2>/dev/null | grep -q '^armv7-unknown-linux-musleabihf$'; then
    echo ">>> installing rust target armv7-unknown-linux-musleabihf"
    rustup target add armv7-unknown-linux-musleabihf
fi

TC=""
for d in "$RUSTUP_HOME"/toolchains/*; do
    if [ -d "$d/lib/rustlib/armv7-unknown-linux-musleabihf" ]; then
        TC=$d
        break
    fi
done
[ -n "$TC" ] || { echo "ERROR: no toolchain with armv7-unknown-linux-musleabihf under $RUSTUP_HOME" >&2; exit 1; }
TCDIR=$(basename "$TC")
LLD=$(find "$TC" -name rust-lld | head -1)
[ -n "$LLD" ] || { echo "ERROR: rust-lld not found in $TC" >&2; exit 1; }
LLD_IN=/mnt/rustup/${LLD#"$RUSTUP_HOME"/}

if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
    echo ">>> building container image $IMAGE"
    docker build -q -t "$IMAGE" -f "$ROOT/tailnetd/Dockerfile" "$ROOT/tailnetd"
fi

mkdir -p "$OUT_DIR"
echo ">>> building tailnetd (static armv7 musl) with $TCDIR"
docker run --rm \
    --user "$(id -u):$(id -g)" \
    -v "$ROOT":/work \
    -v "$OUT_DIR":/out \
    -v "$RUSTUP_HOME":/mnt/rustup:ro \
    -v "$CARGO_HOME":/mnt/cargo \
    -w /work/tailnetd \
    -e HOME=/tmp \
    -e RUSTUP_HOME=/mnt/rustup \
    -e CARGO_HOME=/mnt/cargo \
    -e PATH="/mnt/rustup/toolchains/$TCDIR/bin:/usr/local/bin:/usr/bin:/bin" \
    "$IMAGE" bash -c '
set -eu
cat > /tmp/cc-arm.sh <<EOF
#!/bin/sh
exec /usr/bin/arm-linux-gnueabihf-gcc -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard "\$@"
EOF
chmod +x /tmp/cc-arm.sh
export CC_armv7_unknown_linux_musleabihf=/tmp/cc-arm.sh
export CARGO_TARGET_ARMV7_UNKNOWN_LINUX_MUSLEABIHF_LINKER="'"$LLD_IN"'"
export CARGO_TARGET_ARMV7_UNKNOWN_LINUX_MUSLEABIHF_RUSTFLAGS="-C link-self-contained=yes"
cargo build --release --target armv7-unknown-linux-musleabihf
install -m 0755 target/armv7-unknown-linux-musleabihf/release/tailnetd /out/tailnetd
'

BIN="$OUT_DIR/tailnetd"
ls -la "$BIN"
file "$BIN" 2>/dev/null || true
sha256sum "$BIN"
echo ">>> copy $BIN to /tmp/sd/yi-hack/bin/tailnetd on the camera SD card"
