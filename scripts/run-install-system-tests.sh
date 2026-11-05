#!/usr/bin/env bash
set -euo pipefail

script_dir="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
repo_root="$(CDPATH= cd -- "${script_dir}/.." && pwd)"
scenario_filter=""
bundle_archive=""
fixture_tag="v0.0.0-minimal-test"
skip_image_build="false"
results_dir=""
work_dir=""

usage() {
    cat >&2 <<'EOF'
usage: run-install-system-tests.sh --bundle <rqp-*.tar.gz> [--repo-root <path>] [--scenario <name>] [--tag <tag>]

Runs install_host scenarios under tests/system/scenarios/install/*/scenario.sh
EOF
    exit 1
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --bundle)
            bundle_archive="$2"
            shift 2
            ;;
        --repo-root)
            repo_root="$2"
            shift 2
            ;;
        --scenario)
            scenario_filter="$2"
            shift 2
            ;;
        --tag)
            fixture_tag="$2"
            shift 2
            ;;
        --skip-image-build)
            skip_image_build="true"
            shift
            ;;
        -h | --help)
            usage
            ;;
        *)
            printf 'unknown argument: %s\n' "$1" >&2
            usage
            ;;
    esac
done

[ -n "$bundle_archive" ] || usage

install_sh="${repo_root}/install.sh"
[ -f "$install_sh" ] || {
    printf 'install.sh missing: %s\n' "$install_sh" >&2
    exit 1
}
[ -f "$bundle_archive" ] || {
    printf 'bundle missing: %s\n' "$bundle_archive" >&2
    exit 1
}

# shellcheck source=../tests/system/lib/container_runtime.sh
source "${repo_root}/tests/system/lib/container_runtime.sh"
container_require_engine

bundle_archive="$(CDPATH= cd -- "$(dirname "$bundle_archive")" && pwd)/$(basename "$bundle_archive")"
install_sh="$(CDPATH= cd -- "$(dirname "$install_sh")" && pwd)/$(basename "$install_sh")"

work_dir="$(mktemp -d)"
trap 'rm -rf "$work_dir"' EXIT INT TERM HUP

fixture_root="${work_dir}/fixture"
# shellcheck source=../tests/system/install/lib/fixture.sh
source "${repo_root}/tests/system/install/lib/fixture.sh"
prepare_install_release_fixture "$bundle_archive" "$fixture_root" "$fixture_tag"
rewrite_install_fixture_for_container_mount "$fixture_root" "$fixture_tag"

tools_image="reqpack-minimal-install:debian-bookworm-tools"
tools_context="${repo_root}/tests/system/install/images/debian-bookworm-tools"
if [ "$skip_image_build" != "true" ]; then
    container_build -t "$tools_image" -f "${tools_context}/Containerfile" "${tools_context}" >/dev/null
fi

results_dir="${work_dir}/results"
mkdir -p "${results_dir}"

mapfile -t scenarios < <(printf '%s\n' "${repo_root}"/tests/system/scenarios/install/*/scenario.sh)

if [ -n "${scenario_filter}" ]; then
    filtered=()
    for scenario in "${scenarios[@]}"; do
        name="$(basename "$(dirname "${scenario}")")"
        if [ "${name}" = "${scenario_filter}" ]; then
            filtered+=("${scenario}")
        fi
    done
    scenarios=("${filtered[@]}")
fi

if [ "${#scenarios[@]}" -eq 0 ]; then
    printf 'no install scenarios found\n' >&2
    exit 1
fi

failed=0
for scenario in "${scenarios[@]}"; do
    name="$(basename "$(dirname "${scenario}")")"
    output_dir="${results_dir}/${name}"
    rm -rf "${output_dir}"
    mkdir -p "${output_dir}"
    printf '[install-system-tests] %s\n' "${name}"
    set +e
    bash "${repo_root}/tests/system/install/run-install-scenario.sh" \
        "${repo_root}" \
        "${scenario}" \
        "${output_dir}" \
        "${fixture_root}" \
        "${install_sh}" \
        "${tools_image}"
    status=$?
    set -e
    if [ "${status}" -eq 0 ]; then
        printf '[pass] %s\n' "${name}"
    else
        printf '[fail] %s (artifacts: %s)\n' "${name}" "${output_dir}" >&2
        failed=$((failed + 1))
    fi
done

if [ "${failed}" -ne 0 ]; then
    printf 'failed install scenarios: %s\n' "${failed}" >&2
    exit 1
fi

printf 'all install scenarios passed\n'
