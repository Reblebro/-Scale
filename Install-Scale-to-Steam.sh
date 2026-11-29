#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
if ! command -v python3 >/dev/null 2>&1; then
    echo '!Scale requires Python 3 for verified Steam installation.' >&2
    exit 2
fi
if [ "$#" -eq 0 ]; then set -- --latest; fi
exec python3 "$HERE/steam_installer.py" "$@"
