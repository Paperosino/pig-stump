#include "motion.hpp"

namespace motion {

Spring::Spring(QObject *parent) : QObject(parent) {
    m_clock.start();
    m_timer.setInterval(1000 / 144);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Spring::tick);
}

qreal Spring::value() const { return m_value; }
qreal Spring::target() const { return m_target; }

void Spring::setTarget(qreal value) {
    if (qFuzzyCompare(m_target, value))
        return;
    m_target = value;
    restart();
}

void Spring::reset(qreal value) {
    m_timer.stop();
    m_target = m_value = value;
    m_velocity = 0;
    emit valueChanged(m_value);
}

void Spring::setStiffness(qreal stiffness) { m_stiffness = qMax(qreal(1), stiffness); }
void Spring::setDamping(qreal damping) { m_damping = qBound(qreal(0), damping, qreal(1.5)); }
void Spring::setReducedMotion(bool reduced) {
    m_reduced = reduced;
    if (reduced)
        reset(m_target);
}
bool Spring::running() const { return m_timer.isActive(); }

void Spring::restart() {
    if (m_reduced) { reset(m_target); return; }
    if (!m_timer.isActive()) { m_clock.restart(); m_timer.start(); }
}

void Spring::tick() {
    // Clamp a delayed frame so a stalled compositor cannot overshoot.
    const qreal dt = qMin(m_clock.restart() / 1000.0, 0.032);
    const int steps = qMax(1, int(qCeil(dt * 240)));
    const qreal h = dt / steps;
    const qreal drag = 2 * m_damping * std::sqrt(m_stiffness);
    qreal v = m_velocity, x = m_value;
    for (int i = 0; i < steps; ++i) {
        v += ((m_target - x) * m_stiffness - drag * v) * h;
        x += v * h;
    }
    const bool settled = std::abs(m_target - x) < 0.0005 && std::abs(v) < 0.005;
    if (settled) { x = m_target; v = 0; m_timer.stop(); }
    m_velocity = v;
    m_value = x;
    emit valueChanged(m_value);
}

} // namespace motion
