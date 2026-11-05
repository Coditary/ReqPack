#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -ne 2 ]; then
    printf 'usage: %s <bundle-archive> <repo-root>\n' "$0" >&2
    exit 1
fi

exec bash "$2/scripts/run-install-system-tests.sh" --bundle "$1" --repo-root "$2"
