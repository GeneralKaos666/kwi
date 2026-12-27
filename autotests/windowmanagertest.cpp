// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "WindowManager.h"
#include "DesktopIntegration.h"
#include "PaneNode.h"
#include "SettingsTestSupport.h"
#include "TabModel.h"
#include "TerminalSession.h"
#include "TerminalTab.h"
#include "TerminalView.h"
#include "settings/TerminalPaletteModel.h"
#include "settings/TerminalPresets.h"
#include "settings/TerminalSettings.h"

#include <KLocalizedString>
#include <KirigamiAppDefaults>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QLatin1StringView>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QString>
#include <QStringLiteral>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>
#include <QVariant>

using namespace Kwi;

namespace
{
TerminalView *view(WindowManager &manager, PaneNode *pane)
{
    auto *content = manager.paneContent(pane);
    auto *terminalPane = content ? content->property("terminalPane").value<QObject *>() : nullptr;

    return terminalPane ? terminalPane->property("terminal").value<TerminalView *>() : nullptr;
}

class Windows
{
public:
    Windows()
    {
        resetSettingsDefaults(settings);
        settings.setConfirmCloseRunning(false);
    }

    ~Windows()
    {
        const auto windows = QGuiApplication::topLevelWindows();

        for (auto *window : windows) {
            if (auto *model = manager.sessions(qobject_cast<QQuickWindow *>(window))) {
                model->closeAll(true);
            }
        }

        if (!QTest::qWaitFor(
                [this] {
                    return manager.count() == 0;
                },
                5000)) {
            QTest::qFail("Terminal windows did not finish closing.", __FILE__, __LINE__);
        }
    }

    QQuickWindow *open()
    {
        if (!presets.savePreset(QStringLiteral("Transfer test"), {.command = {QStringLiteral("/bin/cat")}})) {
            return nullptr;
        }

        auto *window = manager.launch({.launch = {}, .presetName = QStringLiteral("Transfer test")});

        if (!window) {
            return nullptr;
        }

        window->resize(1100, 720);

        if (!QTest::qWaitForWindowExposed(window) || !QTest::qWaitFor([&] {
                return manager.sessions(window)->currentSession()->state() == Session::State::Running;
            })) {
            return nullptr;
        }

        return window;
    }

    TerminalSettings settings;
    TerminalPresets presets{&settings};
    TerminalPaletteModel palettes{&settings};
    WindowManager manager{&settings, &presets, &palettes};
};
}

class WindowManagerTest : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

private Q_SLOTS:
    void movesPaneWithinTab();
    void movesPaneBetweenTabs_data();
    void movesPaneBetweenTabs();
    void movesPaneToTabBar_data();
    void movesPaneToTabBar();
    void tabClosesDuringReorder();
    void mergesWholeTab();
    void rejectsInvalidDrags();
    void sourcePaneCloses_data();
    void sourcePaneCloses();
    void destinationChanges_data();
    void destinationChanges();
    void splitTargetsPane();
    void splitLaunchOptions_data();
    void splitLaunchOptions();
    void missingSplitTargets();
    void splitPreservesDialogFocus();
    void staleCloseConfirmation_data();
    void staleCloseConfirmation();
};

// Rearranging panes within a tab keeps the original terminal view.
void WindowManagerTest::movesPaneWithinTab()
{
    Windows fixture;
    auto *window = fixture.open();
    QVERIFY(window);
    auto *model = fixture.manager.sessions(window);
    auto *tab = model->currentTab();
    auto *first = model->currentSession();
    QVERIFY(model->splitPane(Qt::RightEdge));
    QVERIFY(model->splitPane(Qt::BottomEdge));
    auto *target = model->currentSession();
    auto *pane = tab->paneForSession(first);
    QPointer<TerminalView> terminal{view(fixture.manager, pane)};
    const QString token{fixture.manager.beginPaneDrag(model, first)};
    QVERIFY(!token.isEmpty());
    QVERIFY(fixture.manager.dropPane(token, model, target, Qt::BottomEdge));
    fixture.manager.finishDrag(token, Qt::MoveAction);
    QTRY_VERIFY(fixture.manager.draggedTab() == nullptr);
    QCOMPARE(model->currentTab(), tab);
    QCOMPARE(tab->paneCount(), 3);
    QCOMPARE(tab->currentSession(), first);
    QCOMPARE(tab->paneForSession(first), pane);
    QCOMPARE(pane->parentNode()->orientation(), Qt::Vertical);
    QCOMPARE(pane->parentNode()->first()->session(), target);
    QCOMPARE(pane->parentNode()->second(), pane);
    QVERIFY(terminal);
    QCOMPARE(view(fixture.manager, pane), terminal.data());
}

