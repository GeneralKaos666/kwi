// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "TerminalSession.h"
#include "settings/TerminalSettings.h"

#include <KLocalizedString>
#include <QChar>
#include <algorithm>
#include <utility>

namespace Kwi
{
namespace
{
using Report = GhosttyQt::ProgramStatus;
using Priority = TerminalSession::StatusPriority;

Priority priority(const Report &report)
{
    switch (report.state) {
    case Report::State::Blocked:
        return Priority::Blocked;
    case Report::State::Error:
        return Priority::Error;
    case Report::State::Done:
        return Priority::Done;
    case Report::State::Working:
        return Priority::Working;
    case Report::State::Idle:
        return Priority::Idle;
    }

    Q_UNREACHABLE();
}

QString statusText(QString text)
{
    text.removeIf([](QChar character) {
        return character.category() == QChar::Other_Format;
    });

    text = text.simplified();
    constexpr qsizetype limit{96};

    if (text.size() > limit) {
        text.truncate(text.at(limit).isLowSurrogate() ? limit - 1 : limit);
        text.append(u'…');
    }

    return text;
}
}

TerminalSession::TerminalSession(TerminalSettings *settings, TerminalPresets *presets, QObject *parent)
    : Session{parent}
    , m_settings{settings}
    , m_presets{presets}
{
    Q_ASSERT(settings && presets);
    refreshPreset();
    setScrollbackLines(settings->scrollbackLines());
    setSilenceSeconds(settings->silenceSeconds());

    connect(settings, &TerminalSettings::scrollbackLinesChanged, this, [this] {
        setScrollbackLines(m_settings->scrollbackLines());
    });
    connect(settings, &TerminalSettings::silenceSecondsChanged, this, [this] {
        setSilenceSeconds(m_settings->silenceSeconds());
    });
    connect(settings, &TerminalSettings::titleFormatChanged, this, &TerminalSession::updateTitleFormat);
    connect(settings, &TerminalSettings::remoteTitleFormatChanged, this, &TerminalSession::updateTitleFormat);
    connect(presets, &TerminalPresets::changed, this, &TerminalSession::refreshPreset);
    connect(this, &Session::sshInfoChanged, this, &TerminalSession::updateTitleFormat);
    connect(this, &Session::exitStatusChanged, this, &TerminalSession::iconNameChanged);
    connect(events(), &SessionEvents::statusChanged, this, [this] {
        const auto &records = programStatuses();
        const auto it = std::ranges::max_element(records.crbegin(), records.crend(), {}, priority);
        m_status = it == records.crend() ? Report{} : *it;

        Q_EMIT statusChanged();
    });
    connect(this, &TerminalSession::statusChanged, this, &TerminalSession::iconNameChanged);
    connect(this, &Session::readOnlyChanged, this, &TerminalSession::iconNameChanged);
    connect(this, &Session::monitoringChanged, this, &TerminalSession::iconNameChanged);
    connect(this, &TerminalSession::attentionChanged, this, &TerminalSession::iconNameChanged);
    connect(&m_titleFormatter, &SessionTitleFormatter::textChanged, this, [this] {
        if (m_customTitle.isEmpty() && (!m_pendingTitle || hasApplicationTitle())) {
            m_pendingTitle.reset();
            Q_EMIT titleChanged();
        }
    });
    connect(this, &Session::outputReceived, this, &TerminalSession::finishPendingTitle);
    connect(this, &Session::stateChanged, this, [this] {
        if (isFinished()) {
            finishPendingTitle();
        }
    });

    updateTitleFormat();
    m_titleFormatter.setSession(this);
}

QUuid TerminalSession::id() const
{
    return m_id;
}

TerminalSettings *TerminalSession::settings() const
{
    return m_settings;
}

QString TerminalSession::currentPresetName() const
{
    return m_preset.name;
}

QString TerminalSession::presetPath() const
{
    return m_preset.path;
}

LaunchSettings TerminalSession::launchSettings() const
{
    return m_preset.launch;
}

bool TerminalSession::setCurrentPreset(const QString &name)
{
    auto preset = m_presets->preset(name);

    if (!preset) {
        return false;
    }

    updatePreset(std::move(*preset));

    return true;
}

void TerminalSession::refreshPreset()
{
    auto preset = m_presets->presetById(m_preset.id);

    if (!preset) {
        preset = m_presets->preset(m_presets->defaultPresetName());
    }

    Q_ASSERT(preset);
    updatePreset(std::move(*preset));
}

void TerminalSession::updatePreset(TerminalPreset preset)
{
    const bool nameChanged{m_preset.name != preset.name};
    m_preset = std::move(preset);

    if (nameChanged) {
        Q_EMIT currentPresetChanged();
    }
}

QString TerminalSession::title() const
{
    return m_customTitle.isEmpty() ? m_pendingTitle.value_or(m_titleFormatter.text()) : m_customTitle;
}

void TerminalSession::setInitialTitle(const QString &initialTitle)
{
    if (state() != State::NotStarted || !m_customTitle.isEmpty() || hasApplicationTitle()) {
        return;
    }

    // Avoid flashing the launch title before the new shell supplies its own.
    m_pendingTitle = initialTitle;

    Q_EMIT titleChanged();
}

void TerminalSession::finishPendingTitle()
{
    if (m_pendingTitle) {
        m_pendingTitle.reset();
        Q_EMIT titleChanged();
    }
}

QString TerminalSession::iconName() const
{
    return iconNameForStatus(*this);
}

QString TerminalSession::iconNameForStatus(const TerminalSession &source) const
{
    if (m_attention) {
        return QStringLiteral("notifications");
    }

    if (source.m_status.state == Report::State::Blocked) {
        return QStringLiteral("dialog-question");
    }

    if (state() == State::Failed || source.m_status.state == Report::State::Error || source.progressState() == ProgressState::Error) {
        return QStringLiteral("dialog-error");
    }

    if (source.m_status.state == Report::State::Done) {
        return QStringLiteral("dialog-ok-apply");
    }

    if (source.progressState() == ProgressState::Paused) {
        return QStringLiteral("media-playback-pause");
    }

    if (isReadOnly()) {
        return QStringLiteral("object-locked");
    }

    if (monitorActivity() || monitorSilence()) {
        return QStringLiteral("notifications-symbolic");
    }

    if (source.m_status.state == Report::State::Working && source.displayProgressState() == ProgressState::None) {
        return QStringLiteral("process-working-symbolic");
    }

    return isFinished() ? QStringLiteral("dialog-ok-apply") : QString{};
}

TerminalSession::StatusPriority TerminalSession::statusPriority() const
{
    const auto reported = priority(m_status);
    const auto progress = displayProgressState();

    if (progress == ProgressState::None) {
        return reported;
    }

    if (progress == ProgressState::Error) {
        return std::max(reported, Priority::Error);
    }

    const bool determinate = progress != ProgressState::Indeterminate && displayProgressPercent() >= 0;

    return std::max(reported, determinate ? Priority::Progress : Priority::Working);
}

Session::ProgressState TerminalSession::displayProgressState() const
{
    if (progressState() != ProgressState::None || m_status.percent < 0) {
        return progressState();
    }

    return m_status.state == Report::State::Blocked ? ProgressState::Paused : ProgressState::Normal;
}

int TerminalSession::displayProgressPercent() const
{
    return progressState() == ProgressState::None ? m_status.percent : progressPercent();
}

QString TerminalSession::statusSummary() const
{
    switch (m_status.state) {
    case Report::State::Blocked:
        switch (m_status.kind) {
        case Report::Kind::Permission:
            return i18nc("@info:status", "Waiting for approval");
        case Report::Kind::Question:
            return i18nc("@info:status", "Waiting for an answer");
        case Report::Kind::Auth:
            return i18nc("@info:status", "Authentication required");
        case Report::Kind::None:
            return i18nc("@info:status", "Waiting for input");
        }
        Q_UNREACHABLE();
    case Report::State::Done:
        return i18nc("@info:status", "Finished");
    case Report::State::Error:
        return i18nc("@info:status", "Failed");
    case Report::State::Working:
    case Report::State::Idle:
        break;
    }

    const int percent{displayProgressPercent()};

    switch (displayProgressState()) {
    case ProgressState::Normal:
        return percent >= 0 ? i18nc("@info:tooltip", "Progress: %1%", percent) : i18nc("@info:tooltip", "In progress");
    case ProgressState::Error:
        return percent >= 0 ? i18nc("@info:tooltip", "Error: %1%", percent) : i18nc("@info:tooltip", "Error");
    case ProgressState::Indeterminate:
        return i18nc("@info:tooltip", "In progress");
    case ProgressState::Paused:
        return percent >= 0 ? i18nc("@info:tooltip", "Paused: %1%", percent) : i18nc("@info:tooltip", "Paused");
    case ProgressState::None:
        return m_status.state == Report::State::Working ? i18nc("@info:tooltip", "In progress") : QString{};
    }

    Q_UNREACHABLE();
}

QString TerminalSession::statusDescription() const
{
    QString description{statusSummary()};

    if (m_status.state == Report::State::Blocked && displayProgressPercent() >= 0) {
        description = i18nc("@info:tooltip %1 is the program status and %2 the percentage", "%1 (%2%)", description, displayProgressPercent());
    }

    if (m_status.state == Report::State::Idle) {
        return description;
    }

    const QString task{m_status.id.isEmpty() ? QString{} : statusText(m_status.title)};
    QString message{statusText(m_status.message)};

    if (!task.isEmpty()) {
        message = message.isEmpty() ? i18nc("@info:tooltip", "Task: %1", task)
                                    : i18nc("@info:tooltip %1 is the task name and %2 its message", "%1: %2", task, message);
    }

    if (!message.isEmpty()) {
        description += QLatin1Char('\n') + message;
    }

    return description;
}

void TerminalSession::updateTitleFormat()
{
    m_titleFormatter.setFormat(hasSshInfo() ? m_settings->remoteTitleFormat() : m_settings->titleFormat());
}

QString TerminalSession::customTitle() const
{
    return m_customTitle;
}

void TerminalSession::setCustomTitle(const QString &newTitle)
{
    QString cleaned{newTitle.simplified().left(128)};

    for (QChar &character : cleaned) {
        if (character.category() == QChar::Other_Control || character.isNonCharacter()) {
            character = QLatin1Char(' ');
        }
    }

    if (m_customTitle == cleaned) {
        return;
    }

    m_customTitle = cleaned;
    m_pendingTitle.reset();

    Q_EMIT titleChanged();
}

bool TerminalSession::attention() const
{
    return m_attention;
}

void TerminalSession::setAttention(bool newAttention)
{
    if (m_attention == newAttention) {
        return;
    }

    m_attention = newAttention;

    Q_EMIT attentionChanged();
}

bool TerminalSession::hasUnreadOutput() const
{
    return m_unreadOutput;
}

void TerminalSession::setUnreadOutput(bool unread)
{
    if (m_unreadOutput == unread) {
        return;
    }

    m_unreadOutput = unread;

    Q_EMIT unreadOutputChanged();
}

bool TerminalSession::holdOpen() const
{
    return m_holdOpen;
}

void TerminalSession::setHoldOpen(bool hold)
{
    m_holdOpen = hold;
}
}
