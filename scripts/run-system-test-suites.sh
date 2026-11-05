#!/usr/bin/env bash
set -euo pipefail

script_dir="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
repo_root="$(CDPATH= cd -- "${script_dir}/.." && pwd)"

suite="hermetic"
bundle=""
forward_args=()

usage() {
    cat >&2 <<'EOF'
usage: run-system-test-suites.sh [--suite hermetic|install|all] [--bundle <path>] [-- ...]

  hermetic  Mock-plugin scenarios (tests/system/scenarios except install/)
  install   install.sh on clean containers (requires --bundle or RELEASE_BUNDLE)
  all       hermetic then install
EOF
    exit 1
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --suite)
            suite="$2"
            shift 2
            ;;
        --bundle)
            bundle="$2"
            shift 2
            ;;
        -h | --help)
            usage
            ;;
        --)
            shift
            forward_args+=("$@")
            break
            ;;
        *)
            forward_args+=("$1")
            shift
            ;;
    esac
done

bundle="${bundle:-${RELEASE_BUNDLE:-}}"

run_hermetic() {
    bash "${script_dir}/run-local-system-tests.sh" "${forward_args[@]}"
}

run_install() {
    if [ -z "${bundle}" ]; then
        printf 'install suite requires --bundle or RELEASE_BUNDLE\n' >&2
        exit 1
    fi
    bash "${script_dir}/run-install-system-tests.sh" --bundle "${bundle}" --repo-root "${repo_root}" "${forward_args[@]}"
}

case "${suite}" in
    hermetic)
        run_hermetic
        ;;
    install)
        run_install
        ;;
    all)
        run_hermetic
        run_install
        ;;
    *)
        printf 'unknown suite: %s\n' "${suite}" >&2
        usage
        ;;
esac