void WindowManagerTest::movesPaneBetweenTabs_data()
{
    QTest::addColumn<bool>("otherWindow");
    QTest::newRow("same-window") << false;
    QTest::newRow("other-window") << true;
}

// Moving a pane preserves its process, selection and search in the destination tab.
void WindowManagerTest::movesPaneBetweenTabs()
{
    QFETCH(bool, otherWindow);
    Windows fixture;
    auto *sourceWindow = fixture.open();
    QVERIFY(sourceWindow);
    auto *source = fixture.manager.sessions(sourceWindow);
    auto *sourceTab = source->currentTab();
    auto *remaining = source->currentSession();
    QVERIFY(source->splitPane(Qt::RightEdge));
    auto *moving = source->currentSession();
    QTRY_COMPARE(moving->state(), Session::State::Running);
    auto *pane = sourceTab->paneForSession(moving);
    QPointer<TerminalView> terminal{view(fixture.manager, pane)};
    QVERIFY(terminal);
    moving->feed("KEEP_ONE\r\nKEEP_TWO\r\n");
    terminal->find(QStringLiteral("KEEP_"));
    QTRY_COMPARE(terminal->searchMatchCount(), 2);
    terminal->selectAll();
    const QString selection{terminal->selectedText()};
    QVERIFY(selection.contains(QStringLiteral("KEEP_ONE")));
    const auto pid = moving->processId();
    const auto sessionId = moving->id();

    auto *destinationWindow = sourceWindow;

    if (otherWindow) {
        destinationWindow = fixture.open();
        QVERIFY(destinationWindow);
    } else {
        source->newTab();
    }

    auto *destination = fixture.manager.sessions(destinationWindow);
    auto *targetTab = destination->currentTab();
    auto *target = destination->currentSession();
    targetTab->setCustomTitle(QStringLiteral("Destination"));
    const QString token{fixture.manager.beginPaneDrag(source, moving)};
    QVERIFY(!token.isEmpty());
    QCOMPARE(fixture.manager.draggedTab(), sourceTab);
    QCOMPARE(fixture.manager.draggedPane(), pane);
    QVERIFY(fixture.manager.acceptsPaneDrop(token, destination, target));
    QVERIFY(fixture.manager.dropPane(token, destination, target, Qt::RightEdge));
    QVERIFY(!fixture.manager.dropPane(token, destination, target, Qt::BottomEdge));
    fixture.manager.finishDrag(token, Qt::MoveAction);
    fixture.manager.finishDrag(token, Qt::MoveAction);
    QTRY_VERIFY(fixture.manager.draggedTab() == nullptr);
    QCOMPARE(sourceTab->paneCount(), 1);
    QCOMPARE(sourceTab->currentSession(), remaining);
    QCOMPARE(destination->currentTab(), targetTab);
    QCOMPARE(targetTab->paneCount(), 2);
    QCOMPARE(targetTab->currentSession(), moving);
    QCOMPARE(targetTab->customTitle(), QStringLiteral("Destination"));
    QCOMPARE(targetTab->paneForSession(moving), pane);
    QCOMPARE(view(fixture.manager, pane), terminal.data());
    QCOMPARE(terminal->selectedText(), selection);
    QCOMPARE(terminal->searchMatchCount(), 2);
    QCOMPARE(moving->processId(), pid);
    QCOMPARE(moving->id(), sessionId);
    QCOMPARE(moving->state(), Session::State::Running);
    QVERIFY(moving->sendInput(QStringLiteral("AFTER_TRANSFER\n")));
    QTRY_VERIFY(moving->historyText().contains(QStringLiteral("AFTER_TRANSFER")));
}

