// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "TerminalTab.h"
#include "PaneNode.h"
#include "TerminalSession.h"

#include "TitleFormat_p.h"

#include <KLocalizedString>
#include <QPointF>
#include <QRectF>

#include <cmath>
#include <limits>
#include <utility>

namespace
{
bool validEdge(Qt::Edge edge)
{
    return edge == Qt::LeftEdge || edge == Qt::RightEdge || edge == Qt::TopEdge || edge == Qt::BottomEdge;
}

bool before(Qt::Edge edge)
{
    return edge == Qt::LeftEdge || edge == Qt::TopEdge;
}

Qt::Orientation orientation(Qt::Edge edge)
{
    return edge == Qt::LeftEdge || edge == Qt::RightEdge ? Qt::Horizontal : Qt::Vertical;
}
}

namespace Kwi
{
TerminalTab::TerminalTab(TerminalSession *session, QObject *parent)
    : QAbstractListModel{parent}
{
    connect(this, &TerminalTab::currentSessionChanged, this, &TerminalTab::iconNameChanged);
    connect(this, &TerminalTab::rootChanged, this, &TerminalTab::iconNameChanged);
    connect(this, &TerminalTab::currentSessionChanged, this, &TerminalTab::statusChanged);
    connect(this, &TerminalTab::rootChanged, this, &TerminalTab::statusChanged);

    if (session) {
        m_root = new PaneNode(session);
        m_root->setParent(this);
        m_currentSession = session;
        connectSession(session);
    }
}

int TerminalTab::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : paneCount();
}

QVariant TerminalTab::data(const QModelIndex &index, int role) const
{
    if (!m_root || !index.isValid() || index.column() != 0) {
        return {};
    }

    auto *pane = m_root->leafAt(index.row());

    if (!pane) {
        return {};
    }

    switch (role) {
    case PaneRole:
        return QVariant::fromValue(pane);
    case SessionRole:
        return QVariant::fromValue(pane->session());
    default:
        return {};
    }
}

QHash<int, QByteArray> TerminalTab::roleNames() const
{
    return {{PaneRole, "pane"}, {SessionRole, "session"}};
}

PaneNode *TerminalTab::root() const
{
    return m_root;
}

TerminalSession *TerminalTab::currentSession() const
{
    return m_currentSession;
}

void TerminalTab::setCurrentSession(TerminalSession *session)
{
    if (session == m_currentSession || (session && !paneForSession(session)) || (!session && m_root)) {
        return;
    }

    m_currentSession = session;
    setMaximized(false);

    Q_EMIT currentSessionChanged();
    Q_EMIT titleChanged();
}

TerminalSession *TerminalTab::statusSession() const
{
    if (!m_root || !m_currentSession) {
        return m_currentSession;
    }

    auto *best = m_currentSession;
    m_root->forEachLeaf([&best](const PaneNode *pane) {
        auto *session = pane->session();

        if (session->statusPriority() > best->statusPriority()) {
            best = session;
        }
    });

    return best;
}

QString TerminalTab::iconName() const
{
    if (attention()) {
        return QStringLiteral("notifications");
    }

    return m_currentSession ? m_currentSession->iconNameForStatus(*statusSession()) : QString{};
}

QString TerminalTab::statusSummary() const
{
    return statusText(false);
}

QString TerminalTab::statusDescription() const
{
    return statusText(true);
}

QString TerminalTab::statusText(bool detailed) const
{
    auto *session = statusSession();

    if (!session) {
        return {};
    }

    const QString text = detailed ? session->statusDescription() : session->statusSummary();

    if (session != m_currentSession) {
        return i18nc("@info:tooltip %1 is the pane number and %2 the program status", "Pane %1: %2", indexOf(session) + 1, text);
    }

    return text;
}

int TerminalTab::paneCount() const
{
    return m_root ? m_root->leafCount() : 0;
}

bool TerminalTab::maximized() const
{
    return m_maximized;
}

void TerminalTab::setMaximized(bool enabled)
{
    enabled = enabled && paneCount() > 1;

    if (m_maximized == enabled) {
        return;
    }

    m_maximized = enabled;

    Q_EMIT maximizedChanged();
}

QString TerminalTab::title() const
{
    return m_customTitle.isEmpty() && m_currentSession ? m_currentSession->title() : m_customTitle;
}

QString TerminalTab::customTitle() const
{
    return m_customTitle;
}

void TerminalTab::setCustomTitle(const QString &newTitle)
{
    QString cleaned{newTitle.simplified().left(128)};
    sanitizeTitle(cleaned);

    if (m_customTitle == cleaned) {
        return;
    }

    m_customTitle = cleaned;

    Q_EMIT titleChanged();
}

