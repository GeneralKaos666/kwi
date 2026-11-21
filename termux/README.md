<!--
SPDX-FileCopyrightText: 2026 Kwi contributors
SPDX-License-Identifier: CC0-1.0
-->
# Building Kwi in Termux

Kwi builds and runs natively in Termux (bionic, aarch64, no proot) against the
Qt 6 and KDE Frameworks 6 packages from the Termux `x11-repo`.

```bash
pkg install x11-repo
pkg install cmake ninja zig git curl tar pkg-config \
    qt6-qtbase qt6-qtdeclarative qt6-qtquickcontrols2 qt6-qtsvg qt6-qtshadertools \
    kf6-kcoreaddons kf6-kconfig kf6-kguiaddons kf6-ki18n kf6-kirigami kf6-kpty \
    kf6-kio kf6-knotifications kf6-kwindowsystem kf6-kcolorscheme kf6-kdbusaddons \
    kirigami-addons extra-cmake-modules

termux/build.sh
```

`termux/build.sh` builds the two dependencies that Termux does not package into
`~/.local/share/kwi-deps/install`:

* **libghostty-vt 1.0.1** – the Termux `ghostty` package ships the older
  `0.1.0-dev` C API, which lacks the symbols Kwi uses. The script builds the
  official release tarball with Zig. That build expects the Android NDK at
  `$PREFIX/opt/android-sdk/ndk/toolchains`, so the script links the newest
  installed NDK version to that path.
* **Kirigami App Components** – required by the Kwi application, not packaged.

The script then configures Kwi with `-DCMAKE_SYSTEM_NAME=Linux`, because Termux's
CMake otherwise reports an Android target while the Termux Qt package is a plain
Linux build. The KPart and the test suite are disabled.

## Running

Termux's X clients look for the display socket in `$PREFIX/tmp`, so `TMPDIR` must
not point elsewhere when launching:

```bash
tx11start
export TMPDIR=$PREFIX/tmp
$HOME/.local/share/kwi-deps/install/bin/kwi
```

Pass `--desktop-entry` to `termux/build.sh` to also install a `kwi` launcher,
the icon and the `.desktop` file into `$PREFIX`, which adds Kwi to the desktop
application menu.

## Known differences

The app runs with the same feature set as on a regular Linux desktop. KWindowEffects
blur and some platform integration features depend on the compositor available in
Termux:X11, and the KPart is not built.
