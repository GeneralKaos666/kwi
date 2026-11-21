#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
#
# Build Kwi natively in Termux (bionic, no proot).
#
# Usage:
#   termux/build.sh [--desktop-entry]
#
# Environment:
#   KWI_DEPS       dependency prefix (default: ~/.local/share/kwi-deps)
#   KWI_BUILD_DIR  CMake build directory (default: <repo>/build-termux)
#   KWI_PREFIX     install prefix (default: $KWI_DEPS/install)
#
# Termux needs two dependencies that its repositories do not ship:
# libghostty-vt 1.0.1+ (Termux has 0.1.0-dev) and Kirigami App Components.
# Both are built here into a private prefix.

set -euo pipefail

readonly GHOSTTY_VERSION="1.0.1"
readonly GHOSTTY_URL="https://release.files.ghostty.org/libghostty-vt/${GHOSTTY_VERSION}"
readonly GHOSTTY_SHA256="333dfce97641ef9b536bb9e08907ad86abaaada50e8f7417b70d9284adef37aa"
readonly GHOSTTY_DEPS_SHA256="91a4e10960a52bf5bf4b15aa2a2cddaff8a89d6cd903d3055bda4fd17de3356d"
readonly KIRIGAMI_APP_COMPONENTS_URL="https://invent.kde.org/libraries/kirigami-app-components.git"

readonly TERMUX_PREFIX="${PREFIX:?run this script inside Termux}"
SOURCE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
readonly SOURCE_DIR
readonly DEPS="${KWI_DEPS:-$HOME/.local/share/kwi-deps}"
readonly INSTALL="${KWI_PREFIX:-$DEPS/install}"
readonly GHOSTTY_SRC="$DEPS/src"
readonly GHOSTTY_PKGS="$DEPS/zig-packages"
readonly ZIG_CACHE="$DEPS/zig-cache"
readonly BUILD_DIR="${KWI_BUILD_DIR:-$SOURCE_DIR/build-termux}"
readonly DESKTOP_ENTRY="${1:-}"

