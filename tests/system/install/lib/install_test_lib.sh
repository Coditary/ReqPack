#!/usr/bin/env bash
set -euo pipefail

: "${SYSTEM_TEST_OUTPUT_DIR:?missing SYSTEM_TEST_OUTPUT_DIR}"
: "${SYSTEM_TEST_NAME:?missing SYSTEM_TEST_NAME}"

STDOUT_PATH="${SYSTEM_TEST_OUTPUT_DIR}/stdout.txt"
STDERR_PATH="${SYSTEM_TEST_OUTPUT_DIR}/stderr.txt"
STATUS_PATH="${SYSTEM_TEST_OUTPUT_DIR}/status.txt"
COMMAND_PATH="${SYSTEM_TEST_OUTPUT_DIR}/command.txt"
CONTAINER_LOG_PATH="${SYSTEM_TEST_OUTPUT_DIR}/container.log"

mkdir -p "${SYSTEM_TEST_OUTPUT_DIR}"

assert_equals() {
    local expected="$1"
    local actual="$2"
    local message="$3"
    if [ "${expected}" != "${actual}" ]; then
        printf 'assert_equals failed (%s): expected=%s actual=%s\n' "${message}" "${expected}" "${actual}" >&2
        exit 1
    fi
}

assert_output_contains() {
    local needle="$1"
    local path="$2"
    if ! grep -F -- "${needle}" "${path}" >/dev/null 2>&1; then
        printf 'output missing token: %s\nfile: %s\n' "${needle}" "${path}" >&2
        exit 1
    fi
}

read_status() {
    tr -d '[:space:]' <"${STATUS_PATH}"
}
