// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kwi

TerminalDropArea {
    id: root

    required property WindowManager windowManager
    required property TabModel tabModel
    required property TerminalSession session
    readonly property int edge: edgeAt(drag.x, drag.y)

    objectName: "paneDropArea"

    function edgeAt(x: real, y: real): int {
        const horizontal = x / width;
        const vertical = y / height;

        if (Math.min(horizontal, 1 - horizontal) <= Math.min(vertical, 1 - vertical))
            return horizontal < 0.5 ? Qt.LeftEdge : Qt.RightEdge;

        return vertical < 0.5 ? Qt.TopEdge : Qt.BottomEdge;
    }

    onEntered: event => {
        event.accepted = false;

        if ((event.supportedActions & Qt.MoveAction) !== 0 && windowManager && windowManager.acceptsPaneDrop(dragToken(event), tabModel, session))
            event.accept(Qt.MoveAction);
    }

    onDropped: event => {
        event.accepted = false;

        if (windowManager && windowManager.dropPane(dragToken(event), tabModel, session, edgeAt(event.x, event.y)))
            event.accept(Qt.MoveAction);
    }

    Rectangle {
        objectName: "paneDropPreview"
        visible: root.containsDrag
        x: root.edge === Qt.RightEdge ? parent.width / 2 : 0
        y: root.edge === Qt.BottomEdge ? parent.height / 2 : 0
        width: root.edge === Qt.LeftEdge || root.edge === Qt.RightEdge ? parent.width / 2 : parent.width
        height: root.edge === Qt.TopEdge || root.edge === Qt.BottomEdge ? parent.height / 2 : parent.height
        color: Qt.alpha(Kirigami.Theme.highlightColor, 0.25)
        border.color: Kirigami.Theme.highlightColor
        border.width: 1
        Accessible.ignored: true
    }
}