void WindowManagerTest::movesPaneToTabBar_data()
{
    QTest::addColumn<bool>("onlyPane");
    QTest::newRow("one-of-several") << false;
    QTest::newRow("only-pane") << true;
}

// Dropping a pane on a tab bar creates or moves its tab without losing its process.
void WindowManagerTest::movesPaneToTabBar()
{
    QFETCH(bool, onlyPane);
    Windows fixture;
    QPointer<QQuickWindow> sourceWindow{fixture.open()};
    QVERIFY(sourceWindow);
    auto *source = fixture.manager.sessions(sourceWindow);
    QPointer<TerminalTab> sourceTab{source->currentTab()};
    sourceTab->setCustomTitle(QStringLiteral("Source"));

    if (!onlyPane) {
        QVERIFY(source->splitPane(Qt::RightEdge));
    }

    auto *moving = source->currentSession();
    QTRY_COMPARE(moving->state(), Session::State::Running);
    auto *pane = sourceTab->paneForSession(moving);
    QPointer<TerminalView> terminal{view(fixture.manager, pane)};
    const auto pid = moving->processId();
    auto *destinationWindow = fixture.open();
    QVERIFY(destinationWindow);
    auto *destination = fixture.manager.sessions(destinationWindow);
    const QString token{fixture.manager.beginPaneDrag(source, moving)};
    QVERIFY(!token.isEmpty());
    QVERIFY(fixture.manager.dropTab(token, destination, 0));
    fixture.manager.finishDrag(token, Qt::MoveAction);
    QTRY_COMPARE(destination->count(), 2);
    auto *movedTab = destination->tabAt(0);
    QCOMPARE(destination->currentTab(), movedTab);
    QCOMPARE(movedTab->currentSession(), moving);
    QCOMPARE(movedTab->paneCount(), 1);
    QCOMPARE(movedTab->paneForSession(moving), pane);
    QCOMPARE(view(fixture.manager, pane), terminal.data());
    QCOMPARE(moving->processId(), pid);

    if (onlyPane) {
        QCOMPARE(movedTab, sourceTab.data());
        QCOMPARE(movedTab->customTitle(), QStringLiteral("Source"));
        QTRY_VERIFY(sourceWindow.isNull());
        QCOMPARE(fixture.manager.count(), 1);
    } else {
        QVERIFY(movedTab != sourceTab);
        QCOMPARE(sourceTab->customTitle(), QStringLiteral("Source"));
        QCOMPARE(sourceTab->paneCount(), 1);
        QCOMPARE(fixture.manager.count(), 2);
    }
}

// The dragged tab goes before the target even if an earlier tab closes.
void WindowManagerTest::tabClosesDuringReorder()
{
    Windows fixture;
    auto *window = fixture.open();
    QVERIFY(window);
    auto *model = fixture.manager.sessions(window);
    model->newTab();
    model->newTab();
    QCOMPARE(model->count(), 3);
    auto *target = model->tabAt(1);
    auto *moving = model->tabAt(2);

    const QString token{fixture.manager.beginTabDrag(model, moving)};
    QVERIFY(fixture.manager.dropTab(token, model, 1));
    model->closeTab(0);
    fixture.manager.finishDrag(token, Qt::MoveAction);
    QTRY_COMPARE(model->tabAt(0), moving);
    QCOMPARE(model->count(), 2);
    QCOMPARE(model->tabAt(1), target);
    QCOMPARE(model->currentTab(), moving);
}

