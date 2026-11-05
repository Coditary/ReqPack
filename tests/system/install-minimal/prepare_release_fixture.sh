#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -lt 2 ]; then
    install_fixture_usage
    exit 1
fi

script_dir="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
# shellcheck source=../install/lib/fixture.sh
source "${script_dir}/../install/lib/fixture.sh"
prepare_install_release_fixture "$@"
