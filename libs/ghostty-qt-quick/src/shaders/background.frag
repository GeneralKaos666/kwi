// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#version 440

layout(location = 0) in vec4 tint;
layout(location = 0) out vec4 fragment;

void main() {
    fragment = tint;
}
