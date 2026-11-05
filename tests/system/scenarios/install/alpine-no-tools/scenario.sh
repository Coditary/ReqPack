#!/usr/bin/env bash

scenario_mode="install_host"
scenario_container_image="alpine:3.20"
scenario_install_expect="fail"
scenario_install_expect_message="Missing curl/tar/python3/git"
scenario_install_setup=':'

scenario_assert() {
    printf 'scenario_assert skipped: expectations checked by install runner for expect=fail\n' >&2
}
