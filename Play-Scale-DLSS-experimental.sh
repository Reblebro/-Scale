#!/bin/sh
set -eu
cd -- "$(dirname -- "$0")"
# Unique development project GUID for !Scale; not an NVIDIA-issued app ID.
export SCALE_DLSS_PROJECT="${SCALE_DLSS_PROJECT:-a7fa6dd1-53b4-44f0-99ce-1da3e1a91bea}"
export SCALE_DLSS_DATA="${SCALE_DLSS_DATA:-${XDG_STATE_HOME:-$HOME/.local/state}/scale-ngx}"
mkdir -p -- "$SCALE_DLSS_DATA"
export SCALE_RT_SHADER="$PWD/experiments/rtx/game-shadow.spv"
if [ "${1:-}" = --verify-hardware ]; then
    shift
    exec ./scale-frontier-dlss-experimental --no-save --preview-dlss "$SCALE_DLSS_DATA/combined-preview.ppm" "$@"
fi
exec ./scale-frontier-dlss-experimental --no-save --windowed "$@"
