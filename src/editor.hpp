#pragma once
#include <QColor>
#include <QImage>
#include <QPointF>
#include <QPainterPath>
#include <QVector>
#include <QWidget>

class QPainter;

class Canvas : public QWidget {
  Q_OBJECT
public:
  enum class Tool { Pen, Line, Arrow, Rectangle, Ellipse, Picker, Crop, Redact, Highlight, Step, Caption, Fill, Spotlight, Loupe };
  explicit Canvas(QWidget *parent = nullptr);
  bool load(const QString &path, QString *error = nullptr);
  bool save(const QString &path, QString *error = nullptr);
  struct Document {
    QImage image;
    struct Snapshot { QImage image; int step; };
    QVector<Snapshot> undo, redo;
    QString path;
    qint64 savedKey = 0;
    int step = 1;
    double scale = 0; // zero follows the viewport
    QPointF center; // source pixels
    bool modified() const { return image.cacheKey() != savedKey; }
  };
  static bool read(const QString &path, Document &document, QString *error);
  Document document() const { return m_doc; }
  void restore(const Document &document);
  void rotate(int degrees);
  bool interacting() const { return m_dragging || m_panButton != Qt::NoButton; }
  double scale() const;
  bool fitted() const { return m_doc.scale == 0; }
  void fit();
  void zoom(double factor);
  void actualSize();
  void cancelInteraction();
  void clear();
  // Editing is a per-entry mode: the carousel hides its paging controls while
  // it is on, so they cannot cover a stroke or a crop handle.
  void setEditable(bool editable) { m_editable = editable; }
  bool editable() const { return m_editable; }
  QImage image() const { return m_doc.image; }
  void setTool(Tool tool);
  bool setCaption(const QString &text);
  Tool tool() const { return m_tool; }
  void setColor(const QColor &color) { m_color = color; }
  void setWidth(int width) { m_width = width; }
  void undo();
  void redo();
  bool modified() const { return m_doc.modified(); }
  QString filePath() const { return m_doc.path; }
  QSize minimumSizeHint() const override { return {240, 180}; }
signals:
  void viewChanged();
  void colorPicked(const QColor &color);
  void statusChanged();
  // Emitted around a stroke: the carousel hides its paging controls while a
  // drag is in progress so they never sit under the pointer.
  void interactionChanged(bool active);

protected:
  void wheelEvent(QWheelEvent *) override;
  void keyPressEvent(QKeyEvent *) override;
  void keyReleaseEvent(QKeyEvent *) override;
  void focusOutEvent(QFocusEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void paintEvent(QPaintEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;

private:
  double fitScale() const;
  void zoomAt(double next, QPointF anchor);
  void panTo(QPointF point);
  Qt::MouseButton m_panButton = Qt::NoButton;
  bool m_space = false;
  QPointF m_panStart, m_oldCenter, m_panOrigin;
  QPointF mapPoint(const QPointF &point) const;
  QRectF imageRect() const;
  void drawMark(QImage &image, const QPointF &end);
  void paintMark(QPainter &painter, const QPointF &end);
  void pushUndo(const QImage &before);
  QPainterPath m_caption;
  QImage m_beforeStroke;
  Document m_doc;
  Tool m_tool = Tool::Pen;
  QColor m_color = QColor("#ff5454");
  int m_width = 4;
  bool m_dragging = false, m_editable = true;
  QPointF m_start, m_last;
};
