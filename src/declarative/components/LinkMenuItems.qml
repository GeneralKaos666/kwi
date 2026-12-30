// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

pragma ComponentBehavior: Bound

import QtQml
import QtQml.Models
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

Instantiator {
    id: root

    required property Controls.Menu menu

    delegate: Controls.MenuItem {
        id: item

        required property QtObject modelData

        action: Kirigami.Action { fromQAction: item.modelData }
    }

    onObjectAdded: (index, object) => root.menu.insertItem(index, object)
    onObjectRemoved: (index, object) => root.menu.removeItem(object)
}