// Merging a tab retains its split tree and active terminal under the destination's title.
void WindowManagerTest::mergesWholeTab()
{
    Windows fixture;
    QPointer<QQuickWindow> sourceWindow{fixture.open()};
    QVERIFY(sourceWindow);
    auto *source = fixture.manager.sessions(sourceWindow);
    QPointer<TerminalTab> sourceTab{source->currentTab()};
    auto *first = source->currentSession();
    QVERIFY(source->splitPane(Qt::RightEdge));
    auto *active = source->currentSession();
    QTRY_COMPARE(active->state(), Session::State::Running);
    QVERIFY(source->splitPane(Qt::BottomEdge));
    auto *third = source->currentSession();
    QTRY_COMPARE(third->state(), Session::State::Running);
    sourceTab->setCurrentSession(active);
    auto *subtree = sourceTab->root();
    subtree->setRatio(0.37);
    subtree->second()->setRatio(0.65);
    auto *firstPane = sourceTab->paneForSession(first);
    auto *activePane = sourceTab->paneForSession(active);
    auto *thirdPane = sourceTab->paneForSession(third);
    QPointer<TerminalView> firstView{view(fixture.manager, firstPane)};
    QPointer<TerminalView> activeView{view(fixture.manager, activePane)};
    QPointer<TerminalView> thirdView{view(fixture.manager, thirdPane)};
    const auto pid = active->processId();
    auto *destinationWindow = fixture.open();
    QVERIFY(destinationWindow);
    auto *destination = fixture.manager.sessions(destinationWindow);
    auto *targetTab = destination->currentTab();
    auto *target = destination->currentSession();
    targetTab->setCustomTitle(QStringLiteral("Destination"));
    QSignalSpy qmlWarnings{qmlEngine(sourceWindow), &QQmlEngine::warnings};
    QVERIFY(qmlWarnings.isValid());
    const QString token{fixture.manager.beginTabDrag(source, sourceTab)};
    QVERIFY(!token.isEmpty());
    QVERIFY(!fixture.manager.draggedPane());
    QVERIFY(fixture.manager.dropPane(token, destination, target, Qt::LeftEdge));
    fixture.manager.finishDrag(token, Qt::MoveAction);
    QTRY_VERIFY(sourceTab.isNull());
    QTRY_VERIFY(sourceWindow.isNull());
    QCOMPARE(qmlWarnings.size(), 0);
    QCOMPARE(fixture.manager.count(), 1);
    QCOMPARE(targetTab->paneCount(), 4);
    QCOMPARE(targetTab->root()->first(), subtree);
    QCOMPARE(targetTab->root()->second()->session(), target);
    QCOMPARE(subtree->ratio(), 0.37);
    QCOMPARE(subtree->second()->ratio(), 0.65);
    QCOMPARE(targetTab->currentSession(), active);
    QCOMPARE(targetTab->title(), QStringLiteral("Destination"));
    QCOMPARE(view(fixture.manager, firstPane), firstView.data());
    QCOMPARE(view(fixture.manager, activePane), activeView.data());
    QCOMPARE(view(fixture.manager, thirdPane), thirdView.data());
    QCOMPARE(active->processId(), pid);
    QCOMPARE(active->state(), Session::State::Running);
}

// Invalid tokens, self-drops and cancelled drags leave both layouts intact.
void WindowManagerTest::rejectsInvalidDrags()
{
    Windows fixture;
    auto *sourceWindow = fixture.open();
    auto *destinationWindow = fixture.open();
    QVERIFY(sourceWindow && destinationWindow);
    auto *source = fixture.manager.sessions(sourceWindow);
    auto *destination = fixture.manager.sessions(destinationWindow);
    auto *sourceTab = source->currentTab();
    auto *targetTab = destination->currentTab();
    auto *target = destination->currentSession();
    QVERIFY(source->splitPane(Qt::RightEdge));
    auto *moving = source->currentSession();
    auto *root = sourceTab->root();

    const QString paneToken{fixture.manager.beginPaneDrag(source, moving)};
    QVERIFY(fixture.manager.acceptsDrag(paneToken));
    QVERIFY(!fixture.manager.dropTab(QStringLiteral("unknown"), destination, 0));
    QVERIFY(!fixture.manager.dropPane(paneToken, source, moving, Qt::LeftEdge));
    QVERIFY(fixture.manager.dropPane(paneToken, destination, target, Qt::LeftEdge));
    fixture.manager.finishDrag(paneToken, Qt::IgnoreAction);
    QTRY_VERIFY(fixture.manager.draggedTab() == nullptr);
    QCOMPARE(sourceTab->root(), root);
    QCOMPARE(sourceTab->paneCount(), 2);
    QCOMPARE(targetTab->paneCount(), 1);
    QCOMPARE(fixture.manager.count(), 2);

    const QString tabToken{fixture.manager.beginTabDrag(source, sourceTab)};
    QVERIFY(fixture.manager.acceptsDrag(tabToken));
    QVERIFY(!fixture.manager.dropPane(tabToken, source, moving, Qt::RightEdge));
    fixture.manager.finishDrag(tabToken, Qt::IgnoreAction);
    QTRY_VERIFY(fixture.manager.draggedTab() == nullptr);
    QCOMPARE(sourceTab->root(), root);
}

