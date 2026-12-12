#pragma once
#include <QColor>
#include <QImage>
#include <QPointF>
#include <QVector>
#include <QWidget>

class QPainter;

class Canvas : public QWidget {
    Q_OBJECT
public:
    enum class Tool { Pen, Line, Arrow, Rectangle, Ellipse, Picker };
    explicit Canvas(QWidget *parent = nullptr);
    bool load(const QString &path, QString *error = nullptr);
    bool save(const QString &path, QString *error = nullptr);
    // Drops the image without touching the strip; used when a neighbour is
    // shown while the current entry is still unmodified.
    void clear();
    // Editing is a per-entry mode: the carousel hides its paging controls while
    // it is on, so they cannot cover a stroke or a crop handle.
    void setEditable(bool editable) { m_editable = editable; }
    bool editable() const { return m_editable; }
    QImage image() const { return m_image; }
    void setTool(Tool tool);
    void setColor(const QColor &color) { m_color = color; }
    void setWidth(int width) { m_width = width; }
    void undo();
    void redo();
    bool modified() const { return m_modified; }
    QString filePath() const { return m_path; }
    QSize minimumSizeHint() const override { return {240, 180}; }
signals:
    void colorPicked(const QColor &color);
    void statusChanged();
    // Emitted around a stroke: the carousel hides its paging controls while a
    // drag is in progress so they never sit under the pointer.
    void interactionChanged(bool active);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    QPointF mapPoint(const QPointF &point) const;
    QRectF imageRect() const;
    void drawMark(QImage &image, const QPointF &end);
    void paintMark(QPainter &painter, const QPointF &end);
    void pushUndo();
    QImage m_image;
    QVector<QImage> m_undo, m_redo;
    QString m_path;
    Tool m_tool = Tool::Pen;
    QColor m_color = QColor("#ff5454");
    int m_width = 4;
    bool m_dragging = false, m_modified = false, m_editable = true;
    QPointF m_start, m_last;
};
