// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "PaneNode.h"
#include "TerminalSession.h"

#include <cmath>

namespace Kwi
{
PaneNode::PaneNode(TerminalSession *session)
    : m_session{session}
{
    session->setParent(this);
}

PaneNode::PaneNode(Qt::Orientation orientation, PaneNode *first, PaneNode *second)
    : m_first{first}
    , m_second{second}
    , m_orientation{orientation}
{
    first->setParent(this);
    second->setParent(this);
}

PaneNode *PaneNode::parentNode() const
{
    return qobject_cast<PaneNode *>(parent());
}

PaneNode *PaneNode::first() const
{
    return m_first;
}

PaneNode *PaneNode::second() const
{
    return m_second;
}

Qt::Orientation PaneNode::orientation() const
{
    return m_orientation;
}

qreal PaneNode::ratio() const
{
    return m_ratio;
}

void PaneNode::setRatio(qreal newRatio)
{
    if (!std::isfinite(newRatio) || newRatio <= 0 || newRatio >= 1 || qFuzzyCompare(m_ratio, newRatio)) {
        return;
    }

    m_ratio = newRatio;

    Q_EMIT ratioChanged();
}

TerminalSession *PaneNode::session() const
{
    return m_session;
}

QList<TerminalSession *> PaneNode::sessions() const
{
    QList<TerminalSession *> result;
    forEachLeaf([&result](const PaneNode *pane) {
        result.append(pane->session());
    });

    return result;
}

bool PaneNode::anySession(bool (TerminalSession::*predicate)() const) const
{
    return m_session ? (m_session->*predicate)() : m_first->anySession(predicate) || m_second->anySession(predicate);
}

int PaneNode::leafCount() const
{
    return m_session ? 1 : m_first->leafCount() + m_second->leafCount();
}

PaneNode *PaneNode::leafAt(int index)
{
    if (index < 0) {
        return nullptr;
    }

    if (m_session) {
        return index == 0 ? this : nullptr;
    }

    const int firstCount{m_first->leafCount()};

    return index < firstCount ? m_first->leafAt(index) : m_second->leafAt(index - firstCount);
}

int PaneNode::leafIndex() const
{
    int index{0};
    const auto *node = this;

    while (const auto *parent = node->parentNode()) {
        if (node == parent->second()) {
            index += parent->first()->leafCount();
        }

        node = parent;
    }

    return index;
}

QRectF PaneNode::normalizedGeometry() const
{
    QRectF result{0, 0, 1, 1};
    const auto *node = this;

    while (const auto *parent = node->parentNode()) {
        const bool isFirst{node == parent->first()};
        const qreal fraction{isFirst ? parent->ratio() : 1 - parent->ratio()};
        const qreal offset{isFirst ? 0 : parent->ratio()};

        if (parent->orientation() == Qt::Horizontal) {
            result.setRect(result.x() * fraction + offset, result.y(), result.width() * fraction, result.height());
        } else {
            result.setRect(result.x(), result.y() * fraction + offset, result.width(), result.height() * fraction);
        }

        node = parent;
    }

    return result;
}

int PaneNode::weight(Qt::Orientation axis) const
{
    return m_session || m_orientation != axis ? 1 : m_first->weight(axis) + m_second->weight(axis);
}

void PaneNode::equalize()
{
    if (m_session) {
        return;
    }

    const int firstWeight{m_first->weight(m_orientation)};
    const int secondWeight{m_second->weight(m_orientation)};
    setRatio(qreal(firstWeight) / (firstWeight + secondWeight));
    m_first->equalize();
    m_second->equalize();
}
}
