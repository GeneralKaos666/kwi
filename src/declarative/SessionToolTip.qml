// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import org.kde.kwi

Controls.ToolTip {
    id: root

    required property string title
    required property string description

    delay: Kirigami.Units.toolTipDelay
    text: TextFormatting.sessionToolTip(title, description)
    implicitWidth: Math.min(Math.ceil(implicitContentWidth) + leftPadding + rightPadding, Kirigami.Units.gridUnit * 20)

    // The desktop style treats ampersands in tooltips as mnemonics.
    contentItem: Controls.Label {
        text: root.text
        font: root.font
        Kirigami.Theme.colorSet: Kirigami.Theme.Tooltip
        Kirigami.Theme.inherit: false
        color: Kirigami.Theme.textColor
        wrapMode: Text.Wrap
    }
}