bool TerminalTab::attention() const
{
    return m_root && m_root->anySession(&TerminalSession::attention);
}

bool TerminalTab::hasUnreadOutput() const
{
    return m_root && m_root->anySession(&TerminalSession::hasUnreadOutput);
}

QList<TerminalSession *> TerminalTab::sessions() const
{
    return m_root ? m_root->sessions() : QList<TerminalSession *>{};
}

TerminalSession *TerminalTab::sessionAt(int index) const
{
    const auto *pane = m_root ? m_root->leafAt(index) : nullptr;

    return pane ? pane->session() : nullptr;
}

PaneNode *TerminalTab::paneForSession(TerminalSession *session) const
{
    auto *pane = session ? qobject_cast<PaneNode *>(session->parent()) : nullptr;
    auto *ancestor = pane;

    while (ancestor && ancestor->parentNode()) {
        ancestor = ancestor->parentNode();
    }

    return ancestor == m_root ? pane : nullptr;
}

int TerminalTab::indexOf(TerminalSession *session) const
{
    const auto *pane = paneForSession(session);

    return pane ? pane->leafIndex() : -1;
}

bool TerminalTab::splitPane(TerminalSession *target, TerminalSession *session, Qt::Edge edge)
{
    auto *targetPane = paneForSession(target);

    if (!session || qobject_cast<PaneNode *>(session->parent()) || !validEdge(edge) || ((m_root || target) && !targetPane)) {
        return false;
    }

    if (target) {
        session->setInitialTitle(target->title());
    }

    insertSubtree(new PaneNode(session), targetPane, edge);

    return true;
}

PaneNode *TerminalTab::takePane(TerminalSession *session)
{
    auto *pane = paneForSession(session);

    if (!pane) {
        return nullptr;
    }

    const int row{pane->leafIndex()};
    beginRemoveRows({}, row, row);
    detachNode(pane);
    endRemoveRows();
    disconnect(session, nullptr, this, nullptr);

    if (m_currentSession == session) {
        setCurrentSession(sessionAt(qMin(row, paneCount() - 1)));
    }

    notifyContentsChanged();

    return pane;
}

PaneNode *TerminalTab::takeRoot()
{
    if (!m_root) {
        return nullptr;
    }

    const auto entries = sessions();
    beginRemoveRows({}, 0, entries.size() - 1);
    auto *subtree = std::exchange(m_root, nullptr);
    subtree->setParent(nullptr);
    endRemoveRows();

    for (const auto *session : entries) {
        disconnect(session, nullptr, this, nullptr);
    }

    setCurrentSession(nullptr);
    notifyContentsChanged();

    return subtree;
}

bool TerminalTab::insertPane(PaneNode *subtree, TerminalSession *target, Qt::Edge edge)
{
    auto *targetPane = paneForSession(target);

    if (!subtree || subtree->parent() || !validEdge(edge) || ((m_root || target) && !targetPane)) {
        return false;
    }

    insertSubtree(subtree, targetPane, edge);

    return true;
}

void TerminalTab::insertSubtree(PaneNode *subtree, PaneNode *target, Qt::Edge edge)
{
    const auto entries = subtree->sessions();
    const int row{target ? target->leafIndex() + (before(edge) ? 0 : 1) : 0};
    beginInsertRows({}, row, row + entries.size() - 1);

    if (target) {
        splitNode(target, subtree, edge);
    } else {
        m_root = subtree;
        subtree->setParent(this);
    }

    endInsertRows();

    for (auto *session : entries) {
        connectSession(session);
    }

    setCurrentSession(entries.first());
    notifyContentsChanged();
}

bool TerminalTab::movePane(TerminalSession *session, TerminalSession *target, Qt::Edge edge)
{
    auto *sourcePane = paneForSession(session);
    auto *targetPane = paneForSession(target);

    if (!sourcePane || !targetPane || sourcePane == targetPane || !validEdge(edge)) {
        return false;
    }

    const int sourceRow{sourcePane->leafIndex()};
    const int insertionRow{targetPane->leafIndex() + (before(edge) ? 0 : 1)};
    const int destinationRow{insertionRow - (sourceRow < insertionRow ? 1 : 0)};
    const bool rowMoved{sourceRow != destinationRow};

    if (rowMoved) {
        beginMoveRows({}, sourceRow, sourceRow, {}, insertionRow);
    }

    detachNode(sourcePane);
    splitNode(targetPane, sourcePane, edge);

    if (rowMoved) {
        endMoveRows();
    }

    setMaximized(false);

    Q_EMIT rootChanged();

    return true;
}

