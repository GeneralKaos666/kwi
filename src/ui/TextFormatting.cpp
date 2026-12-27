// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "TextFormatting.h"

#include <KTextToHTML>
#include <QChar>
#include <QLatin1Char>

namespace Kwi
{
// TODO upstream: add qmltypes for KCoreAddons' dynamically registered KTextToHTML
// singleton. This downstream wrapper avoids qmllint's unresolved-type and
// missing-property errors. Call the public QML API directly once it has metadata.
QString TextFormatting::plainTextToHtml(const QString &text)
{
    if (text.isEmpty()) {
        return {};
    }

    // Preserve literal spacing and force AutoText to decode escaped entities.
    return QStringLiteral("<span>") + KTextToHTML::convertToHtml(text, KTextToHTML::PreserveSpaces | KTextToHTML::IgnoreUrls) + QStringLiteral("</span>");
}

QString TextFormatting::sessionToolTip(const QString &title, const QString &description)
{
    if (title.isEmpty() || description.isEmpty()) {
        return plainTextToHtml(title.isEmpty() ? description : title);
    }

    return QStringLiteral("<b>%1</b><br>%2").arg(plainTextToHtml(title), plainTextToHtml(description));
}

QString TextFormatting::escapeBidiControls(const QString &text)
{
    QString result;
    result.reserve(text.size());

    // Escape bidi control characters, which can otherwise obscure the
    // character order delivered to the terminal, and thereby hide e.g.
    // shell commands.
    for (const QChar character : text) {
        const uint code{character.unicode()};

        if (code == 0x061c || code == 0x200e || code == 0x200f || (code >= 0x202a && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069)) {
            result += QStringLiteral("\\u%1").arg(code, 4, 16, QLatin1Char('0'));
        } else {
            result += character;
        }
    }

    return result;
}
}
