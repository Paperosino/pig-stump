#pragma once
// Edge paging control for the screenshot carousel.
//
// The button sits in the side margin and stays hidden while
// the pointer is away, appearing on hover with the shell's spring motion. It is
// suppressed while editing so it cannot sit on top of a stroke or a crop handle.

#include "motion.hpp"

#include <QColor>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QWidget>

class PageEdge : public QWidget {
    Q_OBJECT
public:
    explicit PageEdge(bool forward, QWidget *parent = nullptr)
        : QWidget(parent), m_forward(forward) {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_NoSystemBackground);
        setAccessibleName(forward ? "Следующий снимок" : "Предыдущий снимок");
        setToolTip(forward ? "Следующий (→)" : "Предыдущий (←)");
        connect(&m_opacity, &motion::Spring::valueChanged, this, qOverload<>(&QWidget::update));
        m_opacity.setStiffness(340);
        m_opacity.setDamping(0.82);
    }

    void setColors(const QColor &surface, const QColor &onSurface) {
        m_surface = surface;
        m_onSurface = onSurface;
        update();
    }
    void setReducedMotion(bool reduced) {
        m_reduced = reduced;
        m_opacity.setReducedMotion(reduced);
    }
    // Editing hides the control; it must not hover over a stroke or a crop box.
    void setSuppressed(bool suppressed) {
        if (m_suppressed == suppressed)
            return;
        m_suppressed = suppressed;
        updateHover();
    }
    // Revealed by pointer activity anywhere over the carousel, not only when the
    // pointer happens to sit on the slab itself.
    void setRevealed(bool revealed) {
        if (m_revealed == revealed)
            return;
        m_revealed = revealed;
        updateHover();
    }
    void setAvailable(bool available) {
        if (m_available == available)
            return;
        m_available = available;
        setEnabled(available);
        updateHover();
        update();
    }
    qreal opacity() const { return m_opacity.value(); }

signals:
    void activated();

protected:
    void enterEvent(QEnterEvent *event) override {
        QWidget::enterEvent(event);
        m_hovered = true;
        updateHover();
    }
    void leaveEvent(QEvent *event) override {
        QWidget::leaveEvent(event);
        m_hovered = false;
        updateHover();
    }
    void paintEvent(QPaintEvent *) override {
        const qreal alpha = m_opacity.value();
        if (alpha <= 0.01)
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        // A full-height translucent slab, brightest where the arrow sits, so the
        // image stays readable behind it.
        const QRectF slab=QRectF(rect()).adjusted(1,1,-1,-1);
        QColor surface=m_surface;
        surface.setAlphaF(qBound(0.,alpha,1.));
        painter.setBrush(surface);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(slab,17,17);
        const qreal size = qMin<qreal>(30, width() * 0.55);
        const QPointF center = slab.center();
        QPainterPath arrow;
        const qreal half = size / 2;
        if (m_forward) {
            arrow.moveTo(center.x() - half * 0.35, center.y() - half);
            arrow.lineTo(center.x() + half * 0.45, center.y());
            arrow.lineTo(center.x() - half * 0.35, center.y() + half);
        } else {
            arrow.moveTo(center.x() + half * 0.35, center.y() - half);
            arrow.lineTo(center.x() - half * 0.45, center.y());
            arrow.lineTo(center.x() + half * 0.35, center.y() + half);
        }
        QColor arrowColor = m_onSurface;
        arrowColor.setAlphaF(qBound(0.0, alpha * 0.95, 1.0));
        QPen pen(arrowColor, qMax<qreal>(2.2, size * 0.11));
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(arrow);
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
            emit activated();
        QWidget::mouseReleaseEvent(event);
    }

private:
    void updateHover() {
        const bool visible = (m_hovered || m_revealed) && m_available && !m_suppressed;
        setAttribute(Qt::WA_TransparentForMouseEvents, !visible);
        m_opacity.setTarget(visible ? 1.0 : 0.0);
        if (m_reduced)
            m_opacity.reset(visible ? 1.0 : 0.0);
    }

    motion::Spring m_opacity;
    QColor m_surface{30, 30, 46}, m_onSurface{205, 214, 244};
    bool m_forward = true, m_hovered = false, m_suppressed = false, m_available = true,
        m_reduced = false, m_revealed = false;
};