// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "DesktopIntegration.h"
#include "SettingsTestSupport.h"
#include "TabModel.h"
#include "TerminalSession.h"
#include "TerminalTab.h"
#include "TerminalView.h"
#include "WindowManager.h"
#include "settings/TerminalPaletteModel.h"
#include "settings/TerminalPresets.h"
#include "settings/TerminalSettings.h"
#include "ui/TextFormatting.h"

#include <KLocalizedString>
#include <KirigamiAppDefaults>
#include <QApplication>
#include <QByteArrayView>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QString>
#include <QStringList>
#include <QStringLiteral>
#include <QTemporaryDir>
#include <QTest>
#include <QWindow>

using namespace Kwi;

namespace
{
void typeText(QWindow *window, QByteArrayView text)
{
    for (const char character : text) {
        QTest::keyClick(window, character);
    }
}

class ApplicationFixture
{
public:
    ApplicationFixture()
    {
        resetSettingsDefaults(settings);
    }

    static LaunchOptions shell()
    {
        return {.launch = {}, .presetName = QStringLiteral("Test shell")};
    }

    bool prepareShell()
    {
        return presets.savePreset(
            QStringLiteral("Test shell"),
            {.command = {QStringLiteral("/bin/sh"), QStringLiteral("-i")}, .environment = {QStringLiteral("ENV="), QStringLiteral("BASH_ENV=")}});
    }

    TerminalSettings settings;
    TerminalPresets presets{&settings};
    TerminalPaletteModel palettes{&settings};
    WindowManager windows{&settings, &presets, &palettes};
};
}

class ApplicationTest : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

private Q_SLOTS:
    void keyboardTabsAndSearch();
    void keyboardPanes();
    void closePaneButton_data();
    void closePaneButton();
    void detachPreservesSession();
    void pastePreview_data();
    void pastePreview();
};

void ApplicationTest::pastePreview_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("preview");
    QTest::newRow("empty") << QString{} << QString{};
    QTest::newRow("plain") << QStringLiteral("<b>printf</b> '\\u202e'\n") << QStringLiteral("<b>printf</b> '\\u202e'\n");
    QTest::newRow("rtl") << QStringLiteral("echo 'مرحبا שלום'\n") << QStringLiteral("echo 'مرحبا שלום'\n");
    QTest::newRow("unicode") << QStringLiteral("e\u0301 辻󠄀 👩‍💻 🇯🇵 \u200c\u200d\ufe0f\n")
                             << QStringLiteral("e\u0301 辻󠄀 👩‍💻 🇯🇵 \u200c\u200d\ufe0f\n");
    QTest::newRow("arabic-letter-mark") << QStringLiteral("\u061c") << QStringLiteral("\\u061c");
    QTest::newRow("left-to-right-mark") << QStringLiteral("\u200e") << QStringLiteral("\\u200e");
    QTest::newRow("right-to-left-mark") << QStringLiteral("\u200f") << QStringLiteral("\\u200f");
    QTest::newRow("left-to-right-embedding") << QStringLiteral("\u202a") << QStringLiteral("\\u202a");
    QTest::newRow("right-to-left-embedding") << QStringLiteral("\u202b") << QStringLiteral("\\u202b");
    QTest::newRow("pop-directional-formatting") << QStringLiteral("\u202c") << QStringLiteral("\\u202c");
    QTest::newRow("left-to-right-override") << QStringLiteral("\u202d") << QStringLiteral("\\u202d");
    QTest::newRow("right-to-left-override") << QStringLiteral("\u202e") << QStringLiteral("\\u202e");
    QTest::newRow("left-to-right-isolate") << QStringLiteral("\u2066") << QStringLiteral("\\u2066");
    QTest::newRow("right-to-left-isolate") << QStringLiteral("\u2067") << QStringLiteral("\\u2067");
    QTest::newRow("first-strong-isolate") << QStringLiteral("\u2068") << QStringLiteral("\\u2068");
    QTest::newRow("pop-directional-isolate") << QStringLiteral("\u2069") << QStringLiteral("\\u2069");
    QTest::newRow("command") << QStringLiteral("x=\u202e;kcalc\n\n") << QStringLiteral("x=\\u202e;kcalc\n\n");
    QTest::newRow("nested") << QStringLiteral("a\u2066b\u202ec\u202cd\u2069e") << QStringLiteral("a\\u2066b\\u202ec\\u202cd\\u2069e");
}

