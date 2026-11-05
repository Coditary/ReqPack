#!/usr/bin/env bash
# Back-compat wrapper — prefer scripts/run-install-system-tests.sh or make system-tests-install.
set -euo pipefail

script_dir="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
repo_root="$(CDPATH= cd -- "${script_dir}/../../.." && pwd)"

if [ "$#" -eq 0 ]; then
    printf 'usage: %s --bundle <path> [--repo-root <path>]\n' "$0" >&2
    exit 1
fi

exec bash "${repo_root}/scripts/run-install-system-tests.sh" "$@"
