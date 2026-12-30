// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include "TerminalColors.h"

#include <QByteArray>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QIODevice>
#include <QObject>
#include <QPalette>
#include <QString>
#include <QStringView>
#include <QTemporaryDir>
#include <QTest>
#include <QtEnvironmentVariables>

class TerminalColorsTest : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

private Q_SLOTS:
    void initTestCase();
    void loadsKonsoleColors();
    void loadsCursorColors();
    void selectionColors();

private:
    void writeScheme(const QByteArray &entries);

    QTemporaryDir m_directory;
    QString m_path;
};

void TerminalColorsTest::initTestCase()
{
    QVERIFY(m_directory.isValid());
    QVERIFY(qputenv("XDG_DATA_HOME", QFile::encodeName(m_directory.path())));
    QVERIFY(QDir{m_directory.path()}.mkpath(QStringLiteral("kwi/color-schemes")));
    m_path = m_directory.filePath(QStringLiteral("kwi/color-schemes/test.colorscheme"));
}

void TerminalColorsTest::writeScheme(const QByteArray &entries)
{
    QFile file{m_path};
    QVERIFY(file.open(QIODevice::WriteOnly));
    const QByteArray contents = "[Foreground]\nColor=17,34,51\n[Background]\nColor=0,0,0\n" + entries;
    QCOMPARE(file.write(contents), contents.size());
}

// Color schemes load correctly without a GUI application.
void TerminalColorsTest::loadsKonsoleColors()
{
    writeScheme("[Color1]\nColor=201,34,56\n");
    const auto palette = Kwi::loadTerminalPaletteFile(m_path);
    QVERIFY(palette);
    QCOMPARE(palette->colors.foreground, QColor(17, 34, 51));
    QCOMPARE(palette->colors.background, QColor(0, 0, 0));
    QCOMPARE(palette->colors.ansi.at(1), qRgb(201, 34, 56));
}

// Cursor colors are optional and unset when the scheme has no cursor groups.
void TerminalColorsTest::loadsCursorColors()
{
    writeScheme("[Cursor]\nColor=255,136,0\n[CursorText]\nColor=0,17,34\n");
    const auto withCursor = Kwi::loadTerminalPaletteFile(m_path);
    QVERIFY(withCursor);
    QCOMPARE(withCursor->colors.cursor, QColor(255, 136, 0));
    QCOMPARE(withCursor->colors.cursorText, QColor(0, 17, 34));

    writeScheme({});
    const auto withoutCursor = Kwi::loadTerminalPaletteFile(m_path);
    QVERIFY(withoutCursor);
    QVERIFY(!withoutCursor->colors.cursor.isValid());
    QVERIFY(!withoutCursor->colors.cursorText.isValid());
}

// Each selection color follows the desktop until the scheme overrides it.
void TerminalColorsTest::selectionColors()
{
    constexpr QStringView id{u"imported:test.colorscheme"};
    QPalette palette;
    palette.setColor(QPalette::Active, QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Active, QPalette::Highlight, Qt::blue);
    palette.setCurrentColorGroup(QPalette::Inactive);

    writeScheme({});
    const auto scheme = Kwi::loadTerminalPalette(id, palette);
    QVERIFY(scheme);
    QVERIFY(!scheme->colors.selectionForeground.isValid());
    QVERIFY(!scheme->colors.selectionBackground.isValid());
    auto colors = Kwi::terminalColors(id, palette);
    QCOMPARE(colors.selectionForeground, QColor(Qt::white));
    QCOMPARE(colors.selectionBackground, QColor(Qt::blue));

    writeScheme("[SelectionForeground]\nColor=255,255,255\n");
    colors = Kwi::terminalColors(id, palette);
    QCOMPARE(colors.selectionForeground, QColor(Qt::white));

    palette.setColor(QPalette::Active, QPalette::HighlightedText, Qt::black);
    palette.setColor(QPalette::Active, QPalette::Highlight, Qt::yellow);
    colors = Kwi::terminalColors(id, palette);
    QCOMPARE(colors.selectionForeground, QColor(Qt::white));
    QCOMPARE(colors.selectionBackground, QColor(Qt::yellow));

    writeScheme("[SelectionBackground]\nColor=252,232,195\n");
    colors = Kwi::terminalColors(id, palette);
    QCOMPARE(colors.selectionForeground, QColor(Qt::black));
    QCOMPARE(colors.selectionBackground, QColor(252, 232, 195));

    writeScheme("[SelectionForeground]\nColor=invalid\n");
    QVERIFY(!Kwi::loadTerminalPaletteFile(m_path));
}

QTEST_GUILESS_MAIN(TerminalColorsTest)

#include "terminalcolorstest.moc"
