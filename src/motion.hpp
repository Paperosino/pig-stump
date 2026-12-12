#pragma once
// Motion primitives shared by pig-stump widgets.
//
// The hics shell drives its motion with a damped oscillator integrated per
// rendered frame (shell/components/MotionSpring.qml). Qt Widgets has no frame
// clock of its own, so the same model runs on a 144 Hz timer and feeds a value
// that widgets repaint from. Reduced motion snaps straight to the target.

#include <QColor>
#include <QEasingCurve>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantAnimation>

#include <cmath>
#include <functional>

namespace motion {

// Damped spring: stiffness and damping follow the shell's MotionSpring.
class Spring : public QObject {
    Q_OBJECT
public:
    explicit Spring(QObject *parent = nullptr);

    qreal value() const;
    qreal target() const;
    void setTarget(qreal value);
    // Snap without animation: used for reduced motion and when hidden.
    void reset(qreal value);
    void setStiffness(qreal stiffness);
    void setDamping(qreal damping);
    void setReducedMotion(bool reduced);
    bool running() const;

signals:
    void valueChanged(qreal value);

private:
    void restart();
    void tick();

    QTimer m_timer;
    QElapsedTimer m_clock;
    qreal m_value = 0, m_target = 0, m_velocity = 0;
    qreal m_stiffness = 280, m_damping = 0.8;
    bool m_reduced = false;
};

// Material 3 Expressive emphasis curve.
inline constexpr QEasingCurve::Type emphasis = QEasingCurve::OutCubic;
inline constexpr QEasingCurve::Type standard = QEasingCurve::OutQuad;

// Expand and fade for a surface that appears: an eased animation rather than a
// spring, so a popup never overshoots its own clipping.
inline QVariantAnimation *animate(qreal from, qreal to, int duration, QEasingCurve::Type easing,
                                  QObject *context, std::function<void(qreal)> apply) {
    auto *animation = new QVariantAnimation(context);
    animation->setDuration(duration);
    animation->setEasingCurve(easing);
    animation->setStartValue(from);
    animation->setEndValue(to);
    QObject::connect(animation, &QVariantAnimation::valueChanged, context,
                     [apply = std::move(apply)](const QVariant &value) { apply(value.toReal()); });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
    return animation;
}

} // namespace motion