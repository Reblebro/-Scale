#!/bin/sh
set -eu
cd -- "$(dirname -- "$0")"
: "${SCALE_DLSS_PROJECT:?Set a valid NVIDIA NGX project identifier}"
: "${SCALE_DLSS_DATA:?Set a writable NVIDIA NGX data directory}"
export SCALE_RT_SHADER="$PWD/experiments/rtx/game-shadow.spv"
exec ./scale-frontier-dlss-experimental --no-save --windowed "$@"
