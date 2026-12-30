// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "LinkActions.h"
#include "DesktopIntegration.h"

#include <KAuthorized>
#include <KFileItemActions>
#include <KIO/ApplicationLauncherJob>
#include <KIO/JobUiDelegateFactory>
#include <KJobWindows>
#include <KLocalizedString>
#include <KSandbox>
#include <KService>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QMimeDatabase>
#include <QtAlgorithms>
#include <utility>

namespace Kwi
{
QList<QAction *> LinkActions::actions() const
{
    return m_actions;
}

QAction *LinkActions::chooserAction() const
{
    return m_chooser;
}

QList<QAction *> LinkActions::applications() const
{
    return m_applications;
}

QString LinkActions::menuTitle() const
{
    return m_menuTitle;
}

QQmlListProperty<QAction> LinkActions::qmlActions()
{
    return {this, &m_actions};
}

QQmlListProperty<QAction> LinkActions::qmlApplications()
{
    return {this, &m_applications};
}

void LinkActions::refresh(const QUrl &url, DesktopIntegration *desktop)
{
    const auto oldActions = std::exchange(m_actions, {});
    const auto oldApplications = std::exchange(m_applications, {});
    auto *const oldChooser = std::exchange(m_chooser, nullptr);
    m_menuTitle.clear();

    if (DesktopIntegration::canOpenUrl(url)) {
        if (url.isLocalFile() && url.host().isEmpty() && url.path().startsWith(u'/')) {
            addFileActions(url, desktop);
        }

        if ((m_actions.isEmpty() && m_applications.isEmpty()) || KSandbox::isInside()) {
            auto *open = new QAction(QIcon::fromTheme(QStringLiteral("document-open")), i18nc("@action", "Open Link"), this);
            connect(open, &QAction::triggered, desktop, [desktop, url] {
                desktop->openUrl(url);
            });
            m_actions.prepend(open);
        }
    }

    Q_EMIT refreshed();

    // Let the menu release its delegates before deleting their actions.
    qDeleteAll(oldActions);
    qDeleteAll(oldApplications);
    delete oldChooser;
}

void LinkActions::addFileActions(const QUrl &url, DesktopIntegration *desktop)
{
    const QFileInfo file{url.toLocalFile()};

    if (!KAuthorized::authorizeAction(QStringLiteral("openwith")) || !file.isReadable() || (!file.isFile() && !file.isDir())) {
        return;
    }

    // Outside the shared home directory, the portal could open a file from
    // the Flatpak runtime instead of the host.
    if (KSandbox::isFlatpak()) {
        const QString path = file.canonicalFilePath();
        const QString home = QDir::homePath();

        if (path != home && !path.startsWith(home + u'/')) {
            return;
        }
    }

    const auto actionFor = [this, desktop, &url](const KService::Ptr &service, const QString &text) {
        auto *action = new QAction(QIcon::fromTheme(service ? service->icon() : QStringLiteral("system-run")), text, this);
        connect(action, &QAction::triggered, desktop, [desktop, url, service] {
            auto *job = new KIO::ApplicationLauncherJob(service);
            KJobWindows::setWindow(job, desktop->window());
            job->setUrls({url});
            job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr));
            job->start();
        });

        return action;
    };

    const auto offers = KSandbox::isInside() ? KService::List{} : KFileItemActions::associatedApplications({QMimeDatabase().mimeTypeForFile(file).name()});
    m_applications.reserve(offers.size());

    for (const auto &service : offers) {
        const QString name{service->name().replace(u'&', QStringLiteral("&&"))};

        if (!file.isDir() && m_actions.isEmpty()) {
            m_actions.append(actionFor(service, i18nc("@action:inmenu %1 is the application name", "Open with %1", name)));
        } else {
            m_applications.append(actionFor(service, name));
        }
    }

    if (m_applications.isEmpty()) {
        m_actions.append(actionFor({}, file.isDir() ? i18nc("@action:inmenu", "Open Folder With…") : i18nc("@action:inmenu", "Open With…")));
    } else {
        m_menuTitle = file.isDir() ? i18nc("@title:menu", "Open Folder With") : i18nc("@title:menu", "Open With");
        m_chooser = actionFor({}, i18nc("@action:inmenu", "Other Application…"));
    }
}
}
