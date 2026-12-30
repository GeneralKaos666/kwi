// SPDX-FileCopyrightText: 2021 Felipe Kinoshita <kinofhek@gmail.com>
// SPDX-FileCopyrightText: 2023 Michael Lang <criticaltemp@protonmail.com>
// SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
// SPDX-FileCopyrightText: 2026 Kwi contributors
// SPDX-License-Identifier: LGPL-2.0-or-later

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.kwi
import org.kde.kwi.terminal as Terminal

T.ProgressBar {
    id: root

    required property TerminalSession session
    readonly property int progressState: session?.displayProgressState ?? Terminal.Session.None
    readonly property int percent: session?.displayProgressPercent ?? -1
    readonly property bool hasProgress: session && !session.finished && progressState !== Terminal.Session.None
    readonly property string description: session?.statusDescription ?? ""

    implicitHeight: Kirigami.Units.smallSpacing
    visible: hasProgress
    from: 0
    to: 100
    value: Math.max(0, percent)
    indeterminate: hasProgress && (progressState === Terminal.Session.Indeterminate || (percent < 0 && progressState !== Terminal.Session.Paused))
    Accessible.description: description
    palette.highlight: progressState === Terminal.Session.Error ? Kirigami.Theme.negativeTextColor : progressState === Terminal.Session.Paused ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.highlightColor

    background: Rectangle {
        color: root.palette.highlight
        opacity: 0.3
    }

    contentItem: Item {
        id: progressContent

        clip: root.indeterminate
        scale: root.mirrored ? -1 : 1

        Rectangle {
            property real phase: 0

            x: root.indeterminate ? (progressContent.width + width) * phase - width : 0
            width: progressContent.width * (root.indeterminate ? 0.25 : root.position)
            height: progressContent.height
            color: root.palette.highlight

            NumberAnimation on phase {
                from: 0
                to: 1
                duration: 1200
                loops: Animation.Infinite
                running: root.visible && root.indeterminate
            }
        }
    }
}
