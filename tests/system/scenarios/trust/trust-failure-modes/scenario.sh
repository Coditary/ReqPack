#!/usr/bin/env bash

minimal_plugin() {
    local privilege="$1"
    local install_body="$2"
    cat <<EOF
plugin = {}
function plugin.getName() return REQPACK_PLUGIN_ID end
function plugin.getVersion() return "1.0.0" end
function plugin.getSecurityMetadata()
  return { privilegeLevel = "${privilege}", capabilities = { "exec" } }
end
function plugin.getRequirements() return {} end
function plugin.getCategories() return { "pkg", "system-test" } end
function plugin.getMissingPackages(packages) return packages or {} end
function plugin.install(context, packages)
${install_body}
end
function plugin.installLocal(context, path) return false end
function plugin.remove(context, packages) return true end
function plugin.update(context, packages) return true end
function plugin.list(context) return {} end
function plugin.outdated(context) return {} end
function plugin.search(context, prompt) return {} end
function plugin.info(context, package)
  return { name = package or REQPACK_PLUGIN_ID, version = "1.0.0", system = REQPACK_PLUGIN_ID }
end
function plugin.shutdown() return true end
return plugin
EOF
}

scenario_prepare() {
    base_prepare
    if command -v rqp >/dev/null 2>&1; then
        ln -sfn "$(command -v rqp)" "${FAKE_BIN_DIR}/rqp"
    fi

    write_fake_pm "quillctl" '
cmd="$1"
shift || true
mkdir -p "${CALLS_DIR}"
joined="$*"
printf "quill %s %s\n" "${cmd}" "${joined}" >> "${CALLS_DIR}/quill.log"
case "${joined}" in
  *boom*)
    printf "quill repository returned HTTP 404 for %s\n" "${joined}" >&2
    exit 1
    ;;
  *slowpkg*)
    sleep 20
    ;;
esac
'
    write_fake_pm "amberctl" '
mkdir -p "${CALLS_DIR}"
printf "amber %s\n" "$*" >> "${CALLS_DIR}/amber.log"
printf "amber repository returned HTTP 404 for %s\n" "$*" >&2
exit 1
'
    write_fake_pm "sudo" '
mkdir -p "${CALLS_DIR}"
printf "sudo %s\n" "$*" >> "${CALLS_DIR}/sudo.log"
exit 0
'
    write_fake_pm "doas" '
mkdir -p "${CALLS_DIR}"
printf "doas %s\n" "$*" >> "${CALLS_DIR}/doas.log"
exit 0
'

    write_plugin_bundle "${PLUGIN_DIR}" "broken" 'plugin = {
  this is not lua
'
    write_plugin_bundle "${PLUGIN_DIR}" "pipish" "$(minimal_plugin none '  local result = context.exec.run("sudo -n true")
  if not result.success then
    return false
  end
  return true')"
    write_plugin_bundle "${PLUGIN_DIR}" "ghost" "$(minimal_plugin none '  local result = context.exec.run("missing-host-pm install ghost")
  if not result.success then
    return false
  end
  return true')"
    write_plugin_bundle "${PLUGIN_DIR}" "amber" "$(minimal_plugin sudo '  local result = context.exec.run("amberctl install zeno")
  if not result.success then
    return false
  end
  return true')"

    mkdir -p "${XDG_CONFIG_HOME}/reqpack" "${WORKSPACE_DIR}/bad-manifest"
    write_text "${XDG_CONFIG_HOME}/reqpack/config.lua" 'return {
  applicationName = "HOMELEAK",
}
'
    write_text "${WORKSPACE_DIR}/bad-config.lua" 'return {
  applicationName = "BROKEN",
  logging = {
    level =
  },
}
'
    write_text "${WORKSPACE_DIR}/bad-manifest/reqpack.lua" 'return {
  packages = {
    { system = "quill", name =
    },
  },
}
'

    cat > "${WORKSPACE_DIR}/trust-checks.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
if [ -n "${RQP_BIN:-}" ] && [ -x "${RQP_BIN}" ]; then
    ln -sfn "${RQP_BIN}" "${FAKE_BIN_DIR}/rqp"
fi
export PATH="${FAKE_BIN_DIR}:/usr/local/bin:/usr/bin:/bin"

fail() {
    printf 'FAIL: %s\n' "$*" >&2
    exit 1
}