void TerminalTab::focusPane(Qt::Edge edge)
{
    const auto *active = paneForSession(m_currentSession);

    if (!validEdge(edge) || !active) {
        return;
    }

    const QRectF current{active->normalizedGeometry()};
    const bool horizontal{orientation(edge) == Qt::Horizontal};
    const qreal currentCenter{horizontal ? current.center().x() : current.center().y()};
    TerminalSession *nearest{nullptr};
    qreal nearestDistance{std::numeric_limits<qreal>::max()};

    m_root->forEachLeaf([&](const PaneNode *pane) {
        if (pane == active) {
            return;
        }

        const QRectF candidate{pane->normalizedGeometry()};
        const qreal candidateCenter{horizontal ? candidate.center().x() : candidate.center().y()};
        const bool overlaps{horizontal ? candidate.bottom() > current.top() && candidate.top() < current.bottom()
                                       : candidate.right() > current.left() && candidate.left() < current.right()};

        if (!overlaps || (before(edge) ? candidateCenter >= currentCenter : candidateCenter <= currentCenter)) {
            return;
        }

        const QPointF delta{candidate.center() - current.center()};
        const qreal distance{delta.x() * delta.x() + delta.y() * delta.y()};

        if (distance < nearestDistance) {
            nearest = pane->session();
            nearestDistance = distance;
        }
    });

    if (nearest) {
        setCurrentSession(nearest);
    }
}

void TerminalTab::cyclePane(bool backwards)
{
    const int count{paneCount()};

    if (count > 1) {
        setCurrentSession(sessionAt((indexOf(m_currentSession) + (backwards ? count - 1 : 1)) % count));
    }
}

void TerminalTab::resizePane(Qt::Edge edge, qreal amount)
{
    if (!validEdge(edge) || !std::isfinite(amount) || amount <= 0) {
        return;
    }

    auto *node = paneForSession(m_currentSession);

    while (node && node->parentNode()) {
        auto *parent = node->parentNode();

        if (parent->orientation() == orientation(edge)) {
            parent->setRatio(parent->ratio() + (before(edge) ? -amount : amount));
            setMaximized(false);

            return;
        }

        node = parent;
    }
}

void TerminalTab::equalize()
{
    if (m_root) {
        m_root->equalize();
    }
}

void TerminalTab::connectSession(TerminalSession *session)
{
    connect(session, &TerminalSession::titleChanged, this, [this, session] {
        if (session == m_currentSession && m_customTitle.isEmpty()) {
            Q_EMIT titleChanged();
        }
    });
    connect(session, &TerminalSession::iconNameChanged, this, &TerminalTab::iconNameChanged);
    connect(session, &TerminalSession::statusChanged, this, &TerminalTab::statusChanged);
    connect(session, &TerminalSession::attentionChanged, this, &TerminalTab::attentionChanged);
    connect(session, &TerminalSession::unreadOutputChanged, this, &TerminalTab::unreadOutputChanged);
}

void TerminalTab::replaceNode(const PaneNode *node, PaneNode *replacement, PaneNode *parent)
{
    if (parent) {
        if (parent->m_first == node) {
            parent->m_first = replacement;
        } else {
            parent->m_second = replacement;
        }
    } else {
        m_root = replacement;
    }

    if (replacement) {
        replacement->setParent(parent ? static_cast<QObject *>(parent) : this);
    }

    if (parent) {
        Q_EMIT parent->childrenChanged();
    }
}

void TerminalTab::detachNode(PaneNode *node)
{
    auto *parent = node->parentNode();
    node->setParent(nullptr);

    if (parent) {
        auto *sibling = parent->first() == node ? parent->second() : parent->first();
        replaceNode(parent, sibling, parent->parentNode());
        delete parent;
    } else {
        m_root = nullptr;
    }
}

void TerminalTab::splitNode(PaneNode *target, PaneNode *subtree, Qt::Edge edge)
{
    auto *parent = target->parentNode();
    auto *branch = new PaneNode(orientation(edge), before(edge) ? subtree : target, before(edge) ? target : subtree);
    replaceNode(target, branch, parent);
}

void TerminalTab::notifyContentsChanged()
{
    setMaximized(false);

    Q_EMIT rootChanged();
    Q_EMIT paneCountChanged();
    Q_EMIT attentionChanged();
    Q_EMIT unreadOutputChanged();
}
}
