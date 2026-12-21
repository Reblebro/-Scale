#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
if ! command -v python3 >/dev/null 2>&1; then
    echo 'Install Python 3 to run the free !Scale installer.' >&2
    exit 2
fi
exec python3 "$HERE/tools/install_to_steam.py" "$@"