run() {
    local name="$1"
    shift
    set +e
    "$@" >"${REPORT_DIR}/${name}.out" 2>"${REPORT_DIR}/${name}.err"
    local status=$?
    set -e
    printf '%s' "${status}" > "${REPORT_DIR}/${name}.status"
    printf '%s' "${status}"
}

dump_case() {
    local name="$1"
    printf 'stdout: %s\nstderr: %s\n' \
        "$(cat "${REPORT_DIR}/${name}.out")" \
        "$(cat "${REPORT_DIR}/${name}.err")"
}

expect_status() {
    local expected="$1"
    local name="$2"
    shift 2
    local actual
    actual="$(run "${name}" "$@")"
    if [ "${actual}" != "${expected}" ]; then
        fail "${name}: exit ${actual}, expected ${expected}
$(dump_case "${name}")"
    fi
}

expect_fail() {
    local name="$1"
    shift
    local actual
    actual="$(run "${name}" "$@")"
    if [ "${actual}" = "0" ]; then
        fail "${name}: expected non-zero exit
$(dump_case "${name}")"
    fi
    printf '%s' "${actual}"
}

file_has() {
    local needle="$1"
    local path="$2"
    grep -F -- "${needle}" "${path}" >/dev/null 2>&1
}

file_has_ere() {
    local pattern="$1"
    local path="$2"
    grep -E -- "${pattern}" "${path}" >/dev/null 2>&1
}

assert_has() {
    local name="$1"
    local needle="$2"
    local stream="$3"
    if ! file_has "${needle}" "${REPORT_DIR}/${name}.${stream}"; then
        fail "${name}: ${stream} missing '${needle}'
$(dump_case "${name}")"
    fi
}

assert_has_either() {
    local name="$1"
    local needle="$2"
    if ! file_has "${needle}" "${REPORT_DIR}/${name}.out" && ! file_has "${needle}" "${REPORT_DIR}/${name}.err"; then
        fail "${name}: output missing '${needle}'
$(dump_case "${name}")"
    fi
}

assert_lacks() {
    local name="$1"
    local needle="$2"
    local stream="$3"
    if file_has "${needle}" "${REPORT_DIR}/${name}.${stream}"; then
        fail "${name}: ${stream} unexpectedly contains '${needle}'
$(dump_case "${name}")"
    fi
}

assert_no_help_dump() {
    local name="$1"
    assert_lacks "${name}" "Usage: rqp <command>" "out"
}

assert_pure_json() {
    local name="$1"
    local file="${REPORT_DIR}/${name}.out"
    if [ ! -s "${file}" ]; then
        fail "${name}: json stdout is empty
$(dump_case "${name}")"
    fi
    if grep -q $'\033' "${file}"; then
        fail "${name}: ANSI leaked into json stdout"
    fi
    assert_no_help_dump "${name}"
    assert_lacks "${name}" "config:" "out"
    local flat
    flat="$(tr -d '[:space:]' < "${file}")"
    case "${flat}" in
        \{*\"ok\":true*\}|\{*\"ok\":false*\}) ;;
        *) fail "${name}: stdout is not a single JSON result
$(dump_case "${name}")" ;;
    esac
    local ending
    ending="$(tail -c 2 "${file}" | od -An -tx1 | tr -d ' \n')"
    case "${ending}" in
        *0a) ;;
        *) fail "${name}: json stdout is missing its trailing newline" ;;
    esac
    if [ "${ending}" = "0a0a" ]; then
        fail "${name}: json stdout has an extra trailing newline"
    fi
}

rqp_cfg() {
    rqp --config "${CONFIG_PATH}" -y "$@"
}

# --- CLI parsing: failures must explain themselves and must not dump root help ---
expect_status 1 unknown-command rqp_cfg frobnicate
assert_has unknown-command "error: unknown command 'frobnicate'" "err"
assert_has unknown-command "hint:" "err"
assert_no_help_dump unknown-command

expect_status 2 unknown-flag rqp_cfg install --not-a-real-flag
assert_has unknown-flag "error: unknown flag '--not-a-real-flag'" "err"
assert_has unknown-flag "hint:" "err"
assert_no_help_dump unknown-flag

expect_status 2 missing-config rqp_cfg -c
assert_has missing-config "error: missing value for flag '-c'" "err"
assert_no_help_dump missing-config

expect_status 2 missing-backend rqp_cfg install -b
assert_has missing-backend "error: missing value for flag '-b'" "err"
assert_no_help_dump missing-backend

