#!/bin/sh
set -eu
cd -- "$(dirname -- "$0")/../.."
glslangValidator --target-env vulkan1.2 -V experiments/rtx/game-shadow.comp -o experiments/rtx/game-shadow.spv
spirv-val --target-env vulkan1.2 experiments/rtx/game-shadow.spv
set --
output=scale-frontier-rt-experimental
if [ -n "${SCALE_NGX_SDK:-}" ]; then
    set -- -DSCALE_EXPERIMENTAL_DLSS -DSCALE_NGX_GAME_LIBRARY "-I$SCALE_NGX_SDK/include" experiments/dlss/ngx-proof.cpp "$SCALE_NGX_SDK/lib/Linux_x86_64/libnvsdk_ngx.a" -ldl
    output=scale-frontier-dlss-experimental
fi
c++ -std=c++20 -pthread -O2 -DSCALE_EXPERIMENTAL_RT -DSCALE_RT_LIBRARY \
    src/main.cpp src/dx-native.cpp src/contact-rig.cpp src/world-picker.cpp src/world.cpp src/shovel.cpp src/render.cpp src/game.cpp \
    src/micro.cpp src/expedition.cpp src/game-expedition.cpp src/terrain-tests.cpp src/atmosphere.cpp src/settlement.cpp src/game-settlement.cpp \
    experiments/rtx/ray-query.cpp "$@" -Wl,-l:libSDL2-2.0.so.0 -lvulkan -o "$output"
