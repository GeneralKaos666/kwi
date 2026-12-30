// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#pragma once

#include <QAction>
#include <QList>
#include <QObject>
#include <QQmlListProperty>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

Q_MOC_INCLUDE("DesktopIntegration.h")

namespace Kwi
{
class DesktopIntegration;

struct ActionForeign {
    Q_GADGET
    QML_FOREIGN(QAction)
    QML_ANONYMOUS
};

class LinkActions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQmlListProperty<QAction> actions READ qmlActions NOTIFY refreshed)
    Q_PROPERTY(QAction *chooserAction READ chooserAction NOTIFY refreshed)
    Q_PROPERTY(QQmlListProperty<QAction> applications READ qmlApplications NOTIFY refreshed)
    Q_PROPERTY(QString menuTitle READ menuTitle NOTIFY refreshed)

public:
    using QObject::QObject;

    Q_INVOKABLE void refresh(const QUrl &url, Kwi::DesktopIntegration *desktop);

    [[nodiscard]] QList<QAction *> actions() const;
    [[nodiscard]] QAction *chooserAction() const;
    [[nodiscard]] QList<QAction *> applications() const;
    [[nodiscard]] QString menuTitle() const;

Q_SIGNALS:
    void refreshed();

private:
    void addFileActions(const QUrl &url, DesktopIntegration *desktop);

    [[nodiscard]] QQmlListProperty<QAction> qmlActions();
    [[nodiscard]] QQmlListProperty<QAction> qmlApplications();

    QList<QAction *> m_actions;
    QList<QAction *> m_applications;
    QAction *m_chooser{nullptr};
    QString m_menuTitle;
};
}