expect_fail bad-format rqp_cfg sbom quill --format nope >/dev/null
assert_has bad-format "error:" "err"
assert_has bad-format "format" "err"
assert_no_help_dump bad-format

expect_status 1 json-unknown rqp_cfg --json frobnicate
assert_pure_json json-unknown
assert_has json-unknown "unknown command 'frobnicate'" "out"
assert_has json-unknown "error: unknown command 'frobnicate'" "err"

# --- name collision: backend flag and scoped name must not swap roles ---
expect_status 0 collision-backend rqp_cfg install -b quill pip
if file_has "error:" "${REPORT_DIR}/collision-backend.err"; then
    fail "install -b quill pip failed
$(dump_case collision-backend)"
fi
if ! file_has "pip" "${CALLS_DIR}/quill.log"; then
    fail "install -b quill pip did not install package pip via quill
$(cat "${CALLS_DIR}/quill.log" 2>/dev/null || true)"
fi
if file_has $'pip install' "${CALLS_DIR}/quill.log"; then
    fail "package name pip was executed as a backend"
fi

expect_status 0 collision-scoped rqp_cfg install quill:rqp
if ! file_has "rqp" "${CALLS_DIR}/quill.log"; then
    fail "install quill:rqp did not target package rqp
$(cat "${CALLS_DIR}/quill.log")"
fi

# --- aliases and mixed backends ---
expect_status 0 alias-install rqp_cfg i moss:luma quill:orbit
if ! file_has "luma" "${CALLS_DIR}/moss.log"; then
    fail "alias i did not install moss:luma"
fi
if ! file_has "orbit" "${CALLS_DIR}/quill.log"; then
    fail "mixed backend install missed quill:orbit"
fi
expect_status 0 alias-remove rqp_cfg rm quill:orbit
expect_status 0 alias-search rqp_cfg s quill zeno
expect_status 0 alias-list rqp_cfg ls quill
expect_status 0 alias-outdated rqp_cfg out quill
expect_status 0 alias-update rqp_cfg up quill:orbit

# --- dry-run touches neither the backend nor a second copy of state ---
: > "${CALLS_DIR}/quill.log"
expect_status 0 dry-run rqp_cfg install quill:untouched --dry-run
if [ -s "${CALLS_DIR}/quill.log" ]; then
    fail "dry-run invoked quillctl
$(cat "${CALLS_DIR}/quill.log")"
fi
if [ -f "${PLUGIN_DIR}/quill/state/installed.txt" ] && file_has "untouched" "${PLUGIN_DIR}/quill/state/installed.txt"; then
    fail "dry-run recorded quill:untouched as installed"
fi

# --- idempotent install and remove ---
expect_status 0 idempotent-first rqp_cfg install quill:zeno
lines_after_first="$(wc -l < "${CALLS_DIR}/quill.log" | tr -d ' ')"
expect_status 0 idempotent-second rqp_cfg install quill:zeno
lines_after_second="$(wc -l < "${CALLS_DIR}/quill.log" | tr -d ' ')"
if [ "${lines_after_first}" != "${lines_after_second}" ]; then
    fail "reinstall invoked the backend again (${lines_after_first} -> ${lines_after_second})"
fi
expect_status 0 remove-missing rqp_cfg rm quill:never-installed-pkg

# --- stdin edges ---
expect_fail stdin-empty rqp_cfg install --stdin </dev/null >/dev/null
assert_has_either stdin-empty "stdin contained no install commands"

expect_fail stdin-blank bash -lc "printf '\n\n# comment\n  \n' | rqp --config '${CONFIG_PATH}' -y install --stdin" >/dev/null
assert_has_either stdin-blank "stdin contained no install commands"

expect_fail stdin-malformed bash -lc "printf 'quill:zeno \"unterminated\n' | rqp --config '${CONFIG_PATH}' -y install --stdin" >/dev/null
assert_has_either stdin-malformed "stdin line"
assert_has_either stdin-malformed "syntax"

expect_fail stdin-partial bash -lc "printf 'moss:partialok\nquill:boom\n' | rqp --config '${CONFIG_PATH}' -y install --stdin" >/dev/null
if ! file_has "404" "${REPORT_DIR}/stdin-partial.out" && ! file_has "404" "${REPORT_DIR}/stdin-partial.err"; then
    fail "partial stdin failure hid the 404
