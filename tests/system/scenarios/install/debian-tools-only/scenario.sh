#!/usr/bin/env bash

scenario_mode="install_host"
scenario_container_image="debian-bookworm-tools"
scenario_install_expect="pass"
scenario_install_setup='
command -v curl >/dev/null 2>&1
command -v tar >/dev/null 2>&1
command -v python3 >/dev/null 2>&1
command -v git >/dev/null 2>&1
'

scenario_assert() {
    assert_equals "0" "$(read_status)" "install.sh should exit zero"
    assert_output_contains "Installed ReqPack" "${STDOUT_PATH}"
}
