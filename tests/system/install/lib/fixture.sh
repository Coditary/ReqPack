#!/usr/bin/env bash
# Build a file:// GitHub-release-api layout for install.sh (offline-friendly in containers).
set -euo pipefail

install_fixture_usage() {
    printf 'usage: prepare_install_release_fixture <bundle.tar.gz> <fixture-root> [tag-name]\n' >&2
}

install_fixture_detect_target() {
    if [ -n "${REQPACK_BUNDLE_TARGET:-}" ]; then
        printf '%s\n' "$REQPACK_BUNDLE_TARGET"
        return 0
    fi

    local os arch
    os=$(uname -s)
    arch=$(uname -m)
    case "$os" in
        Linux) os="linux" ;;
        Darwin) os="darwin" ;;
        *) return 1 ;;
    esac
    case "$arch" in
        x86_64 | amd64) arch="x86_64" ;;
        aarch64 | arm64) arch="aarch64" ;;
        *) return 1 ;;
    esac
    printf '%s-%s\n' "$arch" "$os"
}

prepare_install_release_fixture() {
    local bundle_archive="$1"
    local fixture_root="$2"
    local tag_name="${3:-v0.0.0-minimal-test}"

    [ -f "$bundle_archive" ] || {
        printf 'bundle missing: %s\n' "$bundle_archive" >&2
        return 1
    }

    local bundle_base target owner repo asset_name
    bundle_base="$(basename "$bundle_archive" .tar.gz)"
    if [[ "$bundle_base" =~ ^rqp-.+-((x86_64|aarch64)-(linux|darwin))$ ]]; then
        target="${BASH_REMATCH[1]}"
    elif target="$(install_fixture_detect_target)"; then
        :
    else
        printf 'could not parse target from bundle name: %s (set REQPACK_BUNDLE_TARGET)\n' "$bundle_base" >&2
        return 1
    fi

    owner="Coditary"
    repo="ReqPack"
    asset_name="rqp-${tag_name}-${target}.tar.gz"

    rm -rf "$fixture_root"
    mkdir -p "$fixture_root/assets" \
        "$fixture_root/release-api/repos/${owner}/${repo}/releases/tags/${tag_name}"

    cp "$bundle_archive" "$fixture_root/assets/${asset_name}"

    install_fixture_write_release_json() {
        local path="$1"
        mkdir -p "$(dirname "$path")"
        cat >"$path" <<EOF
{
  "tag_name": "${tag_name}",
  "assets": [
    {
      "name": "${asset_name}",
      "browser_download_url": "file://${fixture_root}/assets/${asset_name}"
    }
  ]
}
EOF
    }

    install_fixture_write_release_json "$fixture_root/release-api/repos/${owner}/${repo}/releases/latest"
    install_fixture_write_release_json "$fixture_root/release-api/repos/${owner}/${repo}/releases/tags/${tag_name}/release.json"

    printf 'Prepared install fixture tag=%s target=%s at %s\n' "$tag_name" "$target" "$fixture_root"
}

rewrite_install_fixture_for_container_mount() {
    local fixture_root="$1"
    local owner="Coditary"
    local repo="ReqPack"
    local fixture_tag="${2:-v0.0.0-minimal-test}"
    local rel json_path

    for rel in "repos/${owner}/${repo}/releases/latest" "repos/${owner}/${repo}/releases/tags/${fixture_tag}/release.json"; do
        json_path="${fixture_root}/release-api/${rel}"
        if [ -f "$json_path" ]; then
            sed -i "s|file://${fixture_root}/|file:///fixture/|g" "$json_path"
        fi
    done
}