$(dump_case stdin-partial)"
fi
if ! file_has "partialok" "${CALLS_DIR}/moss.log"; then
    fail "partial stdin batch dropped the valid moss package
$(dump_case stdin-partial)"
fi
if ! file_has "failed" "${REPORT_DIR}/stdin-partial.out" && ! file_has "failed" "${REPORT_DIR}/stdin-partial.err"; then
    fail "partial stdin batch did not report a failure
$(dump_case stdin-partial)"
fi

# --- partial multi-backend failure keeps the summary honest ---
expect_fail batch-partial rqp_cfg install moss:batchok amber:zeno >/dev/null
batch_status="$(cat "${REPORT_DIR}/batch-partial.status")"
combined="$(cat "${REPORT_DIR}/batch-partial.out" "${REPORT_DIR}/batch-partial.err")"
if ! printf '%s' "${combined}" | grep -F "404" >/dev/null; then
    fail "batch failure hid the 404
${combined}"
fi
if ! printf '%s' "${combined}" | grep -E 'failed' >/dev/null; then
    fail "batch failure summary did not mention failed
${combined}"
fi
if ! file_has "batchok" "${CALLS_DIR}/moss.log"; then
    fail "valid backend was skipped even though stop-on-first-failure was not set"
fi
if [ "${batch_status}" = "0" ]; then
    fail "partial batch exited 0"
fi

# --- user-space sudo is refused before any privilege binary runs ---
if [ -e "${CALLS_DIR}/sudo.log" ]; then
    rm -f "${CALLS_DIR}/sudo.log"
fi
expect_fail user-sudo rqp_cfg install pipish:leftpad >/dev/null
if ! file_has "privilegeLevel" "${REPORT_DIR}/user-sudo.out" && ! file_has "privilegeLevel" "${REPORT_DIR}/user-sudo.err"; then
    fail "sudo refusal did not name privilegeLevel
$(dump_case user-sudo)"
fi
if ! file_has "never escalated" "${REPORT_DIR}/user-sudo.out" && ! file_has "never escalated" "${REPORT_DIR}/user-sudo.err"; then
    fail "sudo refusal did not say that user-space backends are never escalated
$(dump_case user-sudo)"
fi
if [ -e "${CALLS_DIR}/sudo.log" ] || [ -e "${CALLS_DIR}/doas.log" ]; then
    fail "user-space backend invoked sudo or doas
$(cat "${CALLS_DIR}/sudo.log" "${CALLS_DIR}/doas.log" 2>/dev/null || true)"
fi

# --- missing host binary explains which program is absent ---
expect_fail missing-binary rqp_cfg install ghost:ghost >/dev/null
combined="$(cat "${REPORT_DIR}/missing-binary.out" "${REPORT_DIR}/missing-binary.err")"
if ! printf '%s' "${combined}" | grep -F "missing-host-pm" >/dev/null; then
    fail "missing backend binary was not named
${combined}"
fi
if ! printf '%s' "${combined}" | grep -E 'not found|exited with code' >/dev/null; then
    fail "missing backend binary had no actionable reason
${combined}"
fi

# --- one broken plugin does not take the others down ---
expect_status 0 broken-isolated rqp_cfg ls quill
expect_fail broken-self rqp_cfg ls broken >/dev/null
combined="$(cat "${REPORT_DIR}/broken-self.out" "${REPORT_DIR}/broken-self.err")"
if ! printf '%s' "${combined}" | grep -E 'failed to load|run\.lua' >/dev/null; then
    fail "broken plugin did not name the load failure
${combined}"
fi

# --- config isolation and syntax errors ---
expect_status 0 home-ignored rqp_cfg version
assert_lacks home-ignored "HOMELEAK" "out"
assert_has home-ignored "ReqPack" "out"

expect_fail config-syntax rqp --config "${WORKSPACE_DIR}/bad-config.lua" -y version >/dev/null
assert_has config-syntax "bad-config.lua" "err"
if ! file_has_ere 'bad-config\.lua:[0-9]+' "${REPORT_DIR}/config-syntax.err"; then
    fail "config syntax error did not include file and line
$(dump_case config-syntax)"
fi
assert_lacks config-syntax "ReqPack " "out"
assert_has config-syntax "refused to continue" "err"

expect_fail config-syntax-json rqp --config "${WORKSPACE_DIR}/bad-config.lua" -y --json version >/dev/null
assert_pure_json config-syntax-json
assert_has config-syntax-json "bad-config.lua" "out"

