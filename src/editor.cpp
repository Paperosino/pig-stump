#include "editor.hpp"
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <utility>

Canvas::Canvas(QWidget *parent) : QWidget(parent) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setAttribute(Qt::WA_OpaquePaintEvent);
}
bool Canvas::load(const QString &path, QString *error) {
  Document next;
  if (!read(path, next, error))
    return false;
  restore(next);
  return true;
}
bool Canvas::read(const QString &path, Document &next, QString *error) {
  QImageReader reader(path);
  reader.setAutoTransform(true);
  static const bool configured = [] {
    QImageReader::setAllocationLimit(512);
    return true;
  }();
  Q_UNUSED(configured);
  QImage image =
      reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
  if (image.isNull()) {
    if (error)
      *error = reader.errorString();
    return false;
  }
  next = {image, {}, {}, path, image.cacheKey()};
  return true;
}
void Canvas::restore(const Document &document) {
  cancelInteraction();
  m_doc = document;
  update();
  emit statusChanged();
}
void Canvas::clear() { restore({}); }
void Canvas::rotate(int degrees) {
  if (m_doc.image.isNull() || interacting() || degrees % 90 || degrees % 360 == 0)
    return;
  auto next = m_doc.image.transformed(QTransform().rotate(degrees));
  if (next.isNull())
    return;
  pushUndo(m_doc.image);
  m_doc.image = std::move(next);
  m_doc.scale = 0;
  update();
  emit statusChanged();
}
void Canvas::cancelInteraction() {
  if (m_panButton != Qt::NoButton) {
    m_doc.center = m_oldCenter;
    m_panButton = Qt::NoButton;
    setCursor(m_space ? Qt::OpenHandCursor : Qt::CrossCursor);
    update();
    emit interactionChanged(false);
    return;
  }
  if (!m_dragging)
    return;
  m_dragging = false;
  if (m_tool == Tool::Loupe) m_beforeStroke = {};
  if (m_tool == Tool::Pen)
    m_doc.image = std::exchange(m_beforeStroke, QImage{});
  update();
  emit interactionChanged(false);
  emit statusChanged();
}
bool Canvas::save(const QString &path, QString *error) {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly)) {
    if (error)
      *error = file.errorString();
    return false;
  }
  QByteArray format = QFileInfo(path).suffix().toLatin1().toLower();
  if (format == "jpg")
    format = "jpeg";
  if (format.isEmpty())
    format = "png";
  QImageWriter writer(&file, format);
  if (!writer.write(m_doc.image)) {
    if (error)
      *error = writer.errorString();
    file.cancelWriting();
    return false;
  }
  if (!file.commit()) {
    if (error)
      *error = file.errorString();
    return false;
  }
  m_doc.path = path;
  m_doc.savedKey = m_doc.image.cacheKey();
  emit statusChanged();
  return true;
}
bool Canvas::setCaption(const QString &text) {
  if (text.trimmed().isEmpty() || text.size() > 200)
    return false;
  auto face = font();
  face.setBold(true);
  face.setPixelSize(128);
  QPainterPath glyphs;
  glyphs.addText(QPointF(), face, text.trimmed());
  if (glyphs.isEmpty())
    return false;
  m_caption = glyphs.translated(-glyphs.boundingRect().topLeft());
  return true;
}
void Canvas::setTool(Tool tool) {
  cancelInteraction();
  m_tool = tool;
  setCursor(Qt::CrossCursor);
}
double Canvas::fitScale() const {
  if (m_doc.image.isNull())
    return 1;
  return std::min(double(qMax(1, width() - 24)) / m_doc.image.width(),
                  double(qMax(1, height() - 24)) / m_doc.image.height());
}
double Canvas::scale() const { return fitted() ? fitScale() : m_doc.scale; }
QRectF Canvas::imageRect() const {
  if (m_doc.image.isNull())
    return {};
  const double k = scale();
  const QSizeF size = QSizeF(m_doc.image.size()) * k;
  const auto origin = [this, k](double viewport, double length, double center) {
    if (fitted() || length <= viewport - 24)
      return (viewport - length) / 2;
    return std::clamp(viewport / 2 - center * k, viewport - 12 - length, 12.);
  };
  return {QPointF(origin(width(), size.width(), m_doc.center.x()),
                  origin(height(), size.height(), m_doc.center.y())),
          size};
}
void Canvas::resizeEvent(QResizeEvent *) { emit viewChanged(); }
void Canvas::fit() {
  if (interacting() || fitted())
    return;
  m_doc.scale = 0;
  update();
  emit statusChanged();
}
void Canvas::zoomAt(double next, QPointF anchor) {
  if (interacting() || m_doc.image.isNull() || !std::isfinite(next) ||
      next <= 0)
    return;
  const auto target = imageRect();
  const QPointF middle(width() / 2., height() / 2.);
  if (!target.contains(anchor))
    anchor = middle;
  const auto source = (anchor - target.topLeft()) / scale();
  m_doc.scale =
      std::clamp(next, std::min(fitScale(), 0.05), std::max(fitScale(), 32.));
  m_doc.center = source + (middle - anchor) / scale();
  update();
  emit statusChanged();
}
void Canvas::actualSize() { zoomAt(1., QPointF(width() / 2., height() / 2.)); }
void Canvas::zoom(double factor) {
  zoomAt(scale() * factor, QPointF(width() / 2., height() / 2.));
}
void Canvas::wheelEvent(QWheelEvent *event) {
  if (m_doc.image.isNull() ||
      !event->modifiers().testFlag(Qt::ControlModifier)) {
    event->ignore();
    return;
  }
  const int dy = event->angleDelta().y() ? event->angleDelta().y()
                                         : event->pixelDelta().y();
  if (dy)
    zoomAt(scale() * std::pow(1.25, dy / 120.), event->position());
  event->accept();
}
void Canvas::keyPressEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Space && !interacting()) {
    m_space = true;
    setCursor(Qt::OpenHandCursor);
  } else
    QWidget::keyPressEvent(e);
}
void Canvas::keyReleaseEvent(QKeyEvent *e) {
  if (e->key() != Qt::Key_Space)
    return QWidget::keyReleaseEvent(e);
  if (e->isAutoRepeat())
    return;
  m_space = false;
  if (m_panButton == Qt::NoButton)
    setCursor(Qt::CrossCursor);
}
void Canvas::focusOutEvent(QFocusEvent *e) {
  m_space = false;
  if (m_panButton != Qt::NoButton)
    cancelInteraction();
  setCursor(Qt::CrossCursor);
  QWidget::focusOutEvent(e);
}
void Canvas::panTo(QPointF point) {
  if (!fitted()) {
    m_doc.center = m_panOrigin - (point - m_panStart) / scale();
    update();
  }
}
QPointF Canvas::mapPoint(const QPointF &p) const {
  const QRectF r = imageRect();
  if (r.isEmpty())
    return {};
  const bool area = m_tool == Tool::Crop || m_tool == Tool::Redact ||
                    m_tool == Tool::Highlight || m_tool == Tool::Fill ||
                    m_tool == Tool::Spotlight || m_tool == Tool::Loupe;
  return {std::clamp((p.x() - r.x()) * m_doc.image.width() / r.width(), 0.0,
                     double(m_doc.image.width() - !area)),
          std::clamp((p.y() - r.y()) * m_doc.image.height() / r.height(), 0.0,
                     double(m_doc.image.height() - !area))};
}
void Canvas::paintEvent(QPaintEvent *) {
  QPainter p(this);
  p.fillRect(rect(), parentWidget()
                         ? parentWidget()->palette().color(QPalette::Window)
                         : palette().color(QPalette::Window));
  p.setRenderHint(QPainter::Antialiasing);
  QPainterPath clip;
  clip.addRoundedRect(QRectF(rect()), 16, 16);
  p.setClipPath(clip);
  p.fillRect(rect(), palette().color(QPalette::Window));
  if (m_doc.image.isNull())
    return;
  p.setRenderHint(QPainter::SmoothPixmapTransform, fitted() || scale() < 2);
  const auto target = imageRect();
  p.drawImage(target, m_doc.image);
  if (m_dragging && m_tool == Tool::Crop) {
    const auto scale = target.width() / m_doc.image.width();
    QRectF box = QRectF(m_start, m_last).normalized();
    box = QRectF(target.topLeft() + box.topLeft() * scale, box.size() * scale);
    QPainterPath shade;
    shade.addRect(target);
    shade.addRect(box);
    p.fillPath(shade, QColor(0, 0, 0, 150));
    p.setPen(QPen(Qt::white, 1.5));
    p.drawRect(box);
    p.setPen(QColor(255, 255, 255, 140));
    for (int i : {1, 2}) {
      const double x = box.left() + box.width() * i / 3,
                   y = box.top() + box.height() * i / 3;
      p.drawLine(QPointF(x, box.top()), QPointF(x, box.bottom()));
      p.drawLine(QPointF(box.left(), y), QPointF(box.right(), y));
    }
    const auto crop = QRectF(m_start, m_last).normalized().toRect();
    const auto text = QString("%1 × %2").arg(crop.width()).arg(crop.height());
    const QSize label(p.fontMetrics().horizontalAdvance(text) + 20,
                      p.fontMetrics().height() + 8);
    QRectF badge(
        QPointF(
            std::clamp(box.left(), target.left(),
                       std::max(target.left(), target.right() - label.width())),
            std::max(target.top(), box.top() - label.height() - 5)),
        label);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(20, 20, 20, 215));
    p.drawRoundedRect(badge, 8, 8);
    p.setPen(Qt::white);
    p.drawText(badge, Qt::AlignCenter, text);
    return;
  }
  if (m_dragging && m_tool != Tool::Pen) {
    p.save();
    p.translate(target.topLeft());
    p.scale(target.width() / m_doc.image.width(),
            target.height() / m_doc.image.height());
    paintMark(p, m_last);
    p.restore();
  }
}
void Canvas::pushUndo(const QImage &before) {
  m_doc.undo.append({before, m_doc.step});
  qint64 bytes = 0;
  for (const auto &item : std::as_const(m_doc.undo))
    bytes += item.image.sizeInBytes();
  while (m_doc.undo.size() > 1 &&
         (m_doc.undo.size() > 20 || bytes > 128 * 1024 * 1024)) {
    bytes -= m_doc.undo.first().image.sizeInBytes();
    m_doc.undo.removeFirst();
  }
  m_doc.redo.clear();
}
void Canvas::undo() {
  if (interacting() || m_doc.undo.isEmpty())
    return;
  m_doc.redo.append({m_doc.image, m_doc.step});
  auto previous = m_doc.undo.takeLast();
  if (previous.image.size() != m_doc.image.size()) m_doc.scale = 0;
  m_doc.image = std::move(previous.image);
  m_doc.step = previous.step;
  update();
  emit statusChanged();
}
void Canvas::redo() {
  if (interacting() || m_doc.redo.isEmpty())
    return;
  m_doc.undo.append({m_doc.image, m_doc.step});
  auto previous = m_doc.redo.takeLast();
  if (previous.image.size() != m_doc.image.size()) m_doc.scale = 0;
  m_doc.image = std::move(previous.image);
  m_doc.step = previous.step;
  update();
  emit statusChanged();
}
void Canvas::mousePressEvent(QMouseEvent *e) {
  if (interacting() || m_doc.image.isNull()) return;
  setFocus(Qt::MouseFocusReason);
  if (e->button()==Qt::MiddleButton || (m_space && e->button()==Qt::LeftButton)) {
    m_panButton = e->button();
    m_panStart = e->position();
    m_oldCenter = m_doc.center;
    m_panOrigin = (QPointF(width()/2.,height()/2.) - imageRect().topLeft())/scale();
    setCursor(Qt::ClosedHandCursor);
    emit interactionChanged(true);
    return;
  }
  if (e->button() != Qt::LeftButton ||
      !imageRect().contains(e->position()))
    return;
  auto pt = mapPoint(e->position());
  if (m_tool == Tool::Picker) {
    m_color = m_doc.image.pixelColor(pt.toPoint());
    emit colorPicked(m_color);
    return;
  }
  if (m_tool == Tool::Pen || m_tool == Tool::Loupe)
    m_beforeStroke = m_doc.image;
  m_start = m_last = pt;
  m_dragging = true;
  emit interactionChanged(true);
  if (m_tool == Tool::Caption) update();
  if (m_tool == Tool::Pen) {
    drawMark(m_doc.image, pt);
    update();
  }
}
void Canvas::drawMark(QImage &image, const QPointF &end) {
  QPainter p(&image);
  paintMark(p, end);
}
void Canvas::paintMark(QPainter &p, const QPointF &end) {
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(m_color, m_width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  const QRectF r = QRectF(m_start, end).normalized();
  switch (m_tool) {
  case Tool::Pen:
    if (m_last == end) p.drawPoint(end);
    else p.drawLine(m_last, end);
    break;
  case Tool::Caption: {
    const auto box = m_caption.boundingRect();
    if (box.isEmpty()) break;
    const auto size = m_doc.image.size();
    const double scale = std::min({(8 + 6*m_width)/128.0, size.width()/box.width(), size.height()/box.height()});
    const double x = std::min(end.x(), size.width()-box.width()*scale);
    const double y = std::min(end.y(), size.height()-box.height()*scale);
    p.translate(x, y);
    p.scale(scale, scale);
    const QColor outline = qGray(m_color.rgb()) < 128 ? Qt::white : Qt::black;
    p.strokePath(m_caption, QPen(outline, 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.fillPath(m_caption, m_color);
    break;
  }
  case Tool::Spotlight: {
    if (r.isEmpty()) break;
    QPainterPath shade;
    shade.addRect(QRectF(m_doc.image.rect()));
    shade.addRect(r);
    p.fillPath(shade, QColor(0, 0, 0, 158));
    p.drawRect(r);
    break;
  }
  case Tool::Loupe: {
    if (r.isEmpty()) break;
    const auto diameter = qMin(r.width(), r.height());
    QRectF lens(0, 0, diameter, diameter);
    lens.moveCenter(r.center());
    QPainterPath mask;
    mask.addEllipse(lens);
    p.save();
    p.setClipPath(mask, Qt::IntersectClip);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    // Always sample the pre-drag pixels, including during final compositing.
    const auto source = lens.adjusted(diameter/4, diameter/4, -diameter/4, -diameter/4);
    p.drawImage(lens, m_beforeStroke, source);
    p.restore();
    p.drawEllipse(lens);
    break;
  }
  case Tool::Fill:
    p.fillRect(r, m_color);
    break;
  case Tool::Redact:
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(r.toAlignedRect(), Qt::black);
    break;
  case Tool::Highlight: {
    auto ink = m_color;
    ink.setAlpha(96);
    p.fillRect(r, ink);
    break;
  }
  case Tool::Step: {
    auto ink = m_color;
    ink.setAlpha(255);
    const int radius = 12 + m_width;
    const QRectF badge(end.x()-radius, end.y()-radius, 2*radius, 2*radius);
    p.setBrush(ink);
    p.setPen(QPen(Qt::white, 2));
    p.drawEllipse(badge);
    auto font = p.font();
    font.setBold(true);
    const auto number = QString::number(m_doc.step);
    font.setPixelSize(qMin(radius, 2*radius/number.size()+3));
    p.setFont(font);
    p.setPen(qGray(ink.rgb()) > 140 ? Qt::black : Qt::white);
    p.drawText(badge, Qt::AlignCenter, number);
    break;
  }
  case Tool::Line:
    p.drawLine(m_start, end);
    break;
  case Tool::Arrow: {
    p.drawLine(m_start, end);
    const QLineF line(m_start, end);
    if (line.length() > 0.5) {
      const double a = std::atan2(line.dy(), line.dx()),
                   len = std::max(12.0, double(m_width) * 4);
      p.drawLine(end, end - QPointF(std::cos(a - 0.55) * len,
                                    std::sin(a - 0.55) * len));
      p.drawLine(end, end - QPointF(std::cos(a + 0.55) * len,
                                    std::sin(a + 0.55) * len));
    }
    break;
  }
  case Tool::Rectangle:
    p.drawRect(r);
    break;
  case Tool::Ellipse:
    p.drawEllipse(r);
    break;
  case Tool::Crop:
  case Tool::Picker:
    break;
  }
}
// Use the same image-space geometry for the drag preview and final mark.
static QPointF constrainedEnd(Canvas::Tool tool, Qt::KeyboardModifiers modifiers,
                              QPointF start, QPointF end, QSize size) {
  if (!(modifiers & Qt::ShiftModifier))
    return end;

  const QPointF d = end - start;
  const double x = std::abs(d.x()), y = std::abs(d.y());
  double side;
  if (tool == Canvas::Tool::Line || tool == Canvas::Tool::Arrow) {
    // At 22.5 degrees the nearest direction changes from axial to diagonal.
    constexpr double threshold = 0.414213562373095;
    if (y <= x * threshold)
      return {end.x(), start.y()};
    if (x <= y * threshold)
      return {start.x(), end.y()};
    side = (x + y) / 2;
  } else if (tool == Canvas::Tool::Rectangle || tool == Canvas::Tool::Ellipse) {
    side = std::max(x, y);
  } else {
    return end;
  }

  // Shorten both axes together at the image boundary.
  side = std::min({side, d.x() < 0 ? start.x() : size.width() - 1 - start.x(),
                   d.y() < 0 ? start.y() : size.height() - 1 - start.y()});
  return start + QPointF(std::copysign(side, d.x()), std::copysign(side, d.y()));
}

void Canvas::mouseMoveEvent(QMouseEvent *e) {
  if (m_panButton!=Qt::NoButton) return panTo(e->position());
  if (!m_dragging)
    return;
  const auto pt = constrainedEnd(m_tool, e->modifiers(), m_start,
                                 mapPoint(e->position()), m_doc.image.size());
  if (m_tool == Tool::Pen)
    drawMark(m_doc.image, pt);
  m_last = pt;
  update();
}
void Canvas::mouseReleaseEvent(QMouseEvent *e) {
  if (m_panButton!=Qt::NoButton && m_panButton==e->button()) {
    panTo(e->position());
    m_panButton = Qt::NoButton;
    setCursor(m_space ? Qt::OpenHandCursor : Qt::CrossCursor);
    emit interactionChanged(false);
    emit statusChanged();
    return;
  }
  if (e->button() != Qt::LeftButton || !m_dragging)
    return;
  const auto pt = constrainedEnd(m_tool, e->modifiers(), m_start,
                                 mapPoint(e->position()), m_doc.image.size());
  if (m_tool == Tool::Crop) {
    const auto crop = QRectF(m_start, pt)
                          .normalized()
                          .toRect()
                          .intersected(m_doc.image.rect());
    if (crop.width() > 1 && crop.height() > 1 && crop != m_doc.image.rect()) {
      auto next = m_doc.image.copy(crop);
      if (!next.isNull()) {
        pushUndo(m_doc.image);
        m_doc.image = std::move(next);
        m_doc.scale = 0;
      }
    }
  } else if ((m_tool == Tool::Loupe || m_tool == Tool::Spotlight) &&
             (std::abs(pt.x()-m_start.x()) < 2 || std::abs(pt.y()-m_start.y()) < 2)) {
    m_beforeStroke = {};
  } else if ((m_tool == Tool::Redact || m_tool == Tool::Highlight || m_tool == Tool::Fill) &&
             (pt.x() == m_start.x() || pt.y() == m_start.y())) {
    // An empty selection must not invalidate redo.
  } else {
    pushUndo(m_tool == Tool::Pen ? m_beforeStroke : m_doc.image);
    drawMark(m_doc.image, pt);
    m_beforeStroke = {};
    if (m_tool == Tool::Step)
      ++m_doc.step;
  }
  m_dragging = false;
  update();
  emit interactionChanged(false);
  emit statusChanged();
}
