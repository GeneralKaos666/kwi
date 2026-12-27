// SPDX-FileCopyrightText: 2026 Kwi contributors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kwi

RowLayout {
    id: root

    required property TabModel sessions
    property WindowManager dragController: null
    property int position: Controls.TabBar.Header
    property real outerPadding: 0
    property bool showStatusIcons: true
    readonly property int count: tabBar.count
    readonly property int currentIndex: sessions.currentIndex
    readonly property ListView view: tabBar.contentItem as ListView
    readonly property bool overflowing: count * Kirigami.Units.gridUnit * 4 > width

    // Clip the selected tab's frame opening to the scrolled viewport.
    readonly property real viewportLeft: tabBar.x + view.x
    readonly property real currentTabX: {
        const current = tabBar.currentItem;

        if (!current)
            return 0;

        return tabDrag.local && tabDrag.button === current ? tabDrag.tabX : current.x - view.contentX;
    }
    readonly property real selectedTabLeft: viewportLeft + Math.max(0, Math.min(view.width, currentTabX))
    readonly property real selectedTabRight: viewportLeft + Math.max(0, Math.min(view.width, currentTabX + (tabBar.currentItem ? tabBar.currentItem.width : 0)))

    // originX remains the content's left edge in right-to-left layouts.
    readonly property real occupiedLeft: view.originX - view.contentX
    readonly property real occupiedRight: occupiedLeft + view.contentWidth

    signal activated(int index)
    signal contextRequested(TerminalTab tab)
    signal renameRequested(int index)
    signal newTabRequested

    objectName: "terminalTabs"
    spacing: 0

    // The drag must survive removal of its source tab delegate.
    TabDrag {
        id: tabDrag

        windowManager: root.dragController
        sessions: root.sessions
        viewport: root.view
    }

    Shortcut {
        sequence: "Escape"
        enabled: tabDrag.local
        onActivated: tabDrag.finish(Qt.IgnoreAction)
    }

    function scrollTabs(distance: real): void {
        view.contentX = Math.max(view.originX, Math.min(view.originX + Math.max(0, view.contentWidth - view.width), view.contentX + distance));
    }

    Controls.ToolButton {
        objectName: "previousTabsButton"
        Kirigami.MnemonicData.enabled: false
        visible: root.overflowing
        enabled: !root.view.atXBeginning
        icon.name: "arrow-left"
        text: KI18n.i18nc("@action:button", "Scroll Tabs Left")
        display: Controls.AbstractButton.IconOnly

        onClicked: root.scrollTabs(-root.view.width / 2)

        Controls.ToolTip.text: text
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    Controls.TabBar {
        id: tabBar

        objectName: "terminalTabBar"
        // The enclosing toolbar owns the surface behind tabs and buttons.
        background: null
        Layout.fillWidth: true
        Layout.fillHeight: true
        // Keep the outer inset from being rounded to a whole logical pixel.
        Layout.preferredHeight: Math.ceil(implicitHeight - root.outerPadding) + root.outerPadding
        Layout.topMargin: position === Controls.TabBar.Footer ? -root.outerPadding : 0
        Layout.bottomMargin: position === Controls.TabBar.Header ? -root.outerPadding : 0
        clip: true
        position: root.position
        currentIndex: root.sessions.currentIndex
        contentItem.objectName: "terminalTabList"

        Binding {
            root.view.snapMode: ListView.NoSnap
        }

        // Guard the desktop style's height calculation while the Repeater is empty.
        contentItem.implicitHeight: tabBar.count > 0 && tabBar.itemAt(0) ? tabBar.itemAt(0).implicitHeight : 0

        // Fill the toolbar height without making implicitHeight depend on actual height.
        implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset, contentItem.implicitHeight + topPadding + bottomPadding)
        contentHeight: availableHeight

        // Use Qt's clip rounding for the outer margin.
        Item {
            parent: tabBar
            width: parent.width
            height: root.outerPadding
            y: root.position === Controls.TabBar.Header ? 0 : parent.height - height
            z: 2
            clip: true

            Rectangle {
                y: -parent.y
                width: tabBar.width
                height: tabBar.height
                color: root.Kirigami.Theme.backgroundColor
            }
        }

        readonly property real tabWidth: Math.max(Kirigami.Units.gridUnit * 4, Math.min(Kirigami.Units.gridUnit * 14, width / Math.max(1, count)))

        function revealCurrent(): void {
            setCurrentIndex(root.sessions.currentIndex);

            if (currentIndex >= 0)
                root.view.positionViewAtIndex(currentIndex, ListView.Contain);
        }

        function navigateTo(index: int): void {
            root.activated(index);
            const button = itemAt(index);

            if (button)
                button.forceActiveFocus(Qt.TabFocusReason);
        }

        // Ignore intermediate container indexes during model changes.
        onCurrentIndexChanged: Qt.callLater(revealCurrent)
        onCountChanged: Qt.callLater(revealCurrent)
        onWidthChanged: Qt.callLater(revealCurrent)

        Connections {
            target: root.sessions

            function onCurrentIndexChanged(): void {
                tabBar.revealCurrent();
            }
        }

        function navigateKey(key: int): bool {
            switch (key) {
            case Qt.Key_Left:
                navigateTo(Math.max(0, root.currentIndex - 1));
                break;
            case Qt.Key_Right:
                navigateTo(Math.min(root.count - 1, root.currentIndex + 1));
                break;
            case Qt.Key_Home:
                navigateTo(0);
                break;
            case Qt.Key_End:
                navigateTo(root.count - 1);
                break;
            default:
                return false;
            }

            return true;
        }

        Keys.onPressed: event => event.accepted = navigateKey(event.key)

        Repeater {
            model: root.sessions

            delegate: TerminalTabButton {
                id: tabButton

                width: tabBar.tabWidth
                height: tabBar.availableHeight
                outerPadding: root.outerPadding
                // Keep the native background height exact at fractional scales.
                topInset: root.position === Controls.TabBar.Header ? height - root.height : 0
                bottomInset: root.position === Controls.TabBar.Footer ? root.outerPadding : 0
                showStatusIcons: root.showStatusIcons
                checked: index === root.sessions.currentIndex
                draggable: root.dragController !== null
                dragging: tabDrag.Drag.active && tabDrag.button === tabButton
                readonly property bool moving: tabDrag.local && tabDrag.button === tabButton
                z: moving ? 1 : 0

                transform: Translate {
                    x: tabButton.moving ? tabDrag.tabX - tabButton.x + root.view.contentX : 0
                }

                // Carry the toolbar surface behind the moving tab's styled background.
                Rectangle {
                    anchors.fill: parent
                    z: -2
                    visible: tabButton.moving
                    color: Kirigami.Theme.backgroundColor
                }

                DropArea {
                    id: contentDrop

                    anchors.fill: parent

                    onEntered: event => {
                        event.accepted = false;

                        if ((event.supportedActions & Qt.CopyAction) !== 0
                            && !event.formats.includes("application/x-kwi-terminal-tab")
                            && !event.formats.includes("application/x-kwi-terminal-pane")
                            && (event.hasText || event.hasUrls || event.formats.includes("application/vnd.portal.filetransfer"))) {
                            event.accept(Qt.CopyAction);
                        }
                    }

                    onDropped: event => event.accepted = false

                    Timer {
                        interval: 800 // Matches Dolphin.
                        running: contentDrop.containsDrag && contentDrop.enabled && !tabButton.checked

                        onTriggered: root.activated(tabButton.index)
                    }
                }

                onClicked: root.activated(index)
                onCloseRequested: root.sessions.closeTab(index)
                onContextRequested: root.contextRequested(tab)
                onRenameRequested: root.renameRequested(index)
                onDragRequested: (hotSpot, scenePosition) => tabDrag.start(tabButton, hotSpot, scenePosition)
                onDragMoved: scenePosition => tabDrag.move(scenePosition)
                onDragReleased: accepted => tabDrag.release(tabButton, accepted, tabDrop.insertionIndex)
                onNavigationRequested: key => tabBar.navigateKey(key)
            }
        }

        MouseArea {
            parent: root.view
            anchors.fill: parent
            z: 1
            acceptedButtons: Qt.NoButton

            property point accumulatedAngleDelta

            onWheel: event => {
                accumulatedAngleDelta = Qt.point(accumulatedAngleDelta.x + event.angleDelta.x, accumulatedAngleDelta.y + event.angleDelta.y);
                const direction = accumulatedAngleDelta.x >= 120 || accumulatedAngleDelta.y >= 120 ? -1
                    : accumulatedAngleDelta.x <= -120 || accumulatedAngleDelta.y <= -120 ? 1 : 0;

                if (direction !== 0) {
                    accumulatedAngleDelta = Qt.point(0, 0);
                    const index = Math.max(0, Math.min(root.count - 1, root.currentIndex + direction));

                    if (index !== root.currentIndex)
                        root.activated(index);
                }
            }
        }

        Item {
            parent: root.view
            width: Math.max(0, Math.min(root.view.width, root.occupiedLeft))
            height: root.view.height

            TapHandler {
                onDoubleTapped: root.newTabRequested()
            }
        }

        DropArea {
            id: tabDrop

            objectName: "terminalTabDropArea"

            // An explicit parent keeps this overlay out of the TabBar's content model.
            parent: root.view
            anchors.fill: parent
            z: 2
            keys: ["application/x-kwi-terminal-tab", "application/x-kwi-terminal-pane"]

            readonly property real pointerX: tabDrag.local ? tabDrag.pointerPosition.x : drag.x
            readonly property bool reordering: containsDrag || tabDrag.local
            readonly property int insertionIndex: insertionAt(pointerX)
            readonly property TerminalTab hoveredTab: {
                if (!containsDrag)
                    return null;

                const x = drag.x + root.view.contentX;

                for (let index = 0; index < root.count; ++index) {
                    const button = tabBar.itemAt(index) as TerminalTabButton;

                    if (button && x >= button.x && x < button.x + button.width)
                        return button.tab;
                }

                return null;
            }

            onHoveredTabChanged: {
                transferHoverTimer.stop();

                if (hoveredTab && hoveredTab !== root.sessions.currentTab)
                    transferHoverTimer.start();
            }

            function insertionAt(position: real): int {
                for (let index = 0; index < root.count; ++index) {
                    const tab = tabBar.itemAt(index);
                    const midpoint = tab.x + tab.width / 2 - root.view.contentX;

                    if (tabBar.mirrored ? position > midpoint : position < midpoint)
                        return index;
                }

                return root.count;
            }

            readonly property real insertionX: {
                const tab = tabBar.itemAt(Math.min(insertionIndex, root.count - 1));

                if (!tab)
                    return 0;

                const trailing = insertionIndex === root.count;

                return tab.x - root.view.contentX + ((trailing !== tabBar.mirrored) ? tab.width : 0);
            }

            readonly property int scrollDirection: !reordering || !root.overflowing ? 0 : pointerX < Kirigami.Units.gridUnit ? -1 : pointerX > width - Kirigami.Units.gridUnit ? 1 : 0

            onEntered: event => {
                const token = event.getDataAsString(event.formats.includes("application/x-kwi-terminal-pane") ? "application/x-kwi-terminal-pane" : "application/x-kwi-terminal-tab");
                event.accepted = root.dragController !== null && root.dragController.acceptsDrag(token);
            }

            onDropped: event => {
                event.accepted = false;

                const token = event.getDataAsString(event.formats.includes("application/x-kwi-terminal-pane") ? "application/x-kwi-terminal-pane" : "application/x-kwi-terminal-tab");

                if (root.dragController !== null && root.dragController.dropTab(token, root.sessions, insertionAt(event.x)))
                    event.accept(Qt.MoveAction);
            }

            Rectangle {
                objectName: "terminalTabDropIndicator"
                visible: tabDrop.reordering
                x: Math.max(0, Math.min(tabDrop.width - width, tabDrop.insertionX - width / 2))
                y: Kirigami.Units.smallSpacing
                width: Kirigami.Units.smallSpacing / 2
                height: Math.max(0, parent.height - 2 * y)
                color: Kirigami.Theme.highlightColor
            }

            Timer {
                id: transferHoverTimer

                interval: 800 // Matches the file/text tab hover delay above.

                onTriggered: {
                    const index = root.sessions.indexOfTab(tabDrop.hoveredTab);

                    if (index >= 0)
                        root.activated(index);
                }
            }

            Timer {
                interval: 60
                repeat: true
                running: tabDrop.scrollDirection !== 0

                onTriggered: root.scrollTabs(tabDrop.scrollDirection * Kirigami.Units.gridUnit)
            }
        }

        Item {
            parent: root.view
            x: Math.max(0, Math.min(root.view.width, root.occupiedRight))
            width: root.view.width - x
            height: root.view.height

            TapHandler {
                onDoubleTapped: root.newTabRequested()
            }
        }
    }

    Controls.ToolButton {
        objectName: "nextTabsButton"
        Kirigami.MnemonicData.enabled: false
        visible: root.overflowing
        enabled: !root.view.atXEnd
        icon.name: "arrow-right"
        text: KI18n.i18nc("@action:button", "Scroll Tabs Right")
        display: Controls.AbstractButton.IconOnly

        onClicked: root.scrollTabs(root.view.width / 2)

        Controls.ToolTip.text: text
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    }
}
