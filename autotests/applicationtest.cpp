// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DesktopIntegration.h"
#include "SessionModel.h"
#include "SettingsTestSupport.h"
#include "TerminalSession.h"
#include "TerminalView.h"
#include "WindowManager.h"
#include "settings/TerminalPaletteModel.h"
#include "settings/TerminalPresets.h"
#include "settings/TerminalSettings.h"
#include "ui/TextFormatting.h"

#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <KirigamiAppDefaults>
#include <QApplication>
#include <QByteArray>
#include <QByteArrayView>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickView>
#include <QQuickWindow>
#include <QSizeF>
#include <QStandardPaths>
#include <QStringList>
#include <QStringLiteral>
#include <QStringView>
#include <QTemporaryDir>
#include <QTest>
#include <QVariant>
#include <QWindow>

#include <algorithm>

using namespace Kwi;

namespace
{
void typeText(QWindow *window, QByteArrayView text)
{
    for (const char character : text) {
        QTest::keyClick(window, character);
    }
}

QQuickItem *findItem(QQuickItem *item, QStringView name)
{
    if (item->objectName() == name) {
        return item;
    }

    const auto children = item->childItems();
    QQuickItem *match = nullptr;
    const auto matches = [name, &match](QQuickItem *child) {
        if (auto *found = findItem(child, name)) {
            match = found;

            return true;
        }

        return false;
    };

    return std::any_of(children.cbegin(), children.cend(), matches) ? match : nullptr;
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
    void detachPreservesSession();
    void scrollBarVisibility();
    void duplicatePaletteKeepsFaintColors();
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

// Duplicating a color scheme preserves faint colors and their edits.
void ApplicationTest::duplicatePaletteKeepsFaintColors()
{
    const QString id{QStringLiteral("konsole:TestFaint.colorscheme")};
    const QDir dir{QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/konsole")};
    QVERIFY(dir.mkpath(QStringLiteral(".")));
    QFile file{dir.filePath(QStringLiteral("TestFaint.colorscheme"))};
    QVERIFY(file.open(QIODevice::WriteOnly));
    const QByteArray scheme{
        "[General]\nDescription=Test Faint\n[Foreground]\nColor=178,178,178\n[Background]\nColor=0,0,0\n"
        "[ForegroundIntense]\nColor=255,255,0\n[Color1]\nColor=178,24,24\n[Color2Faint]\nColor=13,47,29\n[Color3Faint]\nColor=3,4,5\n"
        "[ForegroundFaint]\nColor=101,101,101\n[BackgroundFaint]\nColor=5,6,7\n"};
    QCOMPARE(file.write(scheme), scheme.size());
    file.close();

    TerminalSettings settings;
    settings.setColorScheme(id);
    TerminalPaletteModel palettes{&settings};
    QCOMPARE(palettes.schemeData(id).value(QStringLiteral("name")).toString(), QStringLiteral("Test Faint"));
    QQuickView preferences;
    KLocalization::setupLocalizedContext(preferences.engine());
    preferences.setInitialProperties({{QStringLiteral("appSettings"), QVariant::fromValue(&settings)},
                                      {QStringLiteral("terminalPalettes"), QVariant::fromValue(&palettes)},
                                      {QStringLiteral("showWindowSettings"), false}});
    preferences.setResizeMode(QQuickView::SizeRootObjectToView);
    preferences.resize(900, 650);
    preferences.loadFromModule(QStringLiteral("org.kde.kwi"), QStringLiteral("AppearanceSettings"));
    QVERIFY(preferences.rootObject());
    preferences.show();
    QVERIFY(QTest::qWaitForWindowExposed(&preferences));
    QVERIFY(QMetaObject::invokeMethod(preferences.rootObject(), "editScheme", true));
    auto *editor = preferences.rootObject()->findChild<QObject *>(QStringLiteral("colorSchemeEditor"));
    QVERIFY(editor);
    auto *red = findItem(preferences.contentItem(), u"schemeFaintColor1Button");
    auto *green = findItem(preferences.contentItem(), u"schemeFaintColor2Button");
    auto *preview = findItem(preferences.contentItem(), u"schemePreviewSample18");
    auto *reset = findItem(preferences.contentItem(), u"schemeResetFaintColor3Button");
    QVERIFY(red);
    QVERIFY(green);
    QVERIFY(preview);
    QVERIFY(reset);
    QCOMPARE(red->property("color").value<QColor>(), QColor(178, 24, 24));
    QCOMPARE(green->property("color").value<QColor>(), QColor(13, 47, 29));
    const QColor newGreen{21, 63, 42};
    QVERIFY(QMetaObject::invokeMethod(green, "accepted", newGreen));
    QCOMPARE(preview->property("color").value<QColor>(), newGreen);
    QVERIFY(QMetaObject::invokeMethod(reset, "click"));
    QVERIFY(QMetaObject::invokeMethod(editor, "save"));
    QVERIFY(settings.colorScheme().startsWith(u"user:"));

    Session session;
    TerminalView view;
    view.setSession(&session);
    view.setColorScheme(settings.colorScheme());
    session.feed("\x1b[2m\x1b[31mR\x1b[32mG\x1b[92mH\x1b[39mD\x1b[7mI\x1b[27;38;2;1;2;3mT\x1b[1;39mB\x1b[0;2;33mY\x1b[22mY");
    GhosttyQt::Frame frame;
    QVERIFY(session.snapshot(frame));
    const auto &row = frame.rows.at(0);
    QCOMPARE(row.at(0).foreground, qRgb(178, 24, 24));
    QVERIFY(!(row.at(0).flags & GhosttyQt::Faint));
    QCOMPARE(row.at(1).foreground, newGreen.rgb());
    QCOMPARE(row.at(2).foreground, row.at(1).foreground);
    QCOMPARE(row.at(3).foreground, qRgb(101, 101, 101));
    QCOMPARE(row.at(4).foreground, qRgb(5, 6, 7));
    QCOMPARE(row.at(5).foreground, qRgb(1, 2, 3));
    QCOMPARE(row.at(6).foreground, qRgb(178, 178, 178));
    QCOMPARE(row.at(7).foreground, row.at(8).foreground);

    session.feed("\x1b]4;1;#123456\x1b\\");
    QVERIFY(session.snapshot(frame));
    QCOMPARE(frame.rows.at(0).at(0).foreground, qRgb(0x12, 0x34, 0x56));
    view.setColorScheme(QStringLiteral("system"));
    QVERIFY(session.snapshot(frame));
    QVERIFY(frame.rows.at(0).at(0).flags & GhosttyQt::Faint);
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
    auto *sessions = fixture.windows.sessions(window);
    QVERIFY(sessions);
    QTRY_VERIFY(sessions->currentSession()->isActive());
    QPointer<TerminalSession> first{sessions->currentSession()};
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
    QTRY_COMPARE(sessions->count(), 2);
    QTRY_VERIFY(sessions->currentSession()->isActive());
    QPointer<TerminalSession> second{sessions->currentSession()};
    QVERIFY(first != second);
    QTest::keyClick(window, Qt::Key_1, Qt::AltModifier);
    QTRY_COMPARE(sessions->currentSession(), first.data());
    QTest::keyClick(window, Qt::Key_2, Qt::AltModifier);
    QTRY_COMPARE(sessions->currentSession(), second.data());
    QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(sessions->count(), 1);
    QTRY_VERIFY(second.isNull());
    QCOMPARE(sessions->currentSession(), first.data());
    QVERIFY(first->historyText().contains(QStringLiteral("\nKEYBOARD_READY\n")));

    // Closing the last tab can destroy the window before keyClick releases its modifiers.
    QTest::keyPress(window, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(fixture.windows.count(), 0);
    QTRY_VERIFY(window.isNull());
    QTRY_VERIFY(first.isNull());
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
    auto *source = fixture.windows.sessions(first);
    QVERIFY(source);
    QTRY_VERIFY(source->currentSession()->isActive());
    QPointer<TerminalSession> original{source->currentSession()};
    original->send("printf '\\nBEFORE_DETACH\\n'\n");
    QTRY_VERIFY(original->historyText().contains(QStringLiteral("\nBEFORE_DETACH\n")));
    const auto pid = original->processId();

    options.newTab = true;
    QCOMPARE(fixture.windows.launch(options), first.data());
    QCOMPARE(source->count(), 2);
    source->detachSession(0);
    QTRY_COMPARE(fixture.windows.count(), 2);
    QCOMPARE(source->count(), 1);
    QQuickWindow *detached{nullptr};

    const auto windows = QGuiApplication::allWindows();

    for (auto *window : windows) {
        auto *quick = qobject_cast<QQuickWindow *>(window);

        if (quick && quick != first && fixture.windows.sessions(quick)) {
            detached = quick;
            break;
        }
    }

    QVERIFY(detached);
    QVERIFY(QTest::qWaitForWindowExposed(detached));
    auto *destination = fixture.windows.sessions(detached);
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

// Hiding the scrollbar gives its width to the terminal and leaves scrollback available.
void ApplicationTest::scrollBarVisibility()
{
    ApplicationFixture fixture;
    QVERIFY(fixture.prepareShell());
    auto *window = fixture.windows.launch(fixture.shell());
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *view = window->findChild<TerminalView *>();
    auto *bar = window->findChild<QQuickItem *>(QStringLiteral("terminalScrollBar"));
    QVERIFY(view && view->session() && bar);
    QTRY_VERIFY(bar->isVisible() && bar->width() > 0);
    const qreal barWidth = bar->width();
    QSizeF shown;
    QVERIFY(QMetaObject::invokeMethod(window, "initialWindowSize", Q_RETURN_ARG(QSizeF, shown)));

    fixture.settings.setShowScrollBar(false);
    QVERIFY(fixture.settings.save());
    QVERIFY(!TerminalSettings{}.showScrollBar());
    QTRY_VERIFY(!bar->isVisible());
    QCOMPARE(view->width(), view->parentItem()->width());
    QSizeF hidden;
    QVERIFY(QMetaObject::invokeMethod(window, "initialWindowSize", Q_RETURN_ARG(QSizeF, hidden)));
    QCOMPARE(shown, hidden + QSizeF(barWidth, 0));

    view->session()->feed(QByteArray("line\r\n").repeated(200));
    QTRY_VERIFY(view->scrollPosition() > 0);
    view->scrollTo(0);
    QTRY_COMPARE(view->scrollPosition(), 0);

    fixture.settings.resetTerminalDefaults();
    QVERIFY(!fixture.settings.showScrollBar());
    QVERIFY(fixture.settings.canResetAppearance());
    fixture.settings.resetAppearanceDefaults();
    QTRY_VERIFY(bar->isVisible());
    QCOMPARE(view->width(), view->parentItem()->width() - barWidth);
    fixture.windows.sessions(window)->closeAll(true);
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
