// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kirigami.dialogs as KirigamiDialogs
import org.kde.kirigami.delegates as KirigamiDelegates
import org.kde.kwi
import org.kde.kwi.terminal as TerminalComponents

KirigamiDialogs.SearchDialog {
    id: root

    required property TabModel sessionModel
    required property TerminalComponents.TerminalView terminal

    property bool choosingLinks: false
    property var entries: []

    signal linkActivated(url link)

    objectName: "chooserDialog"

    function showLinks(): void {
        choosingLinks = true;
        entries = terminal.links();
        open();
    }

    function showTabs(): void {
        choosingLinks = false;
        entries = sessionModel.entries();
        open();
    }

    function choose(entry: var): void {
        close();

        if (choosingLinks)
            linkActivated(entry.url);
        else
            sessionModel.currentIndex = sessionModel.indexOfTab(entry.tab);
    }

    parent: Controls.Overlay.overlay
    height: Math.min(Kirigami.Units.gridUnit * 20, parent.height - topMargin - bottomMargin)
    model: {
        const query = text.toLocaleLowerCase();
        return entries.filter(entry => (entry.label + (choosingLinks ? " " + entry.url : "")).toLocaleLowerCase().includes(query));
    }
    searchFieldPlaceholderText: choosingLinks ? KI18n.i18nc("@info:placeholder", "Filter links…") : KI18n.i18nc("@info:placeholder", "Filter tabs…")
    emptyText: {
        if (!choosingLinks)
            return KI18n.i18nc("@info", "No matching tabs.");

        return entries.length === 0 ? KI18n.i18nc("@info", "No links in the visible terminal output.") : KI18n.i18nc("@info", "No matching links.");
    }

    footer: Controls.DialogButtonBox {
        visible: root.choosingLinks

        Controls.Button {
            objectName: "copyLinkButton"
            Controls.DialogButtonBox.buttonRole: Controls.DialogButtonBox.ActionRole
            enabled: root.currentItem !== null
            text: KI18n.i18nc("@action:button", "Copy Link")
            icon.name: "edit-copy"

            onClicked: {
                root.terminal.copyLink((root.currentItem as ChooserDelegate).modelData.url);
                root.close();
            }
        }
    }

    component ChooserDelegate: Controls.ItemDelegate {
        id: chooserDelegate

        required property int index
        required property var modelData

        width: ListView.view.width
        text: modelData.label
        Accessible.description: entryTitle.subtitle
        highlighted: ListView.isCurrentItem

        contentItem: KirigamiDelegates.TitleSubtitle {
            id: entryTitle

            title: chooserDelegate.text
            subtitle: root.choosingLinks ? (chooserDelegate.modelData.url?.toString() ?? "") : (chooserDelegate.modelData.tab?.statusSummary ?? "")
            selected: chooserDelegate.highlighted || chooserDelegate.down
            font: chooserDelegate.font
            subtitleFont: chooserDelegate.font
            textFormat: Text.PlainText
        }

        onClicked: root.choose(modelData)
    }

    delegate: ChooserDelegate {}

    onAccepted: {
        if (currentItem)
            choose((currentItem as ChooserDelegate).modelData);
    }
}
