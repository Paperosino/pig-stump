#pragma once
#include "motion.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <algorithm>

// Match the dashboard's round tonal buttons, small pressed radius and
// medium selected radius. All deformation stays inside a fixed hit target.
class ExpressiveButton : public QPushButton {
  Q_OBJECT
public:
  explicit ExpressiveButton(QWidget *parent = nullptr) : QPushButton(parent) {
    setCursor(Qt::PointingHandCursor);
    setFixedSize(44, 44);
    m_press.setStiffness(650);
    m_press.setDamping(.67);
    m_selection.setStiffness(450);
    m_selection.setDamping(.88);
    m_ripple.setStiffness(210);
    m_ripple.setDamping(.94);
    for (auto *spring : {&m_press, &m_selection, &m_ripple})
      connect(spring, &motion::Spring::valueChanged, this,
              qOverload<>(&QWidget::update));
    connect(this, &QPushButton::toggled, this, [this] { syncSelection(); });
    connect(this, &QPushButton::pressed, this, [this] {
      if (!m_pointerPress)
        m_origin = rect().center();
      m_press.setTarget(1);
      m_ripple.reset(0);
      m_ripple.setTarget(1);
    });
    connect(this, &QPushButton::released, this, [this] {
      // A shortcut or quick tap may release before the first frame.
      if (!m_reduced && m_press.value() < .55)
        m_press.reset(.55);
      m_press.setTarget(0);
    });
  }
  explicit ExpressiveButton(const QString &text, QWidget *parent = nullptr)
      : ExpressiveButton(parent) {
    setText(text);
  }
  void setReducedMotion(bool reduced) {
    m_reduced = reduced;
    for (auto *spring : {&m_press, &m_selection, &m_ripple})
      spring->setReducedMotion(reduced);
  }
  void setSurface(QColor normal, QColor accent) {
    m_surface = normal;
    m_accent = accent;
    update();
  }
  void setLabelColor(QColor normal, QColor onAccent) {
    m_label = normal;
    m_onAccent = onAccent;
    update();
  }
  void setFilledAccent(bool filled) {
    m_filled = filled;
    syncSelection();
  }
  void setSwatch(QColor color) {
    m_swatch = true;
    m_surface = color;
    setFixedSize(28, 32);
    update();
  }
  void markSwatch(bool selected) { m_selection.setTarget(selected ? 1 : 0); }

protected:
  void mousePressEvent(QMouseEvent *e) override {
    m_origin = e->position();
    m_pointerPress = true;
    QPushButton::mousePressEvent(e);
    m_pointerPress = false;
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
      p.setOpacity(.4);
    const qreal press = std::clamp(m_press.value(), -.13, 1.);
    const qreal active = std::clamp(m_selection.value(), 0., 1.);
    const qreal side = std::min(width(), height()) - 5.;
    const QRectF box((width() - side) / 2. - 1.6 * press,
                     (height() - side) / 2. + 2 * press, side + 3.2 * press,
                     side - 4 * press);
    const qreal resting = side * (.5 - .18 * active);
    const qreal radius = std::lerp(resting, side * .18, press);
    QPainterPath shape;
    shape.addRoundedRect(box, radius, radius);
    const QColor fill = m_swatch ? m_surface : mix(m_surface, m_accent, active);
    const QColor ink = m_swatch
                           ? (fill.lightnessF() > .55 ? Qt::black : Qt::white)
                           : mix(m_label, m_onAccent, active);
    p.fillPath(shape, fill);
    if (hasFocus() && testAttribute(Qt::WA_KeyboardFocusChange)) {
      p.setPen(QPen(m_label, 1.5));
      p.drawRoundedRect(box.adjusted(-1, -1, 1, 1), radius + 1, radius + 1);
    }
    const qreal wave = m_ripple.value();
    if (wave > 0 && wave < 1) {
      p.save();
      p.setClipPath(shape);
      auto tint = ink;
      tint.setAlphaF(.24 * (1 - wave));
      p.setPen(Qt::NoPen);
      p.setBrush(tint);
      p.drawEllipse(m_origin, wave * side * 1.35, wave * side * 1.35);
      p.restore();
    }
    if (m_swatch) {
      p.setPen(QPen(QColor(128, 128, 128, 110), 1));
      p.drawPath(shape);
      if (active > 0) {
        p.setPen(QPen(ink, 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.translate(box.center());
        p.scale(active, active);
        p.drawPolyline(QPolygonF{{-5, 0}, {-1, 4}, {5, -4}});
      }
    } else {
      auto symbol = font();
      symbol.setPixelSize(22);
      symbol.setVariableAxis(QFont::Tag("FILL"), active);
      p.setFont(symbol);
      p.setPen(ink);
      p.translate(box.center());
      p.scale(1 - .09 * press, 1 - .09 * press);
      p.drawText(QRectF(-20, -20, 40, 40), Qt::AlignCenter, text());
    }
  }

private:
  void syncSelection() {
    const double target = m_filled && (!isCheckable() || isChecked()) ? 1 : 0;
    if (!isVisible())
      m_selection.reset(target);
    else
      m_selection.setTarget(target);
  }
  static QColor mix(const QColor &a, const QColor &b, qreal f) {
    return QColor::fromRgbF(std::lerp(a.redF(), b.redF(), f),
                            std::lerp(a.greenF(), b.greenF(), f),
                            std::lerp(a.blueF(), b.blueF(), f));
  }
  motion::Spring m_press, m_selection, m_ripple;
  QPointF m_origin;
  QColor m_surface, m_accent, m_label, m_onAccent;
  bool m_reduced = false, m_filled = false, m_swatch = false,
       m_pointerPress = false;
};
