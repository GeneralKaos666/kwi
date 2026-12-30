// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#pragma once

#include <QPoint>
#include <QRegion>
#include <QUrl>
#include <QVariantList>

namespace GhosttyQt
{
struct Frame;
}

namespace Kwi
{
class Session;

namespace TerminalLinks
{
[[nodiscard]] QUrl at(const Session &session, const GhosttyQt::Frame &frame, QPoint cell, QRegion *cells);
[[nodiscard]] QRegion selectionAt(const Session &session, const GhosttyQt::Frame &frame, QPoint cell);
[[nodiscard]] QVariantList visible(const Session &session, const GhosttyQt::Frame &frame);
}
}
