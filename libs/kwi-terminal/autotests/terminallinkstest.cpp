// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include "TerminalView.h"
#include "TerminalViewFixture.h"

#include <KLocalizedString>
#include <QByteArray>
#include <QCoreApplication>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QIODevice>
#include <QLatin1Char>
#include <QMouseEvent>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QSignalSpy>
#include <QString>
#include <QStringLiteral>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QtQuickTest/quicktest.h>

using namespace Kwi;

class TerminalLinksTest : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

private Q_SLOTS:
    void fileLinks_data();
    void fileLinks();
    void linkHoverAndActivation();
    void markdownLinks_data();
    void markdownLinks();
    void adjacentLinks();
    void linksInsidePaths();
    void dragBackToLink();
    void wordSelectionWhileScrolling();
    void linkSelection();
    void linkSelectionAcrossViewport();
    void separateLinks();
    void clippedLinks();
};

// File links resolve to the expected paths.
void TerminalLinksTest::fileLinks_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("pattern");
    QTest::addColumn<bool>("exists");
    QTest::addColumn<bool>("absolute");
    QTest::addColumn<bool>("hasDirectory");

    QTest::newRow("relative-file") << QStringLiteral("example.cpp") << QStringLiteral("%1") << true << false << true;
    QTest::newRow("relative-location") << QStringLiteral("example.cpp") << QStringLiteral("%1:12:3") << true << false << true;
    QTest::newRow("missing-relative-file") << QStringLiteral("missing.cpp") << QStringLiteral("%1") << false << false << true;
    QTest::newRow("missing-relative-location") << QStringLiteral("missing.cpp") << QStringLiteral("%1:12:3") << false << false << true;
    QTest::newRow("colon-file") << QStringLiteral(":example.cpp") << QStringLiteral("%1") << true << false << true;
    QTest::newRow("colon-location") << QStringLiteral(":example.cpp") << QStringLiteral("%1:12:3") << true << false << true;
    QTest::newRow("quoted-colon-file") << QStringLiteral(":example file.cpp") << QStringLiteral("\"%1\"") << true << false << true;
    QTest::newRow("missing-colon-file") << QStringLiteral(":missing.cpp") << QStringLiteral("%1") << false << false << true;
    QTest::newRow("quoted-missing-colon-file") << QStringLiteral(":missing file.cpp") << QStringLiteral("'%1'") << false << false << true;
    QTest::newRow("resource-path") << QStringLiteral(":/qt/qml/missing.qml") << QStringLiteral("%1") << false << false << true;
    QTest::newRow("colon-without-cwd") << QStringLiteral(":missing.cpp") << QStringLiteral("%1") << false << false << false;
    QTest::newRow("missing-absolute-file") << QStringLiteral("missing.cpp") << QStringLiteral("%1") << false << true << true;
    QTest::newRow("missing-absolute-location") << QStringLiteral("missing.cpp") << QStringLiteral("%1:12:3") << false << true << true;
    QTest::newRow("quoted-absolute-file") << QStringLiteral("missing file.cpp") << QStringLiteral("\"%1\"") << false << true << true;
    QTest::newRow("absolute-without-cwd") << QStringLiteral("missing.cpp") << QStringLiteral("%1") << false << true << false;
    QTest::newRow("after-prompt") << QStringLiteral("missing.cpp") << QStringLiteral("\x1b]133;A\x07$\x1b]133;B\x07%1") << false << true << true;
    QTest::newRow("ascii-art") << QStringLiteral(":cccccccccccccc;MMM.;cccccccccccccccc:") << QStringLiteral("%1") << false << false << true;
}

void TerminalLinksTest::fileLinks()
{
    QFETCH(QString, name);
    QFETCH(QString, pattern);
    QFETCH(bool, exists);
    QFETCH(bool, absolute);
    QFETCH(bool, hasDirectory);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path{directory.path() + QLatin1Char('/') + name};

    if (exists) {
        QFile file{path};
        QVERIFY(file.open(QIODevice::WriteOnly));
    }

    TerminalViewFixture fixture{{1280, 400}};
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    if (hasDirectory) {
        fixture.session.feed(QByteArray("\x1b]7;") + QUrl::fromLocalFile(directory.path()).toEncoded() + QByteArray("\x1b\\"));
        QCOMPARE(fixture.session.workingDirectory(), directory.path());
    } else {
        QVERIFY(fixture.session.workingDirectory().isEmpty());
    }

    fixture.session.feed(pattern.arg(absolute ? path : name).toUtf8());
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    const QUrl expected{absolute || (exists && hasDirectory) ? QUrl::fromLocalFile(path) : QUrl()};
    const auto links = fixture.view.links();
    QCOMPARE(links.size(), expected.isEmpty() ? 0 : 1);

    if (!expected.isEmpty()) {
        QCOMPARE(links.first().toMap().value(QStringLiteral("url")).toUrl(), expected);
    }

    const QPointF position{fixture.position(2.5)};
    QCOMPARE(fixture.hoveredLinkAt(position), expected);
    QSignalSpy activated{&fixture.view, &TerminalView::linkActivated};
    QMouseEvent press{QEvent::MouseButtonPress, position, position, Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier};
    QCoreApplication::sendEvent(&fixture.view, &press);
    QMouseEvent release{QEvent::MouseButtonRelease, position, position, Qt::LeftButton, Qt::NoButton, Qt::ControlModifier};
    QCoreApplication::sendEvent(&fixture.view, &release);
    QCOMPARE(activated.size(), expected.isEmpty() ? 0 : 1);

    if (!expected.isEmpty()) {
        QCOMPARE(activated.first().first().toUrl(), expected);
    }
}

