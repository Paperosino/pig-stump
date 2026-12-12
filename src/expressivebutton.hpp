#pragma once
// Material 3 Expressive button motion.
//
// The shell animates its controls with a damped spring (MotionSpring.qml):
// hover grows the surface, press squashes it, and the release overshoots back.
// QPushButton gets the same treatment here, plus an expanding highlight that
// spreads from the click point like the shell's point ripples.

#include "motion.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyle>
#include <QStyleOptionButton>

#include <cmath>

class ExpressiveButton : public QPushButton {
    Q_OBJECT
public:
    explicit ExpressiveButton(QWidget *parent = nullptr) : QPushButton(parent) {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setAttribute(Qt::WA_OpaquePaintEvent, false);
        setAttribute(Qt::WA_TranslucentBackground, false);
        setAutoFillBackground(false);
        // Hover: gentle growth. Press: a small squash. Release: springs back.
        m_scale.setStiffness(420);
        m_scale.setDamping(0.68);
        // The spring starts at its target, otherwise the first frame paints at
        // scale 0 and the button has no surface.
        m_scale.reset(1.0);
        m_ripple.setStiffness(180);
        m_ripple.setDamping(0.9);
        connect(&m_scale, &motion::Spring::valueChanged, this, qOverload<>(&QWidget::update));
        connect(&m_ripple, &motion::Spring::valueChanged, this, qOverload<>(&QWidget::update));
        connect(this, &QPushButton::clicked, this, &ExpressiveButton::pulse);
    }
    explicit ExpressiveButton(const QString &text, QWidget *parent = nullptr) : ExpressiveButton(parent) {
        setText(text);
    }

    void setReducedMotion(bool reduced) {
        m_reduced = reduced;
        m_scale.setReducedMotion(reduced);
        m_ripple.setReducedMotion(reduced);
    }
    // Colour of the press ripple; defaults to a light tint of the text colour.
    void setRippleColor(const QColor &color) { m_rippleColor = color; }
    // Surface colours come from the shell palette; Qt's stylesheet cannot reach
    // a subclass that paints itself.
    void setSurface(const QColor &surface, const QColor &hover) {
        m_surface = surface;
        m_hoverSurface = hover;
        update();
    }
    // Text colour for the current fill. A filled accent button needs its "on"
    // colour: light text on the primary container reads at about 2:1.
    void setFilledAccent(bool filled) { m_filledAccent = filled; update(); }
    void setLabelColor(const QColor &normal, const QColor &onFill) {
        m_label = normal;
        m_onFill = onFill;
        update();
    }

    // A short overshoot used for programmatic activation (shortcuts, defaults).
    void pulse() {
        if (m_reduced)
            return;
        m_scale.reset(0.94);
        m_scale.setTarget(1.0);
        m_rippleOrigin = rect().center();
        m_rippleRadial = 1.0;
        m_ripple.reset(0.0);
        m_ripple.setTarget(1.0);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setOpacity(qBound(0.0, m_opacity, 1.0));

        const qreal scale = m_scale.value();
        const QRectF bounds = QRectF(rect()).adjusted(1, 1, -1, -1);
        QTransform transform;
        transform.translate(bounds.center().x(), bounds.center().y());
        transform.scale(scale, m_pressed ? 2.0 - scale : scale);
        transform.translate(-bounds.center().x(), -bounds.center().y());
        painter.setTransform(transform);

        // The stylesheet owns background and text; draw the whole button first,
        // then overlay the ripple so the fill keeps its Material shape.
        // A custom paintEvent bypasses QWidget's stylesheet background, and
        // QPushButton only draws its bevel through the style. Fill the capsule
        // from the palette so every button keeps its Material surface.
        const QRectF capsule = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        // m_hoverSurface carries the accent for an accent-filled control; a
        // plain button only lightens its own surface on hover.
        QColor fill = m_surface.isValid() ? m_surface : palette().color(QPalette::Button);
        const bool accented = m_filledAccent && (isCheckable() ? isChecked() : true);
        if (accented && m_hoverSurface.isValid())
            fill = m_hoverSurface;
        else if (underMouse())
            fill = fill.lighter(118);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        const qreal corner = qMin(capsule.height(), capsule.width()) / 2.0;
        painter.drawRoundedRect(capsule, corner, corner);

        // Centre the label in the capsule; the stylesheet padding applies to the
        // style's own layout, which a custom paintEvent bypasses.
        // Use the fill's own foreground colour: a light accent surface needs the
        // palette's dark "on" colour, not the theme's ordinary text colour.
        QColor pen = !isEnabled() ? palette().color(QPalette::Disabled, QPalette::ButtonText)
                                  : (accented && m_onFill.isValid() ? m_onFill
                                     : (m_label.isValid() ? m_label
                                        : palette().color(QPalette::ButtonText)));
        painter.setPen(pen);
        painter.setFont(font());
        painter.drawText(capsule, Qt::AlignCenter, text());

        const qreal ripple = m_ripple.value();
        if (ripple > 0.01) {
            painter.save();
            QPainterPath clip;
            // The stylesheet rounds the surface to a capsule.
            const qreal radius = height() / 2.0;
            clip.addRoundedRect(bounds, radius, radius);
            painter.setClipPath(clip);
            QColor tint = m_rippleColor.isValid() ? m_rippleColor : palette().color(QPalette::ButtonText);
            tint.setAlphaF(0.32 * (1.0 - ripple));
            painter.setPen(Qt::NoPen);
            painter.setBrush(tint);
            if (m_rippleRadial <= 0.0) {
                // Full-surface wash for keyboard activation.
                painter.drawRect(bounds);
            } else {
                const qreal maxRadius = std::hypot(bounds.width(), bounds.height());
                const qreal current = maxRadius * ripple;
                painter.drawEllipse(m_rippleOrigin, current, current);
            }
            painter.restore();
        }
        painter.setOpacity(1.0);
    }
    void enterEvent(QEnterEvent *event) override {
        QPushButton::enterEvent(event);
        m_hovered = true;
        applyScale();
    }
    void leaveEvent(QEvent *event) override {
        QPushButton::leaveEvent(event);
        m_hovered = false;
        m_pressed = false;
        applyScale();
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            m_pressed = true;
            m_rippleOrigin = event->position();
            m_rippleRadial = 1.0;
            m_ripple.reset(0.0);
            m_ripple.setTarget(1.0);
            applyScale();
        }
        QPushButton::mousePressEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            m_pressed = false;
            applyScale();
        }
        QPushButton::mouseReleaseEvent(event);
    }
    void changeEvent(QEvent *event) override {
        if (event->type() == QEvent::EnabledChange) {
            m_opacity = isEnabled() ? 1.0 : 0.45;
            update();
        }
        QPushButton::changeEvent(event);
    }

private:
    void applyScale() {
        const qreal target = !isEnabled() ? 1.0 : m_pressed ? 0.94 : m_hovered ? 1.045 : 1.0;
        if (m_reduced) {
            m_scale.reset(target);
            return;
        }
        m_scale.setTarget(target);
    }

    motion::Spring m_scale, m_ripple;
    QPointF m_rippleOrigin;
    QColor m_rippleColor, m_surface, m_hoverSurface, m_label, m_onFill;
    bool m_filledAccent = false;
    qreal m_rippleRadial = 1.0, m_opacity = 1.0;
    bool m_hovered = false, m_pressed = false, m_reduced = false;
};