expect_fail manifest-syntax rqp_cfg install "${WORKSPACE_DIR}/bad-manifest" >/dev/null
combined="$(cat "${REPORT_DIR}/manifest-syntax.out" "${REPORT_DIR}/manifest-syntax.err")"
if ! printf '%s' "${combined}" | grep -F "bad-manifest" >/dev/null; then
    fail "malformed manifest hid its path
${combined}"
fi
if ! printf '%s' "${combined}" | grep -E 'parse|syntax|Manifest' >/dev/null; then
    fail "malformed manifest had no parse explanation
${combined}"
fi

# --- output contracts ---
expect_status 0 json-list rqp_cfg --json ls quill
assert_pure_json json-list

NO_COLOR=1 expect_status 0 nocolor rqp_cfg ls quill
if grep -q $'\033' "${REPORT_DIR}/nocolor.out"; then
    fail "NO_COLOR=1 still emitted ANSI"
fi
if [ -s "${REPORT_DIR}/nocolor.out" ]; then
    nocolor_ending="$(tail -c 2 "${REPORT_DIR}/nocolor.out" | od -An -tx1 | tr -d ' \n')"
    case "${nocolor_ending}" in
        *0a) ;;
        *) fail "piped list output is missing its trailing newline" ;;
    esac
fi

expect_status 0 verbose rqp_cfg -v ls quill
assert_has verbose "config: ${CONFIG_PATH}" "err"
assert_has verbose "plugins:" "err"
assert_lacks verbose "config:" "out"

expect_status 0 log-level rqp_cfg --log-level debug ls quill
assert_has log-level "config: ${CONFIG_PATH}" "err"
assert_has log-level "plugins:" "err"
assert_lacks log-level "config:" "out"

expect_status 2 log-level-bad rqp_cfg --log-level nope
assert_has log-level-bad "error: invalid value for flag '--log-level'" "err"
assert_has log-level-bad "hint:" "err"
assert_no_help_dump log-level-bad

# --- parallel jobs still complete both backends ---
expect_status 0 jobs-four rqp_cfg install -j 4 moss:jobfour quill:jobfour
expect_status 0 jobs-zero rqp_cfg install -j 0 moss:jobzero quill:jobzero
if ! file_has "jobfour" "${CALLS_DIR}/moss.log" || ! file_has "jobfour" "${CALLS_DIR}/quill.log"; then
    fail "-j 4 did not run both backends"
fi
if ! file_has "jobzero" "${CALLS_DIR}/moss.log" || ! file_has "jobzero" "${CALLS_DIR}/quill.log"; then
    fail "-j 0 did not run both backends"
fi

# --- SIGINT must not leave the package recorded as installed ---
# Background jobs ignore SIGINT when job control is off, so enable it and
# signal the whole group (rqp and the sleeping backend).
set +e
set -m
rqp --config "${CONFIG_PATH}" -y install quill:slowpkg >"${REPORT_DIR}/sigint.out" 2>"${REPORT_DIR}/sigint.err" &
sig_pid=$!
sleep 2
kill -INT -- "-${sig_pid}" 2>/dev/null || kill -INT "${sig_pid}" 2>/dev/null || true
wait "${sig_pid}"
sig_status=$?
set +m
set -e
if [ "${sig_status}" -eq 0 ]; then
    fail "SIGINT during install exited 0
$(dump_case sigint)"
fi
if [ -f "${PLUGIN_DIR}/quill/state/installed.txt" ] && file_has "slowpkg" "${PLUGIN_DIR}/quill/state/installed.txt"; then
    fail "SIGINT recorded a half-installed quill:slowpkg"
fi

printf 'trust failure modes passed\n'
EOF
    chmod +x "${WORKSPACE_DIR}/trust-checks.sh"
}

scenario_command() {
    printf 'bash %q' "${WORKSPACE_DIR}/trust-checks.sh"
}

scenario_assert() {
    if [ "$(read_status)" != "0" ]; then
        printf '%s\n' '--- trust-checks stderr ---' >&2
        cat "${STDERR_PATH}" >&2 || true
        printf '%s\n' '--- trust-checks stdout ---' >&2
        cat "${STDOUT_PATH}" >&2 || true
    fi
    assert_equals "0" "$(read_status)" "trust failure modes"
}
