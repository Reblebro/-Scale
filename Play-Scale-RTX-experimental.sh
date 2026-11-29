#!/bin/sh
# Isolated experimental executable. Never delegates to the stable updater.
set -eu
cd -- "$(dirname -- "$0")"
if [ ! -f ./scale-frontier-rt-experimental ] || [ ! -f ./experiments/rtx/game-shadow.spv ]; then
    printf '%s\n' 'Experimental RTX executable or shader is missing.' >&2
    exit 1
fi
if [ ! -f ./assets/font.gray ] || [ ! -d ./world ]; then
    printf '%s\n' 'Place this experimental bundle in an existing !Scale installation.' >&2
    exit 1
fi
export SCALE_RT_SHADER="$PWD/experiments/rtx/game-shadow.spv"
# Require an actual NVIDIA device for player launches; CPU ICD is CI-only.
export SCALE_RT_REQUIRE_NVIDIA=1
export SCALE_DISABLE_UPDATE_CHECKS=1
if [ "${1:-}" = --verify-hardware ]; then
    shift
    export SCALE_RT_REQUIRE_NVIDIA=1
    state="${XDG_STATE_HOME:-$HOME/.local/state}/scale-rtx"
    mkdir -p -- "$state"
    exec ./scale-frontier-rt-experimental --no-save --preview-rt "$state/rtx" "$@"
fi
exec ./scale-frontier-rt-experimental --no-save --windowed "$@"