void WindowManagerTest::sourcePaneCloses_data()
{
    QTest::addColumn<bool>("dropRecorded");
    QTest::newRow("before-drop") << false;
    QTest::newRow("after-drop") << true;
}

// Closing the dragged leaf cancels its transfer without moving the remaining tab.
void WindowManagerTest::sourcePaneCloses()
{
    QFETCH(bool, dropRecorded);
    Windows fixture;
    auto *sourceWindow = fixture.open();
    auto *destinationWindow = fixture.open();
    QVERIFY(sourceWindow && destinationWindow);
    auto *source = fixture.manager.sessions(sourceWindow);
    auto *destination = fixture.manager.sessions(destinationWindow);
    auto *tab = source->currentTab();
    auto *remaining = source->currentSession();
    auto *target = destination->currentSession();
    QVERIFY(source->splitPane(Qt::RightEdge));
    auto *moving = source->currentSession();
    QPointer<PaneNode> pane{tab->paneForSession(moving)};
    const QString token{fixture.manager.beginPaneDrag(source, moving)};
    QVERIFY(!token.isEmpty());

    if (dropRecorded) {
        QVERIFY(fixture.manager.dropPane(token, destination, target, Qt::RightEdge));
    }

    source->closePane(moving);
    QTRY_VERIFY(pane.isNull());

    if (!dropRecorded) {
        QVERIFY(!fixture.manager.acceptsDrag(token));
        QVERIFY(!fixture.manager.dropPane(token, destination, target, Qt::RightEdge));
    }

    fixture.manager.finishDrag(token, Qt::MoveAction);
    QTRY_VERIFY(fixture.manager.draggedTab() == nullptr);
    QCOMPARE(source->currentTab(), tab);
    QCOMPARE(tab->paneCount(), 1);
    QCOMPARE(tab->currentSession(), remaining);
    QCOMPARE(destination->count(), 1);
    QCOMPARE(destination->currentTab()->paneCount(), 1);
    QCOMPARE(destination->currentSession(), target);
    QCOMPARE(fixture.manager.count(), 2);
}

void WindowManagerTest::destinationChanges_data()
{
    QTest::addColumn<QString>("change");
    QTest::newRow("leaf-closes") << QStringLiteral("close-leaf");
    QTest::newRow("leaf-moves") << QStringLiteral("move-leaf");
    QTest::newRow("window-closes") << QStringLiteral("close-window");
    QTest::newRow("insertion-tab-closes") << QStringLiteral("close-tab");
}

