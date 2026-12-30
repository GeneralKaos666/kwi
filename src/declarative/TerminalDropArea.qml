// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

import QtQuick

DropArea {
    keys: ["application/x-kwi-terminal-pane", "application/x-kwi-terminal-tab"]

    function dragToken(event: DragEvent): string {
        for (const key of keys) {
            if (event.formats.includes(key))
                return event.getDataAsString(key);
        }

        return "";
    }
}