// Explicit and detected links support hover lookup, and Ctrl-click emits the selected URL.
void TerminalLinksTest::linkHoverAndActivation()
{
    TerminalViewFixture fixture;
    fixture.session.feed("\x1b]8;;https://example.org/explicit\x07label\x1b]8;;\x07\r\nhttps://example.org/a_(b).");
    QTRY_COMPARE(fixture.hoveredLinkAt(fixture.position()), QUrl(QStringLiteral("https://example.org/explicit")));
    QCOMPARE(fixture.hoveredLinkAt(fixture.position(0.5, 1.5)), QUrl(QStringLiteral("https://example.org/a_(b)")));
    QHoverEvent hover{QEvent::HoverMove, fixture.position(), fixture.position(), fixture.position(1.5, 0.5), Qt::ControlModifier};
    QCoreApplication::sendEvent(&fixture.view, &hover);
    QCOMPARE(fixture.view.hoveredLink(), QUrl(QStringLiteral("https://example.org/explicit")));
    QSignalSpy activated{&fixture.view, &TerminalView::linkActivated};
    QMouseEvent press{QEvent::MouseButtonPress, fixture.position(), fixture.position(), Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier};
    QCoreApplication::sendEvent(&fixture.view, &press);
    QMouseEvent release{QEvent::MouseButtonRelease, fixture.position(), fixture.position(), Qt::LeftButton, Qt::NoButton, Qt::ControlModifier};
    QCoreApplication::sendEvent(&fixture.view, &release);
    QCOMPARE(activated.size(), 1);
    QCOMPARE(activated.first().first().toUrl(), QUrl(QStringLiteral("https://example.org/explicit")));
    QHoverEvent leave{QEvent::HoverLeave, fixture.position(), fixture.position(), fixture.position()};
    QCoreApplication::sendEvent(&fixture.view, &leave);
    QVERIFY(fixture.view.hoveredLink().isEmpty());
    QVERIFY(!fixture.session.isActive());
}

void TerminalLinksTest::markdownLinks_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<QUrl>("first");
    QTest::addColumn<QUrl>("second");

    const QUrl kde{QStringLiteral("https://kde.org/")};
    QTest::newRow("same-url") << QByteArray("[https://kde.org/](https://kde.org/)") << kde << kde;
    QTest::newRow("different-urls") << QByteArray("[https://kde.org](https://[::1]/a_(b))") << QUrl(QStringLiteral("https://kde.org"))
                                    << QUrl(QStringLiteral("https://[::1]/a_(b)"));
    QTest::newRow("adjacent-links") << QByteArray("[KDE](https://kde.org/)[Qt](https://qt.io/)") << kde << QUrl(QStringLiteral("https://qt.io/"));
}

// Each URL in raw Markdown can be opened separately.
void TerminalLinksTest::markdownLinks()
{
    QFETCH(QByteArray, text);
    QFETCH(QUrl, first);
    QFETCH(QUrl, second);

    TerminalViewFixture fixture;
    constexpr int columns = 20;
    fixture.view.setSize(fixture.view.sizeForGrid(columns, 4));
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    fixture.session.feed(text);
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    QSignalSpy opened{&fixture.view, &TerminalView::linkActivated};

    for (const auto offset : {text.indexOf("https://"), text.lastIndexOf("https://")}) {
        const auto point = fixture.position(offset % columns + 0.5, offset / columns + 0.5);
        QTest::mouseClick(&fixture.window, Qt::LeftButton, Qt::ControlModifier, point.toPoint());
    }

    QCOMPARE(opened.size(), 2);
    QCOMPARE(opened.at(0).first().toUrl(), first);
    QCOMPARE(opened.at(1).first().toUrl(), second);
    QCOMPARE(fixture.view.links().size(), first == second ? 1 : 2);
}