// A changed destination invalidates a recorded drop before any source ownership changes.
void WindowManagerTest::destinationChanges()
{
    QFETCH(QString, change);
    Windows fixture;
    auto *sourceWindow = fixture.open();
    QPointer<QQuickWindow> destinationWindow{fixture.open()};
    QVERIFY(sourceWindow && destinationWindow);
    auto *source = fixture.manager.sessions(sourceWindow);
    auto *destination = fixture.manager.sessions(destinationWindow);
    QVERIFY(source->splitPane(Qt::RightEdge));
    auto *moving = source->currentSession();
    auto *sourceTab = source->currentTab();
    auto *sourceRoot = sourceTab->root();
    auto *pane = sourceTab->paneForSession(moving);
    const QString token{fixture.manager.beginPaneDrag(source, moving)};
    QVERIFY(!token.isEmpty());

    if (change == QLatin1StringView{"close-tab"}) {
        QPointer<TerminalTab> target{destination->currentTab()};
        destination->newTab();
        QVERIFY(fixture.manager.dropTab(token, destination, 0));
        destination->closeTab(0);
        QTRY_VERIFY(target.isNull());
    } else {
        QVERIFY(destination->splitPane(Qt::RightEdge));
        auto *target = destination->currentSession();
        QPointer<PaneNode> targetPane{destination->currentTab()->paneForSession(target)};
        QVERIFY(fixture.manager.dropPane(token, destination, target, Qt::RightEdge));

        if (change == QLatin1StringView{"close-leaf"}) {
            destination->closePane(target);
            QTRY_VERIFY(targetPane.isNull());
        } else if (change == QLatin1StringView{"move-leaf"}) {
            destination->movePaneToTab(target);
            QCOMPARE(destination->count(), 2);
        } else {
            destination->closeAll(true);
            QTRY_VERIFY(destinationWindow.isNull());
        }
    }

    fixture.manager.finishDrag(token, Qt::MoveAction);
    QTRY_VERIFY(fixture.manager.draggedTab() == nullptr);
    QCOMPARE(source->currentTab(), sourceTab);
    QCOMPARE(sourceTab->root(), sourceRoot);
    QCOMPARE(sourceTab->paneCount(), 2);
    QCOMPARE(sourceTab->paneForSession(moving), pane);
    QCOMPARE(sourceTab->currentSession(), moving);
}

// A split request can target a pane in an inactive tab of another window.
void WindowManagerTest::splitTargetsPane()
{
    Windows fixture;
    auto *targetWindow = fixture.open();
    QVERIFY(targetWindow);
    auto *model = fixture.manager.sessions(targetWindow);
    auto *targetTab = model->currentTab();
    auto *target = model->currentSession();
    QVERIFY(model->splitPane(Qt::RightEdge));
    auto *sibling = model->currentSession();
    model->newTab();
    auto *otherTab = model->currentTab();
    auto *otherWindow = fixture.open();
    QVERIFY(otherWindow);
    otherWindow->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(otherWindow));
    auto *otherModel = fixture.manager.sessions(otherWindow);
    auto *otherSession = otherModel->currentSession();
    QCOMPARE(fixture.manager.launch({.splitEdge = Qt::TopEdge, .targetId = target->id()}), targetWindow);
    QCOMPARE(model->count(), 2);
    QCOMPARE(model->currentTab(), targetTab);
    QCOMPARE(targetTab->paneCount(), 3);
    QCOMPARE(targetTab->root()->second()->session(), sibling);
    QCOMPARE(otherTab->paneCount(), 1);
    QCOMPARE(otherModel->count(), 1);
    QCOMPARE(otherModel->currentSession(), otherSession);
    auto *created = targetTab->currentSession();
    QVERIFY(created != target);
    auto *branch = targetTab->paneForSession(target)->parentNode();
    QCOMPARE(branch->orientation(), Qt::Vertical);
    QCOMPARE(branch->first()->session(), created);
    QCOMPARE(branch->second()->session(), target);
    QTRY_COMPARE(created->state(), Session::State::Running);
}

void WindowManagerTest::splitLaunchOptions_data()
{
    QTest::addColumn<bool>("explicitPreset");
    QTest::newRow("inherited-preset") << false;
    QTest::newRow("explicit-preset") << true;
}

