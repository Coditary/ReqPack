[![Tests](https://github.com/Coditary/ReqPack/actions/workflows/tests.yml/badge.svg)](https://github.com/Coditary/ReqPack/actions/workflows/tests.yml)
[![Release](https://github.com/Coditary/ReqPack/actions/workflows/release.yml/badge.svg)](https://github.com/Coditary/ReqPack/actions/workflows/release.yml)
[![Coverage](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/Coditary/ReqPack/main/.github/badges/coverage.json)](https://github.com/Coditary/ReqPack/actions/workflows/coverage.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](./LICENSE)

# ReqPack

ReqPack is universal package-manager orchestrator.
It gives you one CLI for installing, updating, auditing, snapshotting, and inspecting packages across multiple ecosystems while keeping real package-manager work inside dedicated plugins.

Examples in this README use `rqp`, because that is built binary name.

## What ReqPack Does Well

- One command surface for multiple ecosystems.
- Manifest-based installs via `reqpack.lua`.
- Embedded Lua environments with a guaranteed `ffi` module (LuaJIT `ffi` when present, otherwise the vendored cffi-lua module).
- Plugin wrappers and registry-backed plugin refresh.
- Built-in audit and SBOM export flows.
- Remote command server and remote client profiles.
- XDG-friendly config, cache, and data locations.
- Coverage, test, and release automation in GitHub Actions.

## Quick Start

```bash
rqp install apt curl git
rqp install npm express
rqp install apt:curl npm:express
rqp update apt
rqp plugin update --all
rqp list apt
rqp outdated
rqp audit .
rqp sbom --format cyclonedx-json --output sbom.json
rqp snapshot --output reqpack.lua
```

## CLI Cheat Sheet

| Task | Command / flags |
| --- | --- |
| Show help | `rqp --help`, `rqp <command> -h` |
| Dry-run before changes | `rqp install ... --dry-run` |
| CI-safe run | `--non-interactive --stop-on-first-failure` |
| Use more parallelism | `--jobs 8` or `--jobs-max` |
| Use custom config | `rqp --config ~/.config/reqpack/dev.lua ...` |
| Use custom registry or plugin dir | `rqp --registry ./registry --plugin-dir ./plugins ...` |
| Override proxy target | `rqp -Dproxy.java.default=gradle install java ...` |
| Strict security gate | `install ... --audit --abort-on-unsafe --severity-threshold high --fail-on-unresolved-version` |
| Write structured logs | `--verbose --log-level debug --structured-log-file ./reqpack.jsonl` |
| Export audit file | `rqp audit . --format sarif --output audit.sarif` |
| Export SBOM file | `rqp sbom . --format cyclonedx-json --output sbom.json` |
| Refresh host cache | `rqp host refresh` |
| Start remote server | `rqp serve --remote --token secret` |

Full flag inventory later in this README under [CLI Overrides And Terminal Flags](#cli-overrides-and-terminal-flags).

## Requirements

ReqPack core currently targets:

- Linux and macOS.
- CMake 3.15+.
- C++20 compiler.
- Rust (`rustc`) for reqpack-security-core CycloneDX FFI.
- Go for the `trivydb-exporter` helper (configure-time `FATAL` if missing).
- Lua 5.4 development files.
- libffi (vendored cffi-lua is built and linked from source).
- CLI11.
- libcurl.
- Boost.
- OpenSSL.
- fmt.
- spdlog.
- zstd.
- LMDB.
- sol2 headers.
- Git for Git-backed plugin refresh.

Self-update note:
`rqp self-update` downloads the matching release binary. Bare `rqp update` without arguments still works but prints a deprecation hint.

## Source Layout

This repository is the **CLI** (`rqp`). Domain logic lives in sibling **ReqPack-Core** (`src/{platform,engine,ecosystem,workflows}/`, headers `include/reqpack/`). OSV/validator logic lives in **reqpack-security-core**. Lua wrappers live in **reqpack-plugins**.

In this repo:

- `src/main/cpp/main.cpp` and `main_*.cpp` for entrypoint, dispatch, live tests, self-update
- `src/main/cpp/cli` and `src/main/include/cli` for CLI parsing and help
- `src/main/cpp/output` and `src/main/include/output` for `IDisplay`, `LiveDisplay`, logging

Examples in Core / security-core:

- `ReqPack-Core/include/reqpack/registry.h` (and related public headers)
- `reqpack-security-core/src/validator/validator.cpp`
- `ReqPack-Core/src/workflows/remote/serve_remote.cpp`
- `ReqPack-Core/tests/unit/`, `ReqPack-Core/tests/integration/`
- `reqpack/tests/unit/` (`cli::unit::`)

## Installation

### Option 1: Use Release Binary

Tagged releases publish archives named `rqp-<tag>-<target>.tar.gz`.
Each archive currently contains `rqp` binary and `SHA256SUMS` is published alongside release assets.

```bash
curl -fsSL https://raw.githubusercontent.com/Coditary/ReqPack/main/install.sh | sh
```

`install.sh` detects OS and architecture, downloads matching release binary, installs it to `~/.local/bin/rqp`, and writes default self-update config if missing. It does **not** run `rqp update --all` (that would refresh every plugin wrapper in the registry). After install, use `rqp host refresh` or `rqp plugin update <system>` when you actually need plugins.

On minimal Debian/Ubuntu images without `curl`, either pipe from a host that has `curl`, or run:

```bash
apt-get update && apt-get install -y --no-install-recommends ca-certificates curl
curl -fsSL https://raw.githubusercontent.com/Coditary/ReqPack/main/install.sh | sh
```

Linux release binaries are built on Debian 12 (glibc 2.36) so they run on Bookworm, Fedora 38+, Ubuntu 22.04+, and newer. Older published Linux binaries built on Ubuntu 24.04 may fail on Debian 12 with `GLIBC_2.38 not found`; use a current release or build from source.

If you prefer manual asset installation:

```bash
tar -xzf "rqp-vX.Y.Z-x86_64-linux.tar.gz"
chmod +x rqp
mkdir -p ~/.local/bin
cp rqp ~/.local/bin/rqp
```

### Option 2: Use Container Image

Tagged releases also publish Linux container images to `ghcr.io/coditary/reqpack` for `linux/amd64` and `linux/arm64`.
Those images are now validated in Podman-backed system tests before release publish.

```bash
docker pull ghcr.io/coditary/reqpack:vX.Y.Z
docker run --rm -v "$PWD:/workspace" ghcr.io/coditary/reqpack:vX.Y.Z --help
docker run --rm -v "$PWD:/workspace" ghcr.io/coditary/reqpack:vX.Y.Z sbom .
```

To keep ReqPack config, cache, and self-update data between runs, mount:

```bash
docker run --rm \
  -v "$PWD:/workspace" \
  -v "$HOME/.config/reqpack:/root/.config/reqpack" \
  -v "$HOME/.cache/reqpack:/root/.cache/reqpack" \
  -v "$HOME/.local/share/reqpack:/root/.local/share/reqpack" \
  ghcr.io/coditary/reqpack:vX.Y.Z host refresh
```

Container note:
ReqPack inside Docker can only use package-manager tools available inside container, not package managers installed on your host.

### Option 3: Build From Source On Ubuntu Or Debian

```bash
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
  build-essential ca-certificates cmake curl git pkg-config \
  libboost-dev libcli11-dev libcurl4-openssl-dev libfmt-dev \
  libffi-dev libspdlog-dev libssl-dev libzstd-dev

git clone https://github.com/Coditary/ReqPack.git
cd ReqPack
git clone --depth 1 -b v3.3.0 https://github.com/ThePhD/sol2.git /tmp/reqpack-sol2
cmake -S . -B build -DSOL2_INCLUDE_DIR=/tmp/reqpack-sol2/include
cmake --build build --parallel --target ReqPack reqpack_test_targets
ctest --test-dir build --output-on-failure
```

Run binary with:

```bash
./build/rqp --help
```

### Option 4: Build From Source On macOS

```bash
brew install cli11 fmt spdlog boost zstd openssl@3 lua@5.4 libffi ccache

git clone https://github.com/Coditary/ReqPack.git
cd ReqPack
git clone --depth 1 -b v3.3.0 https://github.com/ThePhD/sol2.git /tmp/reqpack-sol2

BREW_PREFIX="$(brew --prefix)"
OPENSSL_PREFIX="$(brew --prefix openssl@3)"
LUA_PREFIX="$(brew --prefix lua@5.4)"
ZSTD_PREFIX="$(brew --prefix zstd)"

cmake -S . -B build \
  -DSOL2_INCLUDE_DIR=/tmp/reqpack-sol2/include \
  -DCMAKE_PREFIX_PATH="${BREW_PREFIX};${OPENSSL_PREFIX};${LUA_PREFIX};${ZSTD_PREFIX}" \
  -DOPENSSL_ROOT_DIR="${OPENSSL_PREFIX}" \
  -DREQPACK_ZSTD_LIBRARY="${ZSTD_PREFIX}/lib/libzstd.dylib" \
  -DLUA_INCLUDE_DIR="${LUA_PREFIX}/include/lua" \
  -DLUA_LIBRARIES="${LUA_PREFIX}/lib/liblua.5.4.dylib"

cmake --build build --parallel --target ReqPack reqpack_test_targets
ctest --test-dir build --output-on-failure
```

## Everyday Usage

### Common Commands

| Command | Purpose | Example |
| --- | --- | --- |
| `install` | Install packages, local targets, or manifest contents | `rqp install apt curl git` |
| `remove` | Remove packages | `rqp remove npm express` |
| `update` | Update packages or manifests; wrapper refresh via `plugin` / `--plugins` | `rqp update apt` |
| `self-update` | Update rqp release binary (preferred over bare `rqp update`) | `rqp self-update` |
| `plugin` | Wrapper update, ensure, test, info | `rqp plugin update --all` |
| `search` | Search available packages | `rqp s apt curl` |
| `list` | List installed packages | `rqp ls dnf` |
| `info` | Show package metadata | `rqp info brew jq` |
| `outdated` | Show packages with newer versions | `rqp out dnf` |
| `ensure` | Ensure plugin requirements are installed | `rqp ensure apt brew` |
| `audit` | Audit packages or manifests for vulnerabilities | `rqp audit .` |
| `sbom` | Export SBOM for installed packages | `rqp sbom --format cyclonedx-json --output sbom.json` |
| `snapshot` | Write installed-package state to `reqpack.lua` | `rqp snapshot --output reqpack.lua` |
| `host refresh` | Refresh cached host metadata | `rqp host refresh` |
| `test-plugin` | Run hermetic plugin conformance cases | `rqp test-plugin --plugin demo --preset core` |
| `serve` | Run stdin or remote command server | `rqp serve --remote --token secret` |
| `remote` | Connect to configured remote profile | `rqp remote dev list apt` |

### Install Packages

```bash
rqp install apt curl git
rqp install npm express lodash brew jq
rqp install apt:curl npm:express
rqp install brew ./my-formula.rb
```

ReqPack also supports manifest installs from current directory or any directory containing `reqpack.lua`:

```bash
rqp install .
rqp install ./myproject
rqp install /absolute/path/to/project
```

Batch mode from stdin is useful for automation:

```bash
printf 'install dnf curl\ninstall npm express\n' | rqp install --stdin
```

### Remove And Update

```bash
rqp remove apt curl
rqp remove apt:curl npm:lodash

rqp self-update
rqp update apt
rqp update apt -a
rqp plugin update pip
rqp plugin update --all
rqp update --plugins pip
rqp update sys pip
rqp update apt:curl npm:express
```

Update behavior:

- `rqp self-update` (or legacy `rqp update` with no args) downloads the configured release binary.
- `rqp update <system>` updates **all packages** for that system (same as `-a` / `--all`).
- `rqp plugin update <system>` or `rqp update --plugins <system>` refreshes the Git-backed plugin wrapper.
- `rqp plugin update --all` or `rqp update --all` refreshes all installed plugin wrappers.
- `rqp update sys <tool>` updates the package-manager binary through the sys layer.

### Search, List, Info, Outdated

```bash
rqp search dnf python3 --arch noarch --arch x86_64
rqp list
rqp list apt
rqp info npm express
rqp outdated dnf --type doc
```

`search`, `list`, and `outdated` support repeatable `--arch` and `--type` filters where plugin supports them.

### CLI Overrides And Terminal Flags

ReqPack can override many runtime settings directly in terminal instead of only through `config.lua`.

Global runtime overrides accepted by CLI parser:

- config and registry: `--config <path>`, `--registry <path>`, `--registry-path <path>`, `--plugin-dir <path>`, `--no-auto-load-plugins`, `--no-proxy-expansion`, `-Dproxy.<name>.default=<target>`
- execution and interaction: `--dry-run`, `--jobs <n>`, `--jobs-max`, `--stop-on-first-failure`, `--no-transaction-db`, `--non-interactive`, `--archive-password <value>`
- security and audit policy: `--audit`, `--no-security`, `--prompt-on-unsafe`, `--abort-on-unsafe`, `--severity-threshold <low|medium|high|critical>`, `--score-threshold <0.0-10.0>`, `--osv-db <path>`, `--osv-feed <url-or-path>`, `--osv-refresh <manual|periodic|always>`, `--osv-refresh-interval <seconds>`, `--osv-overlay <path>`, `--ignore-vuln <id>`, `--allow-vuln <id>`, `--fail-on-unresolved-version`, `--prompt-on-unresolved-version`, `--strict-ecosystem-mapping`, `--include-withdrawn-in-report`, `--report`, `--report-format <none|json|cyclonedx>`, `--report-output <path>`
- logging: `--log-level <trace|debug|info|warn|error|critical>`, `--log-console`, `--no-log-console`, `--verbose`, `--log-pattern <value>`, `--log-file <path>`, `--structured-log-file <path>`, `--log-capture-display`, `--no-log-capture-display`, `--log-category <name>`, `--backtrace`
- SBOM defaults and export behavior: `--sbom-format <table|json|cyclonedx-json>`, `--sbom-output <path>`, `--sbom-no-pretty`, `--sbom-no-dependency-edges`, `--sbom-skip-missing-packages`, `--sbom-fail-on-missing-package`

Command-specific flags you can set in terminal:

| Command | Flags |
| --- | --- |
| `install` | `--stdin` |
| `update` | `--all` |
| `search`, `list`, `outdated` | `--arch <value>`, `--type <value>`, `--wide`, `--no-wrap`; `list` also `--group` |
| `audit` | `--format <table|json|cyclonedx-vex-json|sarif>`, `--output <path>`, `--force`, `--wide`, `--no-wrap` |
| `sbom` | `--format <table|json|cyclonedx-json>`, `--output <path>`, `--force`, `--wide`, `--no-wrap` |
| `snapshot` | `--output <path>`, `--force` |
| `pack` | `--output <path>`, `--payload-dir <path>`, `--force` |
| `test-plugin` | `--plugin <path-or-id>`, `--preset <name>`, `--case <file.lua>`, `--cases <directory>`, `--report <file.json>` |
| `serve` | `--stdin`, `--remote`, `--json`, `--http`, `--https`, `--bind <addr>`, `--port <n>`, `--token <value>`, `--username <name>`, `--password <value>`, `--readonly`, `--max-connections <n>` |

Important CLI notes:

- `--verbose` currently turns logger console output on; it does not raise log level by itself
- `--jobs` and `--jobs-max` cannot be combined
- archive password can also come from `REQPACK_ARCHIVE_PASSWORD`
- `--token` and `--username`/`--password` cannot be combined for `serve --remote`
- `--http` and `--https` are reserved for future `serve` modes, not production-ready server protocols yet
- `--report` writes a validator report to `--report-output` (`json` or `cyclonedx`)
- `--sbom-no-pretty` writes compact native SBOM JSON; `--sbom-no-dependency-edges` omits the dependency graph

Examples:

```bash
rqp --config ~/.config/reqpack/ci.lua --log-level debug install npm react --prompt-on-unsafe
rqp update --all --jobs-max --structured-log-file ./reqpack.jsonl
rqp audit . --osv-feed ./test-data/osv --strict-ecosystem-mapping --output audit.sarif --format sarif
rqp sbom npm react --sbom-skip-missing-packages --output sbom.json
rqp serve --remote --json --bind 127.0.0.1 --port 4545 --readonly --max-connections 4
```

For full per-command help, run `rqp --help` or `rqp <command> -h`.

### Snapshot And Restore

`snapshot` writes packages tracked in ReqPack history into portable `reqpack.lua` manifest.

```bash
rqp snapshot --output reqpack.lua
rqp install .
```

### Plugin Testing

`test-plugin` runs hermetic plugin conformance cases against one Lua plugin without touching a real package manager.

Use `--live` (preset `.reqpack-test/live/`) inside a distro container to exercise real package-manager commands without `fakeExec` mocks.

```bash
rqp test-plugin --plugin ./plugins/demo --case ./cases/install.lua
rqp test-plugin --plugin demo --cases ./tests/plugins/demo
rqp test-plugin --plugin demo --preset core --report ./plugin-test-report.json
```

Command notes:

- `--plugin` accepts plugin id, plugin directory, or direct script path.
- `--case` adds one Lua case file.
- `--cases` loads all `*.lua` files from a directory.
- `--preset core` loads built-in preset cases from `<plugin>/.reqpack-test/core/`.
- `--report` writes JSON summary including commands, stdout, stderr, artifacts, and event payloads.

Minimal case shape:

```lua
return {
  name = "install success",
  request = {
    action = "install",
    system = "demo",
    packages = {
      { name = "curl", version = "8.0" }
    }
  },
  fakeExec = {
    {
      match = "demo-pm install curl",
      exitCode = 0,
      stdout = "ok\n",
      stderr = "",
      success = true,
    }
  },
  expect = {
    success = true,
    commands = { "demo-pm install curl" },
    stdout = { "ok\n" },
    events = { "installed", "success" },
    eventPayloads = {
      installed = "{name=curl}",
      success = "ok",
    },
  }
}
```

Available `expect` checks in MVP+:

- `success`
- `commands`
- `stdout`
- `stderr`
- `events`
- `eventPayloads`
- `artifacts`
- `resultCount`
- `resultName`
- `resultVersion`

### Audit

ReqPack can audit installed packages, explicit package lists, or manifests.

```bash
rqp audit
rqp audit npm react
rqp audit npm:react maven:org.junit:junit
rqp audit .
rqp audit ./reqpack.lua
rqp audit --format cyclonedx-vex-json --output audit.json
rqp audit --format sarif --output audit.sarif
```

Audit behavior:

- Without `--output`, exit code is `1` when findings exist.
- With `--output`, export still succeeds with exit code `0`.
- Output formats: `table`, `json`, `cyclonedx-vex-json`, `sarif`.

### SBOM

ReqPack can export installed-package inventory as terminal table, JSON, or CycloneDX JSON.

```bash
rqp sbom
rqp sbom apt npm
rqp sbom --format json
rqp sbom --format cyclonedx-json --output sbom.json
```

SBOM output formats:

- `table`
- `json`
- `cyclonedx-json`

Useful SBOM flags:

- `--wide`
- `--no-wrap`
- `--force`
- `--sbom-skip-missing-packages`

### Remote Mode

ReqPack has two remote pieces:

- `rqp serve --remote` starts remote TCP command server.
- `rqp remote <profile>` connects to profile from `remote.lua`.

Today, text and JSON protocols are usable.
`--http` and `--https` are reserved for future server mode and should not be documented as production-ready yet.

Minimal `~/.config/reqpack/remote.lua` example:

```lua
profiles = {
  dev = {
    host = "127.0.0.1",
    port = 4545,
    protocol = "auto",
    token = "secret",
  },
}

users = {
  admin = {
    token = "secret",
    isAdmin = true,
  },
}
```

Examples:

```bash
rqp serve --remote --bind 127.0.0.1 --port 4545 --token secret
rqp serve --remote --json --readonly --max-connections 4
rqp remote dev list apt
rqp remote dev install apt curl
```

## Manifest Example

Project manifests use `reqpack.lua`.

```lua
return {
  packages = {
    { system = "dnf", name = "curl" },
    { system = "npm", name = "express", version = "4.18.0" },
  }
}
```

## Lua Environments And FFI

Every embedded Lua environment (manifests, plugin scripts, package hooks)
always provides an `ffi` module:

- On LuaJIT-based builds, the built-in LuaJIT `ffi` is used.
- Otherwise, ReqPack bundles [cffi-lua](https://github.com/q66/cffi-lua)
  (a portable, libffi-backed FFI that is mostly API-compatible with the
  LuaJIT FFI) and registers it as global `ffi` and via `require("ffi")`
  where the `package` library is open.

```lua
-- usable inside reqpack.lua manifests
local ffi = require("ffi")
ffi.cdef("typedef struct { int major; int minor; } version_t;")
```

## Minimal Config Example

Minimal `~/.config/reqpack/config.lua` example:

```lua
return {
  interaction = {
    interactive = true,
  },
  execution = {
    jobs = 4,
    jobsMode = "fixed",
  },
  security = {
    enabled = true,
    onUnsafe = "prompt",
    severityThreshold = "critical",
  },
  registry = {
    remoteUrl = "https://github.com/Coditary/rqp-registry.git",
    refreshMode = "periodic",
    refreshIntervalSeconds = 3600,
  },
  selfUpdate = {
    releaseApiBaseUrl = "https://api.github.com",
    releaseTag = "latest",
    linkPath = "~/.local/bin/rqp",
  },
}
```

Useful config areas for daily use:

- `interaction.interactive`
- `execution.jobs` and `execution.jobsMode`
- `security.enabled` (default: off; use `--audit` or `security.enabled = true` in config), `security.onUnsafe`, `security.severityThreshold`, `security.scoreThreshold`
- `registry.remoteUrl`, `registry.pluginDirectory`, `registry.sources`
- `registry.refreshMode` (`manual`, `periodic`, `always`) and `registry.refreshIntervalSeconds` (default: periodic, 3600s)
- `selfUpdate.repoUrl`, `selfUpdate.releaseApiBaseUrl`, `selfUpdate.releaseTag`, `selfUpdate.linkPath`
- `sbom.defaultFormat`, `sbom.defaultOutputPath`

## Config And File Locations

ReqPack follows XDG base-directory rules.

Config:

- `$XDG_CONFIG_HOME/reqpack/config.lua`
- `$XDG_CONFIG_HOME/reqpack/remote.lua`
- fallback: `~/.config/reqpack/...`

Data:

- `$XDG_DATA_HOME/reqpack/plugins`
- `$XDG_DATA_HOME/reqpack/repos`
- `$XDG_DATA_HOME/reqpack/registry`
- `$XDG_DATA_HOME/reqpack/history`
- `$XDG_DATA_HOME/reqpack/rqp/state`
- `$XDG_DATA_HOME/reqpack/self/bin`
- `$XDG_DATA_HOME/reqpack/security/index`
- `$XDG_DATA_HOME/reqpack/security/osv`
- fallback: `~/.local/share/reqpack/...`

Cache:

- `$XDG_CACHE_HOME/reqpack/transactions`
- `$XDG_CACHE_HOME/reqpack/security/cache`
- `$XDG_CACHE_HOME/reqpack/host/info.v1.json`
- fallback: `~/.cache/reqpack/...`

Binary link:

- self-update symlink default: `~/.local/bin/rqp`

Registry notes:

- default registry remote: `https://github.com/Coditary/rqp-registry.git`
- workspace plugin trees are auto-used when `rqp` still has the default plugin directory and no `--config` / `--plugin-dir`: `./plugins`, else `./reqpack-plugins`, else `../reqpack-plugins` (typical when the cwd is the CLI checkout next to the plugin repo)

Lua wrappers in the workspace use letter buckets, e.g. `reqpack-plugins/d/dnf`.

## Development Shortcuts

```bash
make build
make install      # beta: ~/.local/opt/beta-bin/rqp + ~/.local/bin/rqp-beta
make install-dev  # also replace ~/.local/bin/rqp (after self-update use rqp-beta instead)
make uninstall
make test
make test-unit
make test-smoke
make test-coverage
make profile-tests
```

Coverage writes `Coverage.xml` below `build/coverage/Testing/...` and summary is derived from `src/main/cpp` sources.
Profiling writes reports below `build/profile/profile-data/`.

### System-Test Helpers

ReqPack now has dedicated artifact-level system tests in addition to CTest-based unit and integration tests.

- Linux system tests package `rqp`, build temporary runtime image in Podman, then run end-to-end fixture checks.
- **Minimal install tests** (`make install-minimal-tests`) run `install.sh` in bare Debian/Alpine containers; see `tests/system/install-minimal/README.md`.
- macOS system tests package `rqp`, extract bundle, then run same fixture flow natively.
- Live container tests (`make system-tests-live`) run real package-manager lifecycles inside distro images with plugins from `reqpack-plugins` (see `tests/system/live/README.md`).

Local examples:

```bash
bash .github/scripts/configure-build.sh build linux -DSOL2_INCLUDE_DIR=/tmp/reqpack-sol2/include
bash scripts/package_release_bundle.sh build/rqp /tmp/rqp-test.tar.gz linux
bash .github/scripts/run-system-tests-linux.sh /tmp/rqp-test.tar.gz "$PWD" x86_64-linux
```

```bash
bash .github/scripts/configure-build.sh build macos \
  -DSOL2_INCLUDE_DIR=/tmp/reqpack-sol2/include \
  -DCMAKE_PREFIX_PATH="${BREW_PREFIX};${OPENSSL_PREFIX};${LUA_PREFIX};${ZSTD_PREFIX}" \
  -DOPENSSL_ROOT_DIR="${OPENSSL_PREFIX}" \
  -DREQPACK_ZSTD_LIBRARY="${ZSTD_PREFIX}/lib/libzstd.dylib" \
  -DLUA_INCLUDE_DIR="${LUA_PREFIX}/include/lua" \
  -DLUA_LIBRARIES="${LUA_PREFIX}/lib/liblua.5.4.dylib"
bash scripts/package_release_bundle.sh build/rqp /tmp/rqp-test.tar.gz macos
bash .github/scripts/run-system-tests-macos.sh /tmp/rqp-test.tar.gz "$PWD"
```

## CI/CD

Repo ships three documentation-visible automation signals:

- `Tests`: artifact-first build matrix for `x86_64-linux`, `aarch64-linux`, and `aarch64-darwin`, then fan-out unit, integration, and system verification.
- `Release`: tag-driven artifact-first packaging flow for `x86_64-linux`, `aarch64-linux`, and `aarch64-darwin` plus `SHA256SUMS` and Linux GHCR image publication.
- `Coverage`: Linux coverage run that updates README badge from GitHub Actions on pushes to `main` and uploads report artifacts for pull requests.

Release workflow builds each target once per workflow run, then reuses those exact tested outputs for:

- archived build-tree CTest replay
- Linux Podman system tests
- Darwin native system tests
- GHCR image publication
- GitHub release asset publication

Coverage badge note:
it will show `pending` until first successful `Coverage` workflow run on `main` writes `.github/badges/coverage.json`.

Relevant workflow files:

- `.github/workflows/tests.yml`
- `.github/workflows/release.yml`
- `.github/workflows/coverage.yml`

## Repository Layout

- `src/main/cpp`: CLI, dispatch, output.
- `src/main/include`: CLI and display headers.
- Sibling `reqpack-plugins/`: Lua wrappers (not vendored inside this CLI tree).
- `tests/`: CLI unit tests (`cli::unit::`) and system/live helpers.
- `.github/workflows/`: CI, coverage, and release automation.

## Contributing

Contribution guide lives in [`CONTRIBUTING.md`](./CONTRIBUTING.md).
If you want to improve core behavior, add tests, report bugs, or propose plugin/runtime changes, start there.

## License

ReqPack is licensed under `0BSD`.
Use it, modify it, fork it, ship it.
No attribution requirements, no field-of-use restrictions, no warranty.
