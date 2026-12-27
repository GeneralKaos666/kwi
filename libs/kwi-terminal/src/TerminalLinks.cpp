// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include "Session.h"
#include "TerminalLinks_p.h"
#include <Frame.h>
#include <Terminal.h>

#include <QChar>
#include <QDir>
#include <QFileInfo>
#include <QLatin1Char>
#include <QLatin1String>
#include <QRect>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringView>
#include <QVariantMap>
#include <QVector>
#include <optional>

namespace Kwi::TerminalLinks
{
namespace
{
struct TextLink {
    qsizetype start{0};
    QUrl url;
    QString label;
};

QString trimLinkPunctuation(QString text)
{
    while (!text.isEmpty()) {
        const QChar last{text.back()};

        if (QStringLiteral(".,;:!?").contains(last) || (last == QLatin1Char(')') && text.count(last) > text.count(QLatin1Char('(')))
            || (last == QLatin1Char(']') && text.count(last) > text.count(QLatin1Char('[')))
            || (last == QLatin1Char('}') && text.count(last) > text.count(QLatin1Char('{')))) {
            text.chop(1);
        } else {
            break;
        }
    }

    return text;
}

qsizetype urlEnd(QStringView line, qsizetype start)
{
    QString closingBrackets;

    for (qsizetype i{start}; i < line.size(); ++i) {
        const QChar ch{line.at(i)};

        if (ch.isSpace() || QStringLiteral("<>\"'").contains(ch)) {
            return i;
        }

        if (QStringLiteral("([{").contains(ch)) {
            closingBrackets.append(ch.mirroredChar());
        } else if (QStringLiteral(")]}").contains(ch)) {
            if (!closingBrackets.endsWith(ch)) {
                return i;
            }

            closingBrackets.chop(1);
        }
    }

    return line.size();
}

QUrl fileLink(QString path, const QString &directory)
{
    static const QRegularExpression location(QStringLiteral(R"(:[0-9]+(?::[0-9]+)?$)"));
    path.remove(location);

    if (path.startsWith(QLatin1String("~/"))) {
        path.replace(0, 1, QDir::homePath());
    }

    // Qt also treats ':' as absolute, but terminal paths refer to the filesystem.
    if (!path.startsWith(QLatin1Char('/'))) {
        if (directory.isEmpty()) {
            return {};
        }

        path.prepend(directory.endsWith(QLatin1Char('/')) ? directory : directory + QLatin1Char('/'));
        const QFileInfo info{path};

        if (!info.isFile() && !info.isDir()) {
            return {};
        }
    }

    return QUrl::fromLocalFile(path);
}

struct LinkBounds {
    bool clippedStart{false};
    bool clippedEnd{false};
    bool interrupted{false};
};

QVector<TextLink> textLinks(const QString &line, const QString &directory, LinkBounds bounds, std::optional<qsizetype> position)
{
    static const QRegularExpression paths(QStringLiteral(R"re("([^"]+)"|'([^']+)'|([^\s<>"']+))re"));
    static const QRegularExpression urls(
        QStringLiteral(
            R"((\b(?:[a-z][a-z0-9+.-]*://|www\.)|mailto:)[^\s<>"'()\[\]{}]*|[a-z0-9.!#$%&*+/=?^_{}|~-]+@[a-z0-9](?:[a-z0-9.-]*[a-z0-9])?\.[a-z]{2,63})"),
        QRegularExpression::CaseInsensitiveOption);

    const auto clipped = [&](qsizetype start, qsizetype end) {
        return (bounds.clippedStart && start == 0) || (bounds.clippedEnd && end == line.size());
    };

    // Don't turn the visible parts of a quoted path into separate file links.
    const bool partialQuote =
        (bounds.clippedStart || bounds.clippedEnd || bounds.interrupted) && (line.count(QLatin1Char('"')) % 2 || line.count(QLatin1Char('\'')) % 2);
    QVector<TextLink> result;
    auto tokens = paths.globalMatch(line);

    while (tokens.hasNext()) {
        const auto token = tokens.next();
        const int capture{token.capturedStart(1) >= 0 ? 1 : token.capturedStart(2) >= 0 ? 2 : 3};
        const qsizetype start{token.capturedStart(capture)};
        const auto text = token.capturedView(capture);
        const bool quoted{capture != 3};

        if (position && *position < start)
            break;

        if (position && *position >= start + text.size())
            continue;

        // A Markdown link can contain two URLs. Neither is part of a file path.
        auto matches = urls.globalMatchView(text);

        if (!matches.hasNext()) {
            if (partialQuote || (!quoted && clipped(start, token.capturedEnd())))
                continue;

            const QString label{quoted ? text.toString() : trimLinkPunctuation(text.toString())};

            if (label.isEmpty() || (position && *position >= start + label.size()))
                continue;

            const auto url = fileLink(label, directory);

            if (!url.isEmpty())
                result.append({start, url, label});

            continue;
        }

        qsizetype end{0};

        while (matches.hasNext()) {
            const auto match = matches.next();
            const qsizetype from{match.capturedStart()};
            const qsizetype linkStart{start + from};

            if (from < end)
                continue;

            if (position && *position < linkStart)
                break;

            const qsizetype prefixLength{match.capturedLength(1)};
            end = prefixLength > 0 ? urlEnd(text, match.capturedEnd()) : match.capturedEnd();

            if ((position && *position >= start + end) || clipped(linkStart, start + end))
                continue;

            const QString label{trimLinkPunctuation(text.sliced(from, end - from).toString())};

            if (label.size() <= prefixLength || (position && *position >= linkStart + label.size()))
                continue;

            const QUrl url{label.startsWith(QLatin1String("www."), Qt::CaseInsensitive) ? QStringLiteral("https://") + label
                               : label.contains(QLatin1Char(':'))                       ? label
                                                                                        : QStringLiteral("mailto:") + label,
                           QUrl::StrictMode};

            if (url.isValid() && !url.scheme().isEmpty())
                result.append({linkStart, url, label});
        }
    }

    return result;
}

enum class LinkPurpose {
    Activation,
    Selection,
    List,
};

struct LinkSpan {
    int first{0};
    int end{0};
    bool hyperlink{false};
    QVector<TextLink> links;
};

LinkSpan linkSpan(const GhosttyQt::Frame &frame, const Session &session, int index, LinkPurpose purpose)
{
    const bool lookup{purpose != LinkPurpose::List};
    const int columns{frame.columns};
    const int size{int(frame.rows.size()) * columns};
    const auto cellAt = [&](int i) -> const GhosttyQt::Cell & {
        return frame.rows[i / columns][i % columns];
    };
    const auto continues = [&](int i) {
        return i % columns != 0 || frame.rowWrapped.at(i / columns - 1);
    };
    const auto linkAt = [&](int i) {
        return frame.rowHasLinks.at(i / columns) ? session.terminal()->linkAt(frame.glyphStart({i % columns, i / columns})) : QString();
    };
    const auto uri = linkAt(index);
    const auto sameSpan = [&](int i) {
        return (!uri.isEmpty() || cellAt(i).prompt == cellAt(index).prompt) && linkAt(i) == uri;
    };

    int first{index};

    while (lookup && first > 0 && continues(first) && sameSpan(first - 1))
        --first;

    int end{index + 1};

    while (end < size && continues(end) && sameSpan(end))
        ++end;

    QString text;
    std::optional<qsizetype> offset;

    if (!lookup || uri.isEmpty()) {
        for (int i{first}; i < end; ++i) {
            const auto &cell = cellAt(i);

            if (lookup && i == index)
                offset = text.size();

            if (cell.width)
                text += cell.text.isEmpty() ? QStringLiteral(" ") : cell.text;
        }
    }

    if (!uri.isEmpty()) {
        const QUrl link{uri, QUrl::StrictMode};

        if (!link.isValid() || link.scheme().isEmpty())
            return {first, end, true, {}};

        return {first, end, true, {{0, link, text}}};
    }

    if (QStringView{text}.trimmed().isEmpty())
        return {first, end, false, {}};

    // Don't open a link if its start is offscreen. We can still select the text.
    const LinkBounds bounds{
        .clippedStart = purpose != LinkPurpose::Selection && first == 0 && frame.firstRowContinuation,
        .clippedEnd = end == size && frame.rowWrapped.last(),
        .interrupted = (first > 0 && continues(first) && !linkAt(first - 1).isEmpty()) || (end < size && continues(end) && !linkAt(end).isEmpty()),
    };

    return {first, end, false, textLinks(text, session.workingDirectory(), bounds, offset)};
}

QUrl linkAtCell(const Session &session, const GhosttyQt::Frame &frame, QPoint cell, QRegion *cells, LinkPurpose purpose)
{
    if (cell.x() < 0 || cell.y() < 0 || cell.y() >= frame.rows.size() || cell.x() >= frame.columns)
        return {};

    cell = frame.glyphStart(cell);
    const int columns{frame.columns};
    const int index{cell.y() * columns + cell.x()};
    const auto span = linkSpan(frame, session, index, purpose);

    if (span.links.isEmpty())
        return {};

    const auto &match = span.links.first();

    if (!cells)
        return match.url;

    int first{span.first};
    int end{span.end};

    if (!span.hyperlink) {
        qsizetype start{0};

        for (int i{first}; i < span.end; ++i) {
            const auto &entry = frame.rows[i / columns][i % columns];

            if (!entry.width)
                continue;

            if (start <= match.start)
                first = i;

            start += qMax(qsizetype(1), entry.text.size());

            if (start >= match.start + match.label.size()) {
                end = i + entry.width;
                break;
            }
        }
    }

    while (first < end) {
        const int x{first % columns};
        const int width{qMin(columns - x, end - first)};
        *cells += QRect(x, first / columns, width, 1);
        first += width;
    }

    return match.url;
}
}

QUrl at(const Session &session, const GhosttyQt::Frame &frame, QPoint cell, QRegion *cells)
{
    return linkAtCell(session, frame, cell, cells, LinkPurpose::Activation);
}

QRegion selectionAt(const Session &session, const GhosttyQt::Frame &frame, QPoint cell)
{
    QRegion cells;
    linkAtCell(session, frame, cell, &cells, LinkPurpose::Selection);

    return cells;
}

QVariantList visible(const Session &session, const GhosttyQt::Frame &frame)
{
    QVariantList links;
    QSet<QString> seen;

    for (int i{0}; i < frame.rows.size() * frame.columns;) {
        const auto span = linkSpan(frame, session, i, LinkPurpose::List);
        i = span.end;

        for (const auto &link : span.links) {
            const QString key{link.url.toString(QUrl::FullyEncoded)};

            if (seen.contains(key))
                continue;

            seen.insert(key);
            const auto label = link.label.trimmed();
            links.append(QVariantMap{{QStringLiteral("url"), link.url}, {QStringLiteral("label"), label.isEmpty() ? key : label}});
        }
    }

    return links;
}
}
