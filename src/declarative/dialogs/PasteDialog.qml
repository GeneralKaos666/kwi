// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kwi
import org.kde.kwi.terminal as TerminalComponents

Kirigami.PromptDialog {
    id: root

    required property AppSettings appSettings
    required property TerminalComponents.Session currentSession
    readonly property int previewLength: 2000
    property string pasteContent
    property TerminalComponents.Session targetSession: null
    property bool doNotAskAgain: false

    objectName: "pasteConfirmation"

    function prompt(session: TerminalComponents.Session, text: string): void {
        targetSession = session;
        pasteContent = text;
        open();
    }

    parent: Controls.Overlay.overlay
    preferredWidth: Kirigami.Units.gridUnit * 34
    contentBottomPadding: Kirigami.Units.smallSpacing
    closePolicy: Controls.Popup.CloseOnEscape
    dialogType: Kirigami.PromptDialog.Warning
    title: KI18n.i18nc("@title:window", "Paste Multiple Lines?")

    footer: PromptDialogFooter {
        id: pasteDialogFooter

        onRejected: root.reject()

        action: Kirigami.Action {
            text: KI18n.i18nc("@action:button", "Paste")
            icon.name: "edit-paste"

            onTriggered: root.accept()
        }

        leadingComponent: Controls.CheckBox {
            objectName: "pasteDoNotAskAgain"
            text: KI18n.i18nc("@option:check", "Do not ask again")
            enabled: !root.appSettings.isConfirmMultilinePasteImmutable
            checked: root.doNotAskAgain

            onToggled: root.doNotAskAgain = checked
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing

        Controls.Label {
            Layout.fillWidth: true
            text: KI18n.i18nc("@info", "Pasting this text may run commands.")
            wrapMode: Text.WordWrap
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 12, root.parent.height / 3)
            contentWidth: availableWidth
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

            Controls.TextArea {
                objectName: "pastePreview"
                text: TextFormatting.escapeBidiControls(root.pasteContent.slice(0, root.previewLength))
                textFormat: TextEdit.PlainText
                readOnly: true
                font.family: root.appSettings.fontFamily
                wrapMode: TextEdit.Wrap
                Accessible.name: KI18n.i18nc("@info:accessibility", "Paste preview")
            }
        }

        Controls.Label {
            Layout.fillWidth: true
            visible: root.pasteContent.length > root.previewLength
            text: KI18n.i18ncp("@info", "Showing the first character.", "Showing the first %1 characters.", root.previewLength)
            wrapMode: Text.WordWrap
        }
    }

    onAboutToShow: doNotAskAgain = false
    onOpened: pasteDialogFooter.focusCancel()
    onAccepted: {
        if (targetSession && targetSession === currentSession) {
            if (doNotAskAgain) {
                root.appSettings.confirmMultilinePaste = false;
                root.appSettings.save();
            }

            targetSession.pasteApprovedText(pasteContent);
        }

        pasteContent = "";
        targetSession = null;
    }

    onRejected: {
        pasteContent = "";
        targetSession = null;
    }
}