// Split launches honor command, directory and preset choices and assign their own session IDs.
void WindowManagerTest::splitLaunchOptions()
{
    QFETCH(bool, explicitPreset);
    Windows fixture;
    auto *window = fixture.open();
    QVERIFY(window);
    auto *model = fixture.manager.sessions(window);
    auto *target = model->currentSession();
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(fixture.presets.savePreset(
        QStringLiteral("Split task"),
        {.command = {QStringLiteral("/bin/false")}, .environment = {QStringLiteral("KWI_SESSION_ID=preset-value"), QStringLiteral("KWI_SPLIT_RECIPE=named")}}));
    const LaunchOptions options{
        .launch = {.command =
                       QStringList{
                           QStringLiteral("/bin/sh"),
                           QStringLiteral("-c"),
                           QStringLiteral(
                               "printf 'ID=%s\\nDIRECTORY=%s\\nPRESET=%s\\nEND\\n' \"$KWI_SESSION_ID\" \"$PWD\" \"$KWI_SPLIT_RECIPE\"; read -r ack; exit 9")},
                   .directory = directory.path()},
        .presetName = explicitPreset ? QStringLiteral("Split task") : QString{},
        .splitEdge = Qt::RightEdge,
        .targetId = target->id(),
        .hold = true};
    QCOMPARE(fixture.manager.launch(options), window);
    auto *created = model->currentSession();
    QVERIFY(created != target);
    // Receive the output before the child revokes its FreeBSD controlling TTY.
    QTRY_VERIFY(created->historyText().contains(QStringLiteral("\nEND")));
    QVERIFY(created->sendInput(QStringLiteral("\n")));
    QTRY_COMPARE(created->state(), Session::State::Exited);
    QCOMPARE(created->exitCode(), 9);
    QVERIFY(created->holdOpen());
    QCOMPARE(model->currentTab()->paneCount(), 2);
    QVERIFY(created->id() != target->id());
    QVERIFY(created->historyText().contains(QStringLiteral("ID=%1\n").arg(created->id().toString(QUuid::WithoutBraces))));
    QVERIFY(created->historyText().contains(QStringLiteral("DIRECTORY=%1\n").arg(directory.path())));
    QVERIFY(created->historyText().contains(explicitPreset ? QStringLiteral("PRESET=named") : QStringLiteral("PRESET=\n")));
    QCOMPARE(created->currentPresetName(), explicitPreset ? QStringLiteral("Split task") : target->currentPresetName());
    QCOMPARE(fixture.manager.launch({.splitEdge = Qt::BottomEdge, .targetId = created->id()}), window);
    QCOMPARE(model->currentTab()->paneCount(), 3);
}

// Missing or closed split targets leave existing tabs and processes unchanged.
void WindowManagerTest::missingSplitTargets()
{
    Windows fixture;
    const LaunchOptions unknown{.splitEdge = Qt::RightEdge, .targetId = QUuid::createUuid()};
    QVERIFY(!fixture.manager.launch(unknown));
    QCOMPARE(fixture.manager.count(), 0);
    auto *window = fixture.open();
    QVERIFY(window);
    auto *model = fixture.manager.sessions(window);
    QPointer<TerminalSession> target{model->currentSession()};
    const auto targetId = target->id();
    model->newTab();
    auto *remaining = model->currentSession();
    QTRY_COMPARE(remaining->state(), Session::State::Running);
    const auto pid = remaining->processId();
    QVERIFY(!fixture.manager.launch(unknown));
    QCOMPARE(model->count(), 2);
    QCOMPARE(model->currentSession(), remaining);
    model->closePane(target);
    QTRY_VERIFY(target.isNull());
    QVERIFY(!fixture.manager.launch({.splitEdge = Qt::BottomEdge, .targetId = targetId}));
    QCOMPARE(fixture.manager.count(), 1);
    QCOMPARE(model->count(), 1);
    QCOMPARE(model->currentSession(), remaining);
    QCOMPARE(remaining->processId(), pid);
    QCOMPARE(remaining->state(), Session::State::Running);
}