// A wrapped hyperlink stays separate from the URLs on either side.
void TerminalLinksTest::adjacentLinks()
{
    TerminalViewFixture fixture;
    fixture.view.setSize(fixture.view.sizeForGrid(20, 4));
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    fixture.session.feed(
        "https://kde.org/\x1b]8;;https://qt.io/\x07"
        "Documentation\x1b]8;;\x07https://kde.org/");
    const auto links = fixture.view.links();
    const QUrl kde{QStringLiteral("https://kde.org/")};
    const QUrl qt{QStringLiteral("https://qt.io/")};
    QCOMPARE(links.size(), 2);
    QCOMPARE(links.first().toMap().value(QStringLiteral("url")).toUrl(), kde);
    QCOMPARE(links.last().toMap().value(QStringLiteral("url")).toUrl(), qt);
    QCOMPARE(links.last().toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Documentation"));

    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    QCOMPARE(fixture.hoveredLinkAt(fixture.position()), kde);
    QCOMPARE(fixture.hoveredLinkAt(fixture.position(0.5, 1.5)), qt);
    QCOMPARE(fixture.hoveredLinkAt(fixture.position(10.5, 1.5)), kde);

    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, fixture.position().toPoint());
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("https://kde.org/"));
}

// A link inside a path takes precedence over the path.
void TerminalLinksTest::linksInsidePaths()
{
    TerminalViewFixture fixture;
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    fixture.session.feed(
        "'/tmp/one \x1b]8;;https://qt.io/\x07link\x1b]8;;\x07 two'\r\n"
        "/tmp/https://kde.org/");
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    QCOMPARE(fixture.view.links().size(), 2);
    QVERIFY(fixture.hoveredLinkAt(fixture.position(2.5)).isEmpty());
    QCOMPARE(fixture.hoveredLinkAt(fixture.position(11.5)), QUrl(QStringLiteral("https://qt.io/")));
    QVERIFY(fixture.hoveredLinkAt(fixture.position(1.5, 1.5)).isEmpty());
    QCOMPARE(fixture.hoveredLinkAt(fixture.position(6.5, 1.5)), QUrl(QStringLiteral("https://kde.org/")));
}

// Dragging back to the start of a selection doesn't open a link.
void TerminalLinksTest::dragBackToLink()
{
    TerminalViewFixture fixture;
    fixture.view.setRequireCtrlForLinks(false);
    fixture.session.feed("https://example.org");
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    QSignalSpy opened{&fixture.view, &TerminalView::linkActivated};
    const QPoint start{fixture.position(1.5).toPoint()};
    QTest::mousePress(&fixture.window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(&fixture.window, fixture.position(10.5).toPoint());
    QVERIFY(fixture.view.hasSelection());
    QTest::mouseMove(&fixture.window, start);
    QTest::mouseRelease(&fixture.window, Qt::LeftButton, Qt::NoModifier, start);
    QVERIFY(!fixture.view.hasSelection());
    QVERIFY(opened.isEmpty());
}

// Autoscrolling onto a link selects the whole label.
void TerminalLinksTest::wordSelectionWhileScrolling()
{
    TerminalViewFixture fixture;
    fixture.view.setSize(fixture.view.sizeForGrid(24, 4));
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    fixture.session.feed("one\r\nstart\r\nthree\r\nfour\r\nfive\r\n\x1b]8;;https://example.org\x07two words\x1b]8;;\x07 after");
    fixture.view.scrollTo(0);
    fixture.view.ensurePolished();

    const QPoint start{fixture.position(2.5, 1.5).toPoint()};
    const QPoint end{fixture.position(1.5, 4.2).toPoint()};
    QTest::mouseClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, start, 8);
    QTest::mousePress(&fixture.window, Qt::LeftButton, Qt::NoModifier, start, 8);
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("start"));
    QTest::mouseMove(&fixture.window, end);
    QTRY_COMPARE(fixture.view.selectedText(), QStringLiteral("start\nthree\nfour\nfive\ntwo words"));
    QTest::mouseRelease(&fixture.window, Qt::LeftButton, Qt::NoModifier, end);
}

