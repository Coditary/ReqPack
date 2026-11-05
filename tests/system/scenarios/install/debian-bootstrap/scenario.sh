#!/usr/bin/env bash

scenario_mode="install_host"
scenario_container_image="debian:bookworm-slim"
scenario_install_expect="pass"
scenario_install_setup='export DEBIAN_FRONTEND=noninteractive'

scenario_assert() {
    assert_equals "0" "$(read_status)" "install.sh should exit zero"
    assert_output_contains "Installed ReqPack" "${STDOUT_PATH}"
}
