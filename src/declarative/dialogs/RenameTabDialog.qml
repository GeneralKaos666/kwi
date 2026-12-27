// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kwi

Kirigami.PromptDialog {
    id: root

    required property TabModel sessionModel
    property TerminalTab targetTab: null

    objectName: "renameDialog"

    parent: Controls.Overlay.overlay
    preferredWidth: Kirigami.Units.gridUnit * 26
    closePolicy: Controls.Popup.CloseOnEscape
    title: KI18n.i18nc("@title:window", "Rename Tab")

    footer: PromptDialogFooter {
        onRejected: root.reject()

        action: Kirigami.Action {
            text: KI18n.i18nc("@action:button", "Rename")
            icon.name: "edit-rename"

            onTriggered: root.accept()
        }
    }

    ColumnLayout {
        Layout.fillWidth: true

        Controls.TextField {
            id: renameField

            objectName: "renameField"
            Layout.fillWidth: true
            maximumLength: 128
            placeholderText: KI18n.i18nc("@info:placeholder", "Automatic title")
            Accessible.name: KI18n.i18nc("@label:textbox", "Tab title")

            onAccepted: root.accept()
        }

        Controls.Label {
            Layout.fillWidth: true
            text: KI18n.i18nc("@info", "Leave empty to use the automatic title.")
            wrapMode: Text.WordWrap
        }
    }

    onAboutToShow: renameField.text = targetTab ? targetTab.customTitle : ""
    onOpened: {
        renameField.forceActiveFocus();
        renameField.selectAll();
    }

    onAccepted: {
        if (root.sessionModel.indexOfTab(targetTab) >= 0)
            targetTab.customTitle = renameField.text;
    }

    onClosed: targetTab = null
}
