// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kwi

Kirigami.PromptDialog {
    id: root

    required property AppSettings appSettings
    required property TabModel sessionModel
    property double requestId: 0
    property int scope: TabModel.Session
    property string sessionTitle
    property bool doNotAskAgain: false

    objectName: "closeConfirmation"

    function prompt(request: double, closeScope: int, name: string): void {
        requestId = request;
        scope = closeScope;
        sessionTitle = name;
        open();
    }

    function cancel(request: double): void {
        if (requestId === request) {
            requestId = 0;
            close();
        }
    }

    parent: Controls.Overlay.overlay
    preferredWidth: Kirigami.Units.gridUnit * 28
    maximumWidth: Math.min(preferredWidth, absoluteMaximumWidth)
    closePolicy: Controls.Popup.CloseOnEscape
    dialogType: Kirigami.PromptDialog.Warning
    title: switch (root.scope) {
    case TabModel.Application:
        return KI18n.i18nc("@title:window", "Quit Kwi?");
    case TabModel.Window:
        return KI18n.i18nc("@title:window", "Close All Terminals?");
    case TabModel.Tab:
        return KI18n.i18nc("@title:window", "Close Tab?");
    default:
        return KI18n.i18nc("@title:window", "Close Pane?");
    }

    footer: PromptDialogFooter {
        id: closeDialogFooter

        actionRole: Controls.DialogButtonBox.DestructiveRole
        onRejected: root.reject()

        action: Kirigami.Action {
            text: switch (root.scope) {
            case TabModel.Application:
                return KI18n.i18nc("@action:button", "Quit Kwi");
            case TabModel.Window:
                return KI18n.i18nc("@action:button", "Close All Terminals");
            case TabModel.Tab:
                return KI18n.i18nc("@action:button", "Close Tab");
            default:
                return KI18n.i18nc("@action:button", "Close Pane");
            }
            icon.name: "window-close"

            onTriggered: root.accept()
        }

        leadingComponent: Controls.CheckBox {
            objectName: "closeDoNotAskAgain"
            text: KI18n.i18nc("@option:check", "Do not ask again")
            enabled: !root.appSettings.isConfirmCloseRunningImmutable
            checked: root.doNotAskAgain

            onToggled: root.doNotAskAgain = checked
        }
    }

    Controls.Label {
        id: closeMessage

        objectName: "closeConfirmationMessage"
        Layout.fillWidth: true
        text: switch (root.scope) {
        case TabModel.Application:
            return KI18n.i18nc("@info", "Quitting will stop commands in all windows.");
        case TabModel.Window:
            return KI18n.i18nc("@info", "Closing this window will stop its running commands.");
        case TabModel.Tab:
            return KI18n.i18nc("@info", "Closing “%1” will stop its running commands.", closeTitleMetrics.elidedText);
        default:
            return KI18n.i18nc("@info", "Closing “%1” will stop its running command.", closeTitleMetrics.elidedText);
        }
        textFormat: Text.PlainText
        wrapMode: Text.Wrap

        TextMetrics {
            id: closeTitleMetrics

            font: closeMessage.font
            text: root.sessionTitle
            elide: Text.ElideMiddle
            elideWidth: closeMessage.width
        }
    }

    onAboutToShow: doNotAskAgain = false
    onOpened: closeDialogFooter.focusCancel()
    onAccepted: {
        const acceptedRequest = requestId;
        requestId = 0;
        root.sessionModel.confirmClose(acceptedRequest, doNotAskAgain);
    }

    onRejected: {
        const rejectedRequest = requestId;
        requestId = 0;

        if (rejectedRequest) {
            root.sessionModel.cancelClose(rejectedRequest);
        }
    }
}
