// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#version 440
#extension GL_GOOGLE_include_directive : require

#include "pixelposition.glsl"

layout(location = 0) in vec2 position;
layout(location = 1) in vec4 color;

layout(location = 0) out vec4 tint;

layout(std140, binding = 0) uniform Uniforms {
    mat4 modelView;
    mat4 projection;
    vec4 bounds;
    float opacity;
    float dpr;
} uniforms;

void main() {
    vec4 devicePosition = uniforms.modelView * vec4(position, 0.0, 1.0);

    if (uniforms.dpr > 0.0) {
        vec2 pixel = pixelPosition(devicePosition.xy * uniforms.dpr) / uniforms.dpr;

        // Only the inside edges of the padding meet the grid.
        if (uniforms.bounds.z > uniforms.bounds.x) {
            if (position.x == uniforms.bounds.x || position.x == uniforms.bounds.z)
                pixel.x = devicePosition.x;
            if (position.y == uniforms.bounds.y || position.y == uniforms.bounds.w)
                pixel.y = devicePosition.y;
        }

        devicePosition.xy = pixel;
    }

    gl_Position = uniforms.projection * devicePosition;
    tint = color * uniforms.opacity;
}
