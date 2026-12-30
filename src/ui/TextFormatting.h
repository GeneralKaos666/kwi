// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#pragma once

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Kwi
{
class TextFormatting : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    [[nodiscard]] Q_INVOKABLE static QString plainTextToHtml(const QString &text);
    [[nodiscard]] Q_INVOKABLE static QString sessionToolTip(const QString &title, const QString &description);
    [[nodiscard]] Q_INVOKABLE static QString escapeBidiControls(const QString &text);
};
}
