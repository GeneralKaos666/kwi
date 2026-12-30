// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

import QtQuick.Dialogs as Dialogs
import org.kde.ki18n
import org.kde.kwi

Dialogs.FileDialog {
    required property DesktopIntegration desktopIntegration
    property TerminalSession targetSession: null

    objectName: "saveOutputDialog"

    title: KI18n.i18nc("@title:window", "Save Terminal Output")
    fileMode: Dialogs.FileDialog.SaveFile
    defaultSuffix: "txt"
    nameFilters: [KI18n.i18nc("@item:inlistbox", "Text files (*.txt)"), KI18n.i18nc("@item:inlistbox", "All files (*)")]

    onAccepted: {
        desktopIntegration.saveOutput(selectedFile, targetSession);
        targetSession = null;
    }

    onRejected: targetSession = null
}
