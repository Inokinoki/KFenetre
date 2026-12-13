/*
    SPDX-FileCopyrightText: 2026 KFenetre contributors

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

// Windows stand-in for LayerShellQt::Window (the Wayland layer-shell API plasmashell uses to
// place panels and the desktop). It keeps the same API so plasmashell's panel placement code
// compiles unchanged; the AppBar backend (SHAppBarMessage, ABM_NEW/ABM_SETPOS) applies it.

#pragma once

#include <QMargins>
#include <QObject>
#include <QPointer>
#include <QScreen>
#include <QSize>
#include <QString>
#include <QWindow>

namespace LayerShellQt
{
class Window : public QObject
{
    Q_OBJECT
public:
    enum Anchor {
        AnchorNone = 0,
        AnchorTop = 1,
        AnchorBottom = 2,
        AnchorLeft = 4,
        AnchorRight = 8,
    };
    Q_DECLARE_FLAGS(Anchors, Anchor)
    Q_FLAG(Anchors)

    enum KeyboardInteractivity {
        KeyboardInteractivityNone = 0,
        KeyboardInteractivityExclusive,
        KeyboardInteractivityOnDemand,
    };
    Q_ENUM(KeyboardInteractivity)

    enum Layer {
        LayerBackground = 0,
        LayerBottom,
        LayerTop,
        LayerOverlay,
    };
    Q_ENUM(Layer)

    /// Returns the Window helper for `window`, creating it on first use.
    static Window *get(QWindow *window)
    {
        if (auto *existing = window->findChild<Window *>(QString(), Qt::FindDirectChildrenOnly)) {
            return existing;
        }
        return new Window(window);
    }

    void setAnchors(Anchors anchors)
    {
        m_anchors = anchors;
        Q_EMIT placementChanged();
    }
    Anchors anchors() const
    {
        return m_anchors;
    }

    void setExclusiveZone(int zone)
    {
        m_exclusiveZone = zone;
        Q_EMIT placementChanged();
    }
    int exclusionZone() const
    {
        return m_exclusiveZone;
    }

    void setExclusiveEdge(Anchor edge)
    {
        m_exclusiveEdge = edge;
        Q_EMIT placementChanged();
    }
    Anchor exclusiveEdge() const
    {
        return m_exclusiveEdge;
    }

    void setMargins(const QMargins &margins)
    {
        m_margins = margins;
        Q_EMIT placementChanged();
    }
    QMargins margins() const
    {
        return m_margins;
    }

    void setDesiredSize(const QSize &size)
    {
        m_desiredSize = size;
        Q_EMIT placementChanged();
    }
    QSize desiredSize() const
    {
        return m_desiredSize;
    }

    void setScreen(QScreen *screen)
    {
        m_screen = screen;
        Q_EMIT placementChanged();
    }
    QScreen *screen() const
    {
        return m_screen;
    }

    void setScope(const QString &scope)
    {
        m_scope = scope;
    }
    QString scope() const
    {
        return m_scope;
    }

    void setLayer(Layer layer)
    {
        m_layer = layer;
        Q_EMIT placementChanged();
    }
    Layer layer() const
    {
        return m_layer;
    }

    void setKeyboardInteractivity(KeyboardInteractivity interactivity)
    {
        m_keyboardInteractivity = interactivity;
    }
    KeyboardInteractivity keyboardInteractivity() const
    {
        return m_keyboardInteractivity;
    }

    void setCloseOnDismissed(bool close)
    {
        m_closeOnDismissed = close;
    }
    bool closeOnDismissed() const
    {
        return m_closeOnDismissed;
    }

    void setActivateOnShow(bool activate)
    {
        m_activateOnShow = activate;
    }
    bool activateOnShow() const
    {
        return m_activateOnShow;
    }

Q_SIGNALS:
    /// Emitted whenever a placement-relevant property changes; the AppBar backend listens to this.
    void placementChanged();

private:
    explicit Window(QWindow *window)
        : QObject(window)
    {
    }

    Anchors m_anchors;
    int m_exclusiveZone = 0;
    Anchor m_exclusiveEdge = AnchorNone;
    QMargins m_margins;
    QSize m_desiredSize;
    QPointer<QScreen> m_screen;
    QString m_scope;
    Layer m_layer = LayerTop;
    KeyboardInteractivity m_keyboardInteractivity = KeyboardInteractivityNone;
    bool m_closeOnDismissed = true;
    bool m_activateOnShow = true;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(Window::Anchors)

} // namespace LayerShellQt