// Word selection treats a link as a single word.
void TerminalLinksTest::linkSelection()
{
    TerminalViewFixture fixture;
    fixture.session.feed(
        "left \x1b]8;;https://example.org\x07two words\x1b]8;;\x07 right\r\n"
        "see https://example.org/a_(b).\r\n"
        "open '/tmp/path with spaces'");
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    const auto at = [&](int x, int y = 0) {
        return fixture.position(x + 0.5, y + 0.5).toPoint();
    };
    QTest::mouseClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, at(11), 8);
    QTest::mousePress(&fixture.window, Qt::LeftButton, Qt::NoModifier, at(11), 8);
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("two words"));
    QTest::mouseMove(&fixture.window, at(17));
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("two words right"));
    QTest::mouseMove(&fixture.window, at(9, 1));
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("two words right\nsee https://example.org/a_(b)"));
    QTest::mouseMove(&fixture.window, at(1));
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("left two words"));
    QTest::mouseRelease(&fixture.window, Qt::LeftButton, Qt::NoModifier, at(1));
    QTest::mouseClick(&fixture.window, Qt::LeftButton, Qt::ShiftModifier, at(9, 1));
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("two words right\nsee https://example.org/a_(b)"));

    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, at(9, 1));
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("https://example.org/a_(b)"));
    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, at(17, 2));
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("/tmp/path with spaces"));

    QTest::mouseClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, at(17), 8);
    QTest::mousePress(&fixture.window, Qt::LeftButton, Qt::NoModifier, at(17), 8);
    QTest::mouseMove(&fixture.window, at(11));
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("two words right"));
    QTest::mouseRelease(&fixture.window, Qt::LeftButton, Qt::NoModifier, at(11));
}

// Double-clicking a wrapped link also selects the part outside the viewport.
void TerminalLinksTest::linkSelectionAcrossViewport()
{
    TerminalViewFixture fixture;
    fixture.view.setSize(fixture.view.sizeForGrid(10, 2));
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    fixture.session.feed("left \x1b]8;;https://example.org\x07up front middle end\x1b]8;;\x07 right");
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, fixture.position(6.5, 0.5).toPoint());
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("up front middle end"));
    fixture.view.scrollTo(0);
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, fixture.position(8.5, 0.5).toPoint());
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("up front middle end"));

    fixture.view.scrollTo(1);
    fixture.session.feed("\r\nhttps://ab/path/to/file.");
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, fixture.position(2.5, 0.5).toPoint());
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("https://ab/path/to/file"));
}

// Links to the same URL can be selected independently.
void TerminalLinksTest::separateLinks()
{
    TerminalViewFixture fixture;
    fixture.view.setSize(fixture.view.sizeForGrid(10, 2));
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    fixture.session.feed(
        "head\r\n    \x1b]8;id=a;https://example.org\x07日本語\x1b]8;;\x07\r\n"
        "\x1b]8;id=b;https://example.org\x07Italiano\x1b]8;;\x07\r\ntail");
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, fixture.position(2.5, 0.5).toPoint());
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("Italiano"));

    fixture.view.scrollTo(0);
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, fixture.position(7.5, 1.5).toPoint());
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("日本語"));

    fixture.view.scrollLines(1);
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));
    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, fixture.position(2.5, 1.5).toPoint());
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("Italiano"));

    fixture.session.feed("\r\n\x1b]8;;https://example.org\x07one\x1b]8;;\x07\x1b[6C\x1b]8;;https://example.org\x07two words\x1b]8;;\x07\r\ntail");
    fixture.view.ensurePolished();
    fixture.view.scrollTo(1);
    fixture.view.ensurePolished();
    QTest::mouseDClick(&fixture.window, Qt::LeftButton, Qt::NoModifier, fixture.position(1.5, 0.5).toPoint());
    QCOMPARE(fixture.view.selectedText(), QStringLiteral("two words"));
}

// Part of a wrapped path or URL can't be opened as a file.
void TerminalLinksTest::clippedLinks()
{
    TerminalViewFixture fixture;
    fixture.view.setSize(fixture.view.sizeForGrid(10, 2));
    QVERIFY(QTest::qWaitForWindowExposed(&fixture.window));
    QVERIFY(QQuickTest::qWaitForPolish(&fixture.view));

    fixture.session.feed("'/tmp/file name/example.c'");
    fixture.view.scrollTo(0);
    fixture.view.ensurePolished();
    QVERIFY(fixture.hoveredLinkAt(fixture.position(2.5)).isEmpty());
    QVERIFY(fixture.view.links().isEmpty());

    fixture.session.feed("\r\nhttps://ab/path/to/file");
    fixture.view.ensurePolished();
    fixture.view.scrollTo(1);
    fixture.view.ensurePolished();
    QVERIFY(fixture.hoveredLinkAt(fixture.position(2.5)).isEmpty());
    QVERIFY(fixture.view.links().isEmpty());
}

int main(int argc, char **argv)
{
    QTemporaryDir configuration;

    if (!configuration.isValid()) {
        return 1;
    }

    qputenv("XDG_CONFIG_HOME", QFile::encodeName(configuration.path()));
    QGuiApplication application(argc, argv);
    KLocalizedString::setApplicationDomain("kwi");
    TerminalLinksTest test;

    return QTest::qExec(&test, argc, argv);
}

#include "terminallinkstest.moc"
