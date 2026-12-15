#!/bin/sh
set -eu
cd -- "$(dirname -- "$0")"
exec ./scale-frontier --leviathan-lab