// Paste previews expose bidi controls and preserve ordinary text.
void ApplicationTest::pastePreview()
{
    QFETCH(QString, text);
    QFETCH(QString, preview);
    QCOMPARE(TextFormatting::escapeBidiControls(text), preview);
}

// Keyboard shortcuts open, switch and close tabs and return focus from search to the terminal.
void ApplicationTest::keyboardTabsAndSearch()
{
    ApplicationFixture fixture;
    QVERIFY(fixture.prepareShell());
    QPointer<QQuickWindow> window{fixture.windows.launch(fixture.shell())};
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    auto *tabModel = fixture.windows.tabs(window);
    QVERIFY(tabModel);
    QTRY_VERIFY(tabModel->currentSession()->isActive());
    QPointer<TerminalSession> first{tabModel->currentSession()};
    QTRY_VERIFY(qobject_cast<TerminalView *>(window->activeFocusItem()));
    auto *view = qobject_cast<TerminalView *>(window->activeFocusItem());
    QCOMPARE(view->session(), first.data());

    typeText(window, "printf '\\nKEYBOARD_READY\\n'");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(first->historyText().contains(QStringLiteral("\nKEYBOARD_READY\n")));

    QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_VERIFY(window->activeFocusItem() && window->activeFocusItem() != view);
    typeText(window, "KEYBOARD_READY");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(view->searchMatchCount() > 0);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_COMPARE(window->activeFocusItem(), view);
    QCOMPARE(view->searchMatchCount(), -1);

    QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(tabModel->count(), 2);
    QTRY_VERIFY(tabModel->currentSession()->isActive());
    QPointer<TerminalSession> second{tabModel->currentSession()};
    QVERIFY(first != second);
    QTest::keyClick(window, Qt::Key_1, Qt::AltModifier);
    QTRY_COMPARE(tabModel->currentSession(), first.data());
    QTest::keyClick(window, Qt::Key_2, Qt::AltModifier);
    QTRY_COMPARE(tabModel->currentSession(), second.data());
    QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(tabModel->count(), 1);
    QTRY_VERIFY(second.isNull());
    QCOMPARE(tabModel->currentSession(), first.data());
    QVERIFY(first->historyText().contains(QStringLiteral("\nKEYBOARD_READY\n")));

    // Closing the last tab can destroy the window before keyClick releases its modifiers.
    QTest::keyPress(window, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(fixture.windows.count(), 0);
    QTRY_VERIFY(window.isNull());
    QTRY_VERIFY(first.isNull());
}

// Pane shortcuts route input and search to the focused terminal and don't interfere with other panes.
void ApplicationTest::keyboardPanes()
{
    ApplicationFixture fixture;
    QVERIFY(fixture.prepareShell());
    fixture.settings.setConfirmCloseRunning(false);
    QPointer<QQuickWindow> window{fixture.windows.launch(fixture.shell())};
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    auto *model = fixture.windows.tabs(window);
    QVERIFY(model);
    auto *tab = model->currentTab();
    QPointer<TerminalSession> left{model->currentSession()};
    QTRY_COMPARE(left->state(), Session::State::Running);
    QTRY_VERIFY(qobject_cast<TerminalView *>(window->activeFocusItem()));
    QPointer<TerminalView> leftView{qobject_cast<TerminalView *>(window->activeFocusItem())};
    QCOMPARE(leftView->session(), left.data());

    QTest::keyClick(window, Qt::Key_ParenLeft, Qt::ControlModifier);
    QTRY_COMPARE(tab->paneCount(), 2);
    QCOMPARE(model->count(), 1);
    QPointer<TerminalSession> right{model->currentSession()};
    QVERIFY(right != left);
    QTRY_COMPARE(right->state(), Session::State::Running);
    QTRY_VERIFY(qobject_cast<TerminalView *>(window->activeFocusItem()));
    QPointer<TerminalView> rightView{qobject_cast<TerminalView *>(window->activeFocusItem())};
    QCOMPARE(rightView->session(), right.data());
    const auto rightPid = right->processId();
    typeText(window, "printf '\\nRIGHT_ONLY\\n'");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(right->historyText().contains(QStringLiteral("\nRIGHT_ONLY\n")));
    QVERIFY(!left->historyText().contains(QStringLiteral("RIGHT_ONLY")));

    QTest::keyClick(window, Qt::Key_Left, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(model->currentSession(), left.data());
    QTRY_COMPARE(window->activeFocusItem(), leftView.data());
    typeText(window, "printf '\\nLEFT_ONLY\\n'");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(left->historyText().contains(QStringLiteral("\nLEFT_ONLY\n")));
    QVERIFY(!right->historyText().contains(QStringLiteral("LEFT_ONLY")));
    QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_VERIFY(window->activeFocusItem() && window->activeFocusItem() != leftView.data());
    typeText(window, "LEFT_ONLY");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(leftView->searchMatchCount() > 0);
    QCOMPARE(rightView->searchMatchCount(), -1);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_COMPARE(window->activeFocusItem(), leftView.data());

    QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_VERIFY(tab->maximized());
    QCOMPARE(tab->paneCount(), 2);
    QCOMPARE(model->currentSession(), left.data());
    QTRY_COMPARE(window->activeFocusItem(), leftView.data());
    QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_VERIFY(!tab->maximized());
    QTest::keyClick(window, Qt::Key_Right, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(model->currentSession(), right.data());
    QTRY_COMPARE(window->activeFocusItem(), rightView.data());
    QTest::keyClick(window, Qt::Key_Left, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(window->activeFocusItem(), leftView.data());

    QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_VERIFY(left.isNull());
    QCOMPARE(model->count(), 1);
    QCOMPARE(tab->paneCount(), 1);
    QCOMPARE(model->currentSession(), right.data());
    QCOMPARE(right->processId(), rightPid);
    QTRY_COMPARE(window->activeFocusItem(), rightView.data());
    typeText(window, "printf '\\nAFTER_CLOSE\\n'");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(right->historyText().contains(QStringLiteral("\nAFTER_CLOSE\n")));
    model->closeAll(true);
    QTRY_COMPARE(fixture.windows.count(), 0);
    QTRY_VERIFY(right.isNull());
}

// Closing a pane with its button keeps the other terminal and window open.
void ApplicationTest::closePaneButton_data()
{
    QTest::addColumn<bool>("closeActive");
    QTest::addColumn<bool>("confirmRunning");
    QTest::newRow("active") << true << true;
    QTest::newRow("inactive") << false << true;
    QTest::newRow("active-without-confirmation") << true << false;
    QTest::newRow("inactive-without-confirmation") << false << false;
}

void ApplicationTest::closePaneButton()
{
    QFETCH(bool, closeActive);
    QFETCH(bool, confirmRunning);
    ApplicationFixture fixture;
    QVERIFY(fixture.prepareShell());
    fixture.settings.setConfirmCloseRunning(confirmRunning);
    QPointer<QQuickWindow> window{fixture.windows.launch(fixture.shell())};
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    auto *model = fixture.windows.tabs(window);
    auto *tab = model->currentTab();
    QPointer<TerminalSession> left{model->currentSession()};
    QTRY_COMPARE(left->state(), Session::State::Running);
    QTest::keyClick(window, Qt::Key_ParenLeft, Qt::ControlModifier);
    QTRY_COMPARE(tab->paneCount(), 2);
    QPointer<TerminalSession> right{model->currentSession()};
    QTRY_COMPARE(right->state(), Session::State::Running);
    QPointer<TerminalSession> closing{closeActive ? right : left};
    QPointer<TerminalSession> survivor{closeActive ? left : right};
    const auto pid = survivor->processId();
    auto *content = fixture.windows.paneContent(tab->paneForSession(closing));
    QVERIFY(content);
    auto *button = content->findChild<QQuickItem *>(QStringLiteral("paneCloseButton"));
    QVERIFY(button);
    QTRY_VERIFY(button->isVisible() && button->width() > 0);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, button->mapToScene(QPointF{button->width() / 2, button->height() / 2}).toPoint());
    QVERIFY(window && window->isVisible());
    QCOMPARE(fixture.windows.count(), 1);
    QTRY_COMPARE(tab->paneCount(), 1);
    QTRY_VERIFY(closing.isNull());
    QCOMPARE(model->currentSession(), survivor.data());
    QCOMPARE(survivor->processId(), pid);
    QVERIFY(survivor->isActive());
    QTRY_VERIFY(qobject_cast<TerminalView *>(window->activeFocusItem()));
    QCOMPARE(qobject_cast<TerminalView *>(window->activeFocusItem())->session(), survivor.data());
    typeText(window, "printf '\\nPANE_SURVIVED\\n'");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(survivor->historyText().contains(QStringLiteral("\nPANE_SURVIVED\n")));
    model->closeAll(true);
    QTRY_COMPARE(fixture.windows.count(), 0);
    QTRY_VERIFY(window.isNull());
    QTRY_VERIFY(survivor.isNull());
}

// A detached session keeps its process and history and accepts input after its original window closes.
void ApplicationTest::detachPreservesSession()
{
    ApplicationFixture fixture;
    QVERIFY(fixture.prepareShell());
    auto options = fixture.shell();
    QPointer<QQuickWindow> first{fixture.windows.launch(options)};
    QVERIFY(first);
    QVERIFY(QTest::qWaitForWindowExposed(first));
    auto *source = fixture.windows.tabs(first);
    QVERIFY(source);
    QTRY_VERIFY(source->currentSession()->isActive());
    QPointer<TerminalSession> original{source->currentSession()};
    original->send("printf '\\nBEFORE_DETACH\\n'\n");
    QTRY_VERIFY(original->historyText().contains(QStringLiteral("\nBEFORE_DETACH\n")));
    const auto pid = original->processId();

    options.newTab = true;
    QCOMPARE(fixture.windows.launch(options), first.data());
    QCOMPARE(source->count(), 2);
    source->detachTab(0);
    QTRY_COMPARE(fixture.windows.count(), 2);
    QCOMPARE(source->count(), 1);
    QQuickWindow *detached{nullptr};

    const auto windows = QGuiApplication::allWindows();

    for (auto *window : windows) {
        auto *quick = qobject_cast<QQuickWindow *>(window);

        if (quick && quick != first && fixture.windows.tabs(quick)) {
            detached = quick;
            break;
        }
    }

    QVERIFY(detached);
    QVERIFY(QTest::qWaitForWindowExposed(detached));
    auto *destination = fixture.windows.tabs(detached);
    QCOMPARE(destination->currentSession(), original.data());
    QCOMPARE(original->processId(), pid);
    QVERIFY(original->historyText().contains(QStringLiteral("\nBEFORE_DETACH\n")));
    source->closeAll(true);
    QTRY_COMPARE(fixture.windows.count(), 1);
    QVERIFY(original->sendInput(QStringLiteral("printf '\\nAFTER_DETACH\\n'\n")));
    QTRY_VERIFY(original->historyText().contains(QStringLiteral("\nAFTER_DETACH\n")));

    destination->closeAll(true);
    QTRY_COMPARE(fixture.windows.count(), 0);
    QTRY_VERIFY(original.isNull());
}

int main(int argc, char **argv)
{
    QTemporaryDir directory{QDir{QDir::tempPath()}.canonicalPath() + QStringLiteral("/applicationtest-XXXXXX")};

    if (!directory.isValid()) {
        return 1;
    }

    qputenv("XDG_CONFIG_HOME", QFile::encodeName(directory.path()));
    qputenv("XDG_DATA_HOME", QFile::encodeName(directory.filePath(QStringLiteral("data"))));
    qputenv("XDG_STATE_HOME", QFile::encodeName(directory.filePath(QStringLiteral("state"))));
    qputenv("XDG_CACHE_HOME", QFile::encodeName(directory.filePath(QStringLiteral("cache"))));
    qputenv("SHELL", "/bin/sh");
    QQuickWindow::setDefaultAlphaBuffer(true);
    QApplication application{argc, argv};
    KirigamiAppDefaults::apply(&application);
    application.setQuitOnLastWindowClosed(false);
    KLocalizedString::setApplicationDomain("kwi");
    DesktopIntegration::initializeApplicationIcon();
    ApplicationTest test;

    return QTest::qExec(&test, argc, argv);
}

#include "applicationtest.moc"
