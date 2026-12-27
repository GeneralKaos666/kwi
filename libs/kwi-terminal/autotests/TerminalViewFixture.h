// SPDX-FileCopyrightText: 2026 Eike Hein <hein@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#pragma once

#include "Session.h"
#include "TerminalView.h"

#include <QCoreApplication>
#include <QEvent>
#include <QHoverEvent>
#include <QPointF>
#include <QQuickWindow>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QUrl>

class TerminalViewFixture
{
public:
    explicit TerminalViewFixture(QSize size = {640, 400})
    {
        window.resize(size);
        view.setSize(QSizeF{size});
        view.setSession(&session);
        origin = view.inputMethodQuery(Qt::ImCursorRectangle).toRectF().topLeft();
        window.show();
        view.forceActiveFocus();
    }

    QPointF position(qreal column = 0.5, qreal row = 0.5) const
    {
        const QSizeF cell{view.inputMethodQuery(Qt::ImCursorRectangle).toRectF().size()};

        return origin + QPointF(column * cell.width(), row * cell.height());
    }

    QUrl hoveredLinkAt(QPointF point)
    {
        QHoverEvent event{QEvent::HoverMove, point, point, point, Qt::ControlModifier};
        QCoreApplication::sendEvent(&view, &event);

        return view.hoveredLink();
    }

    QPointF origin;
    Kwi::Session session;
    QQuickWindow window;
    Kwi::TerminalView view{window.contentItem()};
};
