// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

vec2 pixelPosition(vec2 position) {
    vec2 subpixel = position * 64.0;
    // Allow for float roundoff from transforms at 1/64-pixel rounding boundaries.
    const float epsilon = 1.1920929e-7;
    vec2 error = abs(subpixel) * (4.0 * epsilon);
    return floor(floor(subpixel + 0.5 + error) / 64.0 + 0.5);
}
