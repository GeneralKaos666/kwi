<!--
SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
SPDX-License-Identifier: CC0-1.0
-->
# <img src="logo.png" width="32"/> Kwi

Kwi is a modern and fast terminal for KDE Plasma and other desktops.

Kwi also provides modern and fast terminal components for embedding to KDE/Qt developers.

It is built on libghostty-vt and KDE Frameworks such as KPty and Kirigami.

The project includes:

* The Kwi main application.
* A public QML module API for embedding into Qt Quick/Kirigami-based apps.
* A KPart plugin for embedding into QWidget-based apps.

The Kwi application and KPart use the QML module.


## Get in touch

Join [#kwi:kde.org](https://matrix.to/#/#kwi:kde.org) on Matrix for user and developer chat.


## Dependencies:

- CMake 3.28+
- Qt 6.11+
- KDE Frameworks 6.29+
- Kirigami Addons 1.11+ (application or KPart)
- Kirigami App Components 1.1+ (application only)
- libghostty-vt 1.0.2+ (either CMake or PkgConfig)


## Latest Release

<a href='https://flathub.org/apps/details/org.kde.kwi'><img width='190px' alt='Download on Flathub' src='https://flathub.org/assets/badges/flathub-badge-i-en.png'/></a>


## Nightly Packages

* [Install Kwi Nightly](https://cdn.kde.org/flatpak/kwi-nightly/org.kde.kwi.flatpakref) (Flatpak package)
* [Add Kwi Nightly repository](https://cdn.kde.org/flatpak/kwi-nightly/kwi-nightly.flatpakrepo) (Flatpak repository)


## Licenses

Kwi's libraries are licensed under LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL.

The Kwi application is licensed under GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL.
