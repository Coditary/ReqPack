#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -ne 6 ]; then
    printf 'usage: %s <repo-root> <scenario-path> <output-dir> <fixture-root> <install-sh> <tools-image>\n' "$0" >&2
    exit 1
fi

repo_root="$1"
scenario_path="$2"
output_dir="$3"
fixture_root="$4"
install_sh="$5"
tools_image="$6"

export SYSTEM_TEST_SCENARIO="${scenario_path}"
export SYSTEM_TEST_NAME="$(basename "$(dirname "${scenario_path}")")"
export SYSTEM_TEST_OUTPUT_DIR="${output_dir}"

mkdir -p "${SYSTEM_TEST_OUTPUT_DIR}"

# shellcheck source=lib/install_test_lib.sh
source "${repo_root}/tests/system/install/lib/install_test_lib.sh"
# shellcheck source=/dev/null
source "${scenario_path}"

if [ "${scenario_mode:-}" != "install_host" ]; then
    printf 'scenario is not install_host: %s\n' "${scenario_path}" >&2
    exit 1
fi

: "${scenario_container_image:?missing scenario_container_image}"
scenario_install_expect="${scenario_install_expect:-pass}"
scenario_install_setup="${scenario_install_setup:-}"

image="${scenario_container_image}"
if [ "${image}" = "debian-bookworm-tools" ]; then
    image="${tools_image}"
fi

# shellcheck source=../lib/container_runtime.sh
source "${repo_root}/tests/system/lib/container_runtime.sh"

out_mount="$(container_volume_rw "${SYSTEM_TEST_OUTPUT_DIR}" /test-output)"

install_env=(
    -e "REQPACK_RELEASE_API_BASE_URL=file:///fixture/release-api"
    -e "REQPACK_RELEASE_REPO_URL=https://github.com/Coditary/ReqPack.git"
    -e "REQPACK_RELEASE_TAG=latest"
    -e "HOME=/root"
    -e "DEBIAN_FRONTEND=noninteractive"
)

common_mounts=(
    -v "$(container_volume_ro "${fixture_root}" /fixture)"
    -v "$(container_volume_ro "${install_sh}" /install.sh)"
    -v "${out_mount}"
)

printf 'sh /install.sh\n' >"${COMMAND_PATH}"

post_install_checks=""
if [ "${scenario_install_expect}" = "pass" ]; then
    post_install_checks='
/root/.local/bin/rqp --help >/dev/null
/root/.local/bin/rqp version >/dev/null
test -f /root/.config/reqpack/config.lua
test -L /root/.local/bin/rqp || test -f /root/.local/bin/rqp
'
fi

inner_script="
set -euo pipefail
${scenario_install_setup}
set +e
sh /install.sh > /test-output/stdout.txt 2> /test-output/stderr.txt
install_status=\$?
printf '%s' \"\${install_status}\" > /test-output/status.txt
set -e
if [ \"\${install_status}\" -eq 0 ] && [ \"${scenario_install_expect}\" = pass ]; then
  ${post_install_checks}
fi
"

set +e
container_run \
    "${common_mounts[@]}" \
    "${install_env[@]}" \
    "${image}" \
    bash -lc "${inner_script}" >"${CONTAINER_LOG_PATH}" 2>&1
container_status=$?
set -e

if [ "${container_status}" -ne 0 ] && [ "${scenario_install_expect}" = "pass" ]; then
    printf 'container run failed for %s (see %s)\n' "${SYSTEM_TEST_NAME}" "${CONTAINER_LOG_PATH}" >&2
    tail -n 40 "${CONTAINER_LOG_PATH}" >&2 || true
    exit 1
fi

if [ "${scenario_install_expect}" = "fail" ]; then
    if [ ! -f "${STATUS_PATH}" ]; then
        printf 'missing status file for expected-fail scenario %s\n' "${SYSTEM_TEST_NAME}" >&2
        exit 1
    fi
    actual_status="$(read_status)"
    if [ "${actual_status}" = "0" ]; then
        printf 'expected install failure but status=0 for %s\n' "${SYSTEM_TEST_NAME}" >&2
        exit 1
    fi
    if [ -n "${scenario_install_expect_message:-}" ]; then
        assert_output_contains "${scenario_install_expect_message}" "${STDERR_PATH}"
    fi
    exit 0
fi

scenario_assert
