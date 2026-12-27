// SPDX-FileCopyrightText: 2026 Kwi contributors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

import QtQuick
import org.kde.kwi

Item {
    id: root

    required property WindowManager windowManager
    required property TabModel tabModel
    required property Item viewport
    property string token
    property TerminalTabButton button: null
    property var preview: null
    property point hotSpot
    property point pointerPosition
    property bool exporting: false
    readonly property bool local: button !== null && !exporting
    readonly property real tabX: button ? Math.max(0, Math.min(viewport.width - button.width, pointerPosition.x - hotSpot.x)) : 0

    objectName: "terminalTabDrag"
    visible: false

    Drag.source: root
    Drag.dragType: Drag.Automatic
    Drag.supportedActions: Qt.MoveAction
    Drag.proposedAction: Qt.MoveAction
    Drag.mimeData: ({ "application/x-kwi-terminal-tab": token })
    Drag.onDragFinished: action => finish(action)

    onEnabledChanged: {
        if (!enabled && local)
            finish(Qt.IgnoreAction);
    }

    onButtonChanged: {
        if (!button && token.length > 0 && !exporting)
            finish(Qt.IgnoreAction);
    }

    function finish(action: int): void {
        windowManager.finishDrag(token, action);
        token = "";
        button = null;
        exporting = false;
        root.Drag.imageSource = "";
        preview = null;
    }

    function start(button: TerminalTabButton, hotSpot: point, scenePosition: point): void {
        const token = windowManager.beginTabDrag(tabModel, button.tab);

        if (token.length === 0)
            return;

        root.token = token;
        root.hotSpot = hotSpot;
        root.button = button;
        move(scenePosition);
    }

    function release(button: TerminalTabButton, accepted: bool, insertionIndex: int): void {
        if (root.button !== button || !local)
            return;

        const dropped = accepted && windowManager.dropTab(token, tabModel, insertionIndex);
        finish(dropped ? Qt.MoveAction : Qt.IgnoreAction);
    }

    function move(scenePosition: point): void {
        if (!local)
            return;

        pointerPosition = viewport.mapFromItem(null, scenePosition);
        const centerX = pointerPosition.x - hotSpot.x + button.width / 2;
        const centerY = pointerPosition.y - hotSpot.y + button.height / 2;
        const margin = 2 * button.height;

        if (centerX >= 0 && centerX <= viewport.width && centerY >= -margin && centerY <= viewport.height + margin)
            return;

        exporting = true;
        const started = button.grabToImage(result => {
            if (!root.button || !root.button.dragGestureActive || !root.enabled) {
                root.finish(Qt.IgnoreAction);
                return;
            }

            root.preview = result;
            root.Drag.imageSource = result.url;
            root.Drag.hotSpot = root.hotSpot;
            root.Drag.active = true;
        });

        if (!started)
            finish(Qt.IgnoreAction);
    }
}
