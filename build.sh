#!/bin/sh
# Builds all three steps for an x86_64 QNX 8.0 target.
# First run:  source ~/qnx800/qnxsdp-env.sh
# For a Raspberry Pi 4 or other 64-bit Arm target:  ARCH=aarch64le ./build.sh
set -e
command -v qcc >/dev/null 2>&1 || { echo "qcc not found. Source qnxsdp-env.sh first."; exit 1; }
ARCH=${ARCH:-x86_64}
cd "$(dirname "$0")"
for s in step1 step2 step3; do
    mkdir -p "build/$s"
    qcc -Vgcc_nto"$ARCH" -Wall -Wextra -o "build/$s/monitor" "$s/monitor.c"
    qcc -Vgcc_nto"$ARCH" -Wall -Wextra -o "build/$s/sensor" "$s/sensor.c"
done
echo "BUILD OK: programs are in build/step1, build/step2 and build/step3"