// Splitting while a dialog is open keeps keyboard input in that dialog.
void WindowManagerTest::splitPreservesDialogFocus()
{
    Windows fixture;
    auto *window = fixture.open();
    QVERIFY(window);
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    auto *model = fixture.manager.sessions(window);
    auto *target = model->currentSession();
    QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier | Qt::AltModifier);
    auto *dialog = window->findChild<QObject *>(QStringLiteral("renameDialog"));
    QVERIFY(dialog);
    QTRY_VERIFY(dialog->property("opened").toBool());
    QPointer<QQuickItem> focused{window->activeFocusItem()};
    QVERIFY(focused);
    QCOMPARE(fixture.manager.launch({.splitEdge = Qt::RightEdge, .targetId = target->id()}), window);
    QTRY_COMPARE(model->currentSession()->state(), Session::State::Running);
    QVERIFY(dialog->property("opened").toBool());
    QCOMPARE(window->activeFocusItem(), focused.data());
    QTest::keyClick(window, Qt::Key_R);
    QCOMPARE(focused->property("text").toString(), QStringLiteral("r"));
    QVERIFY(QMetaObject::invokeMethod(dialog, "reject"));
}

// A close confirmation doesn't apply to terminals opened later.
void WindowManagerTest::staleCloseConfirmation_data()
{
    QTest::addColumn<TabModel::CloseScope>("scope");
    QTest::newRow("new-pane") << TabModel::CloseScope::Tab;
    QTest::newRow("new-tab") << TabModel::CloseScope::Window;
    QTest::newRow("new-window") << TabModel::CloseScope::Application;
}

void WindowManagerTest::staleCloseConfirmation()
{
    QFETCH(TabModel::CloseScope, scope);
    Windows fixture;
    fixture.settings.setConfirmCloseRunning(true);
    auto *window = fixture.open();
    QVERIFY(window);
    auto *model = fixture.manager.sessions(window);
    QSignalSpy asked{model, &TabModel::closeConfirmationRequested};
    QSignalSpy cancelled{model, &TabModel::closeConfirmationCancelled};

    if (scope == TabModel::CloseScope::Tab) {
        model->closeTab(0);
    } else if (scope == TabModel::CloseScope::Window) {
        model->closeAll();
    } else {
        model->closeApplication();
    }

    QTRY_COMPARE(asked.size(), 1);
    QCOMPARE(asked.constFirst().at(1).value<TabModel::CloseScope>(), scope);
    const auto request = asked.constFirst().constFirst().toULongLong();

    if (scope == TabModel::CloseScope::Tab) {
        QVERIFY(model->splitPane(Qt::RightEdge));
    } else if (scope == TabModel::CloseScope::Window) {
        model->newTab();
    } else {
        window = fixture.open();
        QVERIFY(window);
    }

    QPointer<TerminalSession> added{fixture.manager.sessions(window)->currentSession()};
    QTRY_VERIFY(added && added->state() == Session::State::Running);
    QCOMPARE(cancelled.size(), 1);
    QCOMPARE(cancelled.constFirst().constFirst().toULongLong(), request);
    model->confirmClose(request, true);
    QVERIFY(fixture.settings.confirmCloseRunning());
    QVERIFY(added && added->isActive());
}

int main(int argc, char **argv)
{
    QTemporaryDir directory{QDir{QDir::tempPath()}.canonicalPath() + QStringLiteral("/window-manager-test-XXXXXX")};

    if (!directory.isValid()) {
        return 1;
    }

    qputenv("XDG_CONFIG_HOME", QFile::encodeName(directory.path()));
    qputenv("XDG_DATA_HOME", QFile::encodeName(directory.filePath(QStringLiteral("data"))));
    qputenv("XDG_STATE_HOME", QFile::encodeName(directory.filePath(QStringLiteral("state"))));
    qputenv("XDG_CACHE_HOME", QFile::encodeName(directory.filePath(QStringLiteral("cache"))));
    QQuickWindow::setDefaultAlphaBuffer(true);
    QApplication application{argc, argv};
    KirigamiAppDefaults::apply(&application);
    application.setQuitOnLastWindowClosed(false);
    KLocalizedString::setApplicationDomain("kwi");
    DesktopIntegration::initializeApplicationIcon();
    WindowManagerTest test;

    return QTest::qExec(&test, argc, argv);
}

#include "windowmanagertest.moc"
