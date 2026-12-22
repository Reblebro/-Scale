#!/bin/sh
# Persistent launcher. Ship beside the base game executable, assets and world.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GAME="$ROOT/scale-frontier"
CHECKER="$ROOT/updater/scale_update.py"
# One game session per installation: protects live saves during activation.
# Advisory OS lock is released even on SIGKILL/power loss. The game and
# background fetch worker must NOT inherit the lock file descriptor.
MAY_ACTIVATE=0
LOCK_FILE="$ROOT/.scale-updates/game-active.lock"
if command -v flock >/dev/null 2>&1 &&
   mkdir -p "$ROOT/.scale-updates" 2>/dev/null &&
   [ -w "$ROOT/.scale-updates" ] &&
   [ ! -L "$LOCK_FILE" ] &&
   touch "$LOCK_FILE" 2>/dev/null; then
    exec 9>"$LOCK_FILE"
    if ! flock -n 9; then
        echo '!Scale: a game session is already running from this installation.' >&2
        exit 2
    fi
    MAY_ACTIVATE=1
else
    # Read-only installation or absent flock: launching the existing game is
    # always preferable to failing. Do not activate an update without a lock.
    echo '!Scale: safe activation unavailable; pending updates remain staged.' >&2
fi
PLAYED_TAG=""
CHECK=1
FORCE=0
case "${1:-}" in
    --skip-update) CHECK=0; export SCALE_DISABLE_UPDATE_CHECKS=1; shift ;;
    --force-update) FORCE=1; shift ;;
esac
if [ "$CHECK" -eq 1 ] && command -v python3 >/dev/null 2>&1; then
    # The updater runs in a separate OS process. It cannot delay launch or
    # replace the running executable; a verified version is used next launch.
    if [ -f "$ROOT/.scale-updates/current.txt" ]; then
        VERSION=$(cat "$ROOT/.scale-updates/current.txt")
        case "$VERSION" in
            v[0-9]*.[0-9]*.[0-9]*)
                case "$VERSION" in
                    *[!v0-9.]*|*.*.*.*) : ;;
                    *) NEXT="$ROOT/.scale-updates/versions/$VERSION/updater/scale_update.py"
                       if [ -f "$NEXT" ]; then CHECKER="$NEXT"; fi ;;
                esac ;;
        esac
    fi
    if [ -f "$CHECKER" ]; then
        # Fast local-only activation of a previously staged version.
        if [ "$MAY_ACTIVATE" -eq 1 ]; then
            SCALE_UPDATER_LAUNCH_GUARD=1 python3 "$CHECKER" --root "$ROOT" --activate-pending >/dev/null 2>&1 || true
        fi
        # A freshly activated version must be able to roll back after an
        # immediate startup failure. Don't compete for its update lock with
        # our own background fetch until that first launch has been resolved.
        if ! cmp -s "$ROOT/.scale-updates/current.txt" "$ROOT/.scale-updates/startup-check.txt"; then
            if [ "$FORCE" -eq 1 ]; then
                nohup python3 "$CHECKER" --root "$ROOT" --force 9>&- </dev/null >/dev/null 2>&1 &
            else
                nohup python3 "$CHECKER" --root "$ROOT" 9>&- </dev/null >/dev/null 2>&1 &
            fi
        fi
    fi
fi
if [ -f "$ROOT/.scale-updates/current.txt" ]; then
    VERSION=$(cat "$ROOT/.scale-updates/current.txt")
    case "$VERSION" in
        v[0-9]*.[0-9]*.[0-9]*)
            case "$VERSION" in
                *[!v0-9.]*|*.*.*.*) : ;;
                *) CANDIDATE="$ROOT/.scale-updates/versions/$VERSION/scale-frontier"
                   if [ -f "$CANDIDATE" ] && [ -x "$CANDIDATE" ]; then
                       GAME="$CANDIDATE"
                       PLAYED_TAG="$VERSION"
                       NEXT="$ROOT/.scale-updates/versions/$VERSION/updater/scale_update.py"
                       if [ -f "$NEXT" ]; then CHECKER="$NEXT"; fi
                   fi ;;
            esac ;;
    esac
fi
cd -- "$ROOT"
RESTARTED=0
# Keep the launch lock owned across one controlled update/relaunch.
while :; do
    START_TIME=$(date +%s)
    if SCALE_UPDATER_LAUNCHER=1 SCALE_UPDATE_RESTARTED="$RESTARTED" "$GAME" "$@" 9>&-; then
        RESULT=0
    else
        RESULT=$?
    fi
    if [ -n "$PLAYED_TAG" ] && command -v python3 >/dev/null 2>&1 && [ -f "$CHECKER" ]; then
        END_TIME=$(date +%s)
        if [ "$RESULT" -ne 0 ] && [ "$RESULT" -ne 42 ] && [ $((END_TIME - START_TIME)) -lt 30 ]; then
            python3 "$CHECKER" --root "$ROOT" --rollback-on-failure "$PLAYED_TAG" >/dev/null 2>&1 || true
        else
            python3 "$CHECKER" --root "$ROOT" --confirm-startup "$PLAYED_TAG" >/dev/null 2>&1 || true
        fi
    fi
    if [ "$RESULT" -eq 42 ] && [ "$RESTARTED" -eq 0 ] &&
       [ "$CHECK" -eq 1 ] && [ "$MAY_ACTIVATE" -eq 1 ] &&
       [ -f "$ROOT/.scale-updates/pending.txt" ] && [ -f "$CHECKER" ]; then
        RESTARTED=1
        SCALE_UPDATER_LAUNCH_GUARD=1 python3 "$CHECKER" --root "$ROOT" --activate-pending >/dev/null 2>&1 || true
        if [ -f "$ROOT/.scale-updates/current.txt" ]; then
            VERSION=$(cat "$ROOT/.scale-updates/current.txt")
            case "$VERSION" in
                v[0-9]*.[0-9]*.[0-9]*)
                    case "$VERSION" in
                        *[!v0-9.]*|*.*.*.*) : ;;
                        *)
                            CANDIDATE="$ROOT/.scale-updates/versions/$VERSION/scale-frontier"
                            if [ -f "$CANDIDATE" ] && [ -x "$CANDIDATE" ]; then
                                GAME="$CANDIDATE"
                                PLAYED_TAG="$VERSION"
                                NEXT="$ROOT/.scale-updates/versions/$VERSION/updater/scale_update.py"
                                if [ -f "$NEXT" ]; then CHECKER="$NEXT"; fi
                            fi ;;
                    esac ;;
            esac
        fi
        continue
    fi
    if [ "$RESULT" -eq 42 ]; then RESULT=0; fi
    break
done
exit "$RESULT"
