#pragma once
#include "expressivebutton.hpp"
#include <QApplication>
#include <QClipboard>
#include <QScreen>
#include <QShortcut>
#include <QWheelEvent>
#include <QWindow>
#include <cmath>

// An independent toplevel, so the compositor can pin it without pinning the
// editor. The implicit QImage copy is detached only on a subsequent edit.
class ReferenceWindow final : public QWidget {
public:
  ReferenceWindow(QImage image, QScreen *output, const QPalette &theme,
                  const QFont &icons, bool reduced)
      : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint |
                             Qt::WindowStaysOnTopHint),
        m_image(std::move(image)) {
    setObjectName("referenceWindow");
    setWindowTitle("Pig Stump — Reference");
    setAccessibleName("Закреплённый снимок");
    setAttribute(Qt::WA_DeleteOnClose);
    setPalette(theme);
    setScreen(output);
    setCursor(Qt::OpenHandCursor);
    setToolTip("Перетащите для перемещения · Колесо — размер · Ctrl+C — "
               "копировать · Esc — закрыть");
    m_close = new ExpressiveButton(QString(QChar(0xe5cd)));
    m_close->setParent(this);
    m_close->setFont(icons);
    m_close->setFixedSize(32, 32);
    m_close->setAccessibleName("Закрыть закреплённый снимок");
    m_close->setToolTip("Закрыть (Esc)");
    m_close->setReducedMotion(reduced);
    m_close->setSurface(theme.color(QPalette::Button),
                        theme.color(QPalette::Highlight));
    m_close->setLabelColor(theme.color(QPalette::ButtonText),
                           theme.color(QPalette::HighlightedText));
    m_close->hide();
    connect(m_close, &QPushButton::clicked, this, &QWidget::close);
    new QShortcut(QKeySequence(Qt::Key_Escape), this, [this] { close(); });
    new QShortcut(QKeySequence::Close, this, [this] { close(); });
    new QShortcut(QKeySequence::Copy, this,
                  [this] { QApplication::clipboard()->setImage(m_image); });
    resizeImage(
        qMin(1., qMin(480. / m_image.width(), 360. / m_image.height())));
  }
  QImage image() const { return m_image; }

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QSize size = m_image.size().scaled(this->size(), Qt::KeepAspectRatio);
    QRect target(QPoint(), size);
    target.moveCenter(rect().center());
    painter.drawImage(target, m_image);
  }
  void enterEvent(QEnterEvent *) override { m_close->show(); }
  void leaveEvent(QEvent *) override { m_close->hide(); }
  void resizeEvent(QResizeEvent *) override {
    m_close->move(width() - m_close->width() - 4, 4);
  }
  void mousePressEvent(QMouseEvent *e) override {
    if (e->button() == Qt::LeftButton && windowHandle())
      windowHandle()->startSystemMove();
  }
  void wheelEvent(QWheelEvent *e) override {
    const auto dy =
        e->angleDelta().y() ? e->angleDelta().y() : e->pixelDelta().y();
    if (dy)
      resizeImage(m_scale * std::pow(1.15, dy / 120.));
    e->accept();
  }

private:
  void resizeImage(double scale) {
    const QSize area = screen()->availableGeometry().size();
    const double limit = qMin(.9 * area.width() / m_image.width(),
                              .9 * area.height() / m_image.height());
    m_scale =
        qBound(qMin(limit, 112. / qMax(m_image.width(), m_image.height())),
               scale, limit);
    resize((m_image.size() * m_scale).expandedTo(QSize(48, 48)));
  }
  const QImage m_image;
  ExpressiveButton *m_close;
  double m_scale = 1.;
};