log() { printf '==> %s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

need() {
    command -v "$1" >/dev/null 2>&1 || die "missing '$1' (pkg install ${2:-$1})"
}

fetch() {
    local url="$1" sha256="$2" target="$3"

    if [[ -f "$target" ]] && printf '%s  %s\n' "$sha256" "$target" | sha256sum --check --status; then
        return
    fi

    log "fetching $(basename "$target")"
    curl --fail --location --silent --show-error --output "$target" "$url"
    printf '%s  %s\n' "$sha256" "$target" | sha256sum --check --status || die "checksum mismatch: $url"
}

# zig's bundled Android build helper expects the NDK directly under ndk/,
# while the Termux android-sdk package installs versioned directories.
link_ndk() {
    local ndk="" dir

    for dir in "$TERMUX_PREFIX"/opt/android-sdk/ndk/*/; do
        [[ -d "$dir" ]] || continue
        [[ "$(basename "$dir")" == "toolchains" ]] && continue
        ndk="$dir"
    done

    [[ -n "$ndk" ]] || die "no Android NDK found (pkg install android-ndk)"
    [[ -d "$ndk/toolchains" ]] || die "incomplete NDK: $ndk"
    ln -sfn "${ndk%/}/toolchains" "$TERMUX_PREFIX/opt/android-sdk/ndk/toolchains"
}

build_ghostty_vt() {
    if [[ -f "$INSTALL/lib/libghostty-vt.so" ]]; then
        log "libghostty-vt already installed in $INSTALL"
        return
    fi

    log "building libghostty-vt $GHOSTTY_VERSION"
    mkdir -p "$GHOSTTY_SRC" "$GHOSTTY_PKGS" "$ZIG_CACHE" "$INSTALL"

    fetch "$GHOSTTY_URL/libghostty-vt-$GHOSTTY_VERSION.tar.gz" "$GHOSTTY_SHA256" "$DEPS/libghostty-vt.tar.gz"
    fetch "$GHOSTTY_URL/libghostty-vt-$GHOSTTY_VERSION-deps.tar.gz" "$GHOSTTY_DEPS_SHA256" "$DEPS/libghostty-vt-deps.tar.gz"

    tar -xf "$DEPS/libghostty-vt.tar.gz" --strip-components=1 -C "$GHOSTTY_SRC"
    tar -xf "$DEPS/libghostty-vt-deps.tar.gz" --strip-components=1 -C "$GHOSTTY_PKGS"

    link_ndk

    (
        cd "$GHOSTTY_SRC"
        ZIG_GLOBAL_CACHE_DIR="$ZIG_CACHE" zig build \
            --system "$GHOSTTY_PKGS" \
            -Doptimize=ReleaseFast \
            -Dcpu=baseline \
            --prefix "$INSTALL"
    )
}

build_kirigami_app_components() {
    local config="$INSTALL/lib/cmake/KF6KirigamiAppComponents/KF6KirigamiAppComponentsConfig.cmake"

    if [[ -f "$config" ]]; then
        log "Kirigami App Components already installed in $INSTALL"
        return
    fi

    log "building Kirigami App Components"
    if [[ -d "$DEPS/kirigami-app-components/.git" ]]; then
        git -C "$DEPS/kirigami-app-components" pull --ff-only
    else
        git clone --depth 1 "$KIRIGAMI_APP_COMPONENTS_URL" "$DEPS/kirigami-app-components"
    fi

    cmake -S "$DEPS/kirigami-app-components" -B "$DEPS/kirigami-app-components/build" \
        -G Ninja \
        -DCMAKE_SYSTEM_NAME=Linux \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$INSTALL" \
        -DBUILD_TESTING=OFF
    ninja -C "$DEPS/kirigami-app-components/build" install
}

configure_and_build() {
    # Termux's CMake reports CMAKE_SYSTEM_NAME=Android, but the Termux Qt
    # package is a regular Linux build without the Android platform hooks.
    log "configuring Kwi"
    QML_IMPORT_PATH="$INSTALL/lib/qml" cmake -S "$SOURCE_DIR" -B "$BUILD_DIR" \
        -G Ninja \
        -DCMAKE_SYSTEM_NAME=Linux \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DCMAKE_INSTALL_PREFIX="$INSTALL" \
        -DCMAKE_PREFIX_PATH="$INSTALL" \
        -DBUILD_KPART=OFF \
        -DBUILD_TESTING=OFF

    log "building Kwi"
    ninja -C "$BUILD_DIR"
    ninja -C "$BUILD_DIR" install
}

install_desktop_entry() {
    log "installing launcher and desktop entry"

    cat > "$TERMUX_PREFIX/bin/kwi" <<EOF
#!/usr/bin/env bash
# Generated by kwi termux/build.sh
export TMPDIR="$TERMUX_PREFIX/tmp"
export LD_LIBRARY_PATH="$INSTALL/lib\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
export QML_IMPORT_PATH="$INSTALL/lib/qml\${QML_IMPORT_PATH:+:\$QML_IMPORT_PATH}"
export XDG_DATA_DIRS="$INSTALL/share:$TERMUX_PREFIX/share\${XDG_DATA_DIRS:+:\$XDG_DATA_DIRS}"
exec "$INSTALL/bin/kwi" "\$@"
EOF
    chmod 755 "$TERMUX_PREFIX/bin/kwi"

    install -Dm644 "$INSTALL/share/applications/org.kde.kwi.desktop" \
        "$TERMUX_PREFIX/share/applications/org.kde.kwi.desktop"

    local size
    for size in 16x16 22x22 24x24 32x32 48x48; do
        install -Dm644 "$INSTALL/share/icons/hicolor/$size/apps/org.kde.kwi.png" \
            "$TERMUX_PREFIX/share/icons/hicolor/$size/apps/org.kde.kwi.png"
    done
    install -Dm644 "$INSTALL/share/icons/hicolor/scalable/apps/org.kde.kwi.svg" \
        "$TERMUX_PREFIX/share/icons/hicolor/scalable/apps/org.kde.kwi.svg"

    command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$TERMUX_PREFIX/share/applications" || true
    command -v kbuildsycoca6 >/dev/null 2>&1 && kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
}

need cmake cmake
need ninja ninja
need zig zig
need git git
need curl curl
need tar tar

build_ghostty_vt
build_kirigami_app_components
configure_and_build

if [[ "$DESKTOP_ENTRY" == "--desktop-entry" ]]; then
    install_desktop_entry
fi

log "done: $INSTALL/bin/kwi"
cat <<EOF

Run it:
  TMPDIR=$TERMUX_PREFIX/tmp DISPLAY=:0 \\
    LD_LIBRARY_PATH=$INSTALL/lib QML_IMPORT_PATH=$INSTALL/lib/qml \\
    $INSTALL/bin/kwi

Add --desktop-entry to install the launcher, icon and menu entry into $TERMUX_PREFIX.
EOF
