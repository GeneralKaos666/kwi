// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#pragma once

#include "settings/LaunchSettings.h"
#include "settings/TerminalPresets.h"

#include <QString>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>
#include <Session.h>
#include <SessionTitleFormatter.h>
#include <Terminal.h>
#include <optional>

Q_MOC_INCLUDE("settings/TerminalSettings.h")

namespace Kwi
{
class TerminalSettings;

class TerminalSession final : public Session
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Sessions are owned by their session model.")
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(QString iconName READ iconName NOTIFY iconNameChanged)
    Q_PROPERTY(Kwi::Session::ProgressState displayProgressState READ displayProgressState NOTIFY statusChanged)
    Q_PROPERTY(int displayProgressPercent READ displayProgressPercent NOTIFY statusChanged)
    Q_PROPERTY(QString statusDescription READ statusDescription NOTIFY statusChanged)
    Q_PROPERTY(Kwi::TerminalSettings *settings READ settings CONSTANT)
    Q_PROPERTY(QString currentPresetName READ currentPresetName WRITE setCurrentPreset NOTIFY currentPresetChanged)
    Q_PROPERTY(QString customTitle READ customTitle WRITE setCustomTitle NOTIFY titleChanged)
    Q_PROPERTY(bool attention READ attention WRITE setAttention NOTIFY attentionChanged)
    Q_PROPERTY(bool hasUnreadOutput READ hasUnreadOutput NOTIFY unreadOutputChanged)

public:
    enum class StatusPriority {
        Idle,
        Working,
        Progress,
        Done,
        Error,
        Blocked
    };

    explicit TerminalSession(TerminalSettings *settings, TerminalPresets *presets, QObject *parent = nullptr);

    [[nodiscard]] QUuid id() const;
    [[nodiscard]] TerminalSettings *settings() const;
    [[nodiscard]] QString currentPresetName() const;
    [[nodiscard]] QString presetPath() const;
    [[nodiscard]] LaunchSettings launchSettings() const;
    bool setCurrentPreset(const QString &name);
    [[nodiscard]] QString title() const;
    void setInitialTitle(const QString &initialTitle);
    [[nodiscard]] QString iconName() const;
    [[nodiscard]] QString iconNameForStatus(const TerminalSession &source) const;
    [[nodiscard]] ProgressState displayProgressState() const;
    [[nodiscard]] int displayProgressPercent() const;
    [[nodiscard]] StatusPriority statusPriority() const;
    [[nodiscard]] QString statusSummary() const;
    [[nodiscard]] QString statusDescription() const;
    [[nodiscard]] QString customTitle() const;
    void setCustomTitle(const QString &newTitle);
    [[nodiscard]] bool attention() const;
    void setAttention(bool newAttention);
    [[nodiscard]] bool hasUnreadOutput() const;
    void setUnreadOutput(bool unread);
    [[nodiscard]] bool holdOpen() const;
    void setHoldOpen(bool hold);

Q_SIGNALS:
    void titleChanged();
    void iconNameChanged();
    void statusChanged();
    void attentionChanged();
    void unreadOutputChanged();
    void currentPresetChanged();

private:
    void refreshPreset();
    void updatePreset(TerminalPreset preset);
    void updateTitleFormat();
    void finishPendingTitle();

    const QUuid m_id{QUuid::createUuid()};
    TerminalSettings *m_settings;
    TerminalPresets *m_presets;
    TerminalPreset m_preset{};
    SessionTitleFormatter m_titleFormatter;
    GhosttyQt::ProgramStatus m_status;
    QString m_customTitle;
    std::optional<QString> m_pendingTitle;
    bool m_attention{false};
    bool m_unreadOutput{false};
    bool m_holdOpen{false};
};
}
