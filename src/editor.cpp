#include "editor.hpp"
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QtMath>
#include <algorithm>
#include <cmath>

Canvas::Canvas(QWidget *parent) : QWidget(parent) { setMouseTracking(true); setFocusPolicy(Qt::StrongFocus); setAttribute(Qt::WA_OpaquePaintEvent); }
bool Canvas::load(const QString &path, QString *error) {
    QImageReader reader(path); reader.setAutoTransform(true); reader.setAllocationLimit(512);
    QImage image = reader.read();
    if (image.isNull()) { if (error) *error = reader.errorString(); return false; }
    m_image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied); m_path = path;
    m_undo.clear(); m_redo.clear(); m_modified = false; update(); emit statusChanged(); return true;
}
void Canvas::clear() {
    m_image = QImage(); m_path.clear(); m_undo.clear(); m_redo.clear(); m_modified = false;
    update(); emit statusChanged();
}
bool Canvas::save(const QString &path, QString *error) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) { if (error) *error=file.errorString(); return false; }
    QByteArray format = QFileInfo(path).suffix().toLatin1().toLower(); if (format == "jpg") format = "jpeg"; if (format.isEmpty()) format="png";
    QImageWriter writer(&file, format);
    if (!writer.write(m_image)) { if(error) *error=writer.errorString(); file.cancelWriting(); return false; }
    if (!file.commit()) { if(error) *error=file.errorString(); return false; }
    m_path=path; m_modified=false; emit statusChanged(); return true;
}
void Canvas::setTool(Tool tool) { m_tool=tool; setCursor(tool == Tool::Picker ? Qt::CrossCursor : Qt::CrossCursor); }
QRectF Canvas::imageRect() const {
    if (m_image.isNull()) return {};
    QSizeF size=m_image.size(); size.scale(QSizeF(width()-24,height()-24),Qt::KeepAspectRatio);
    return QRectF(QPointF((width()-size.width())/2,(height()-size.height())/2),size);
}
QPointF Canvas::mapPoint(const QPointF &p) const {
    const QRectF r=imageRect(); if(r.isEmpty()) return {};
    return {std::clamp((p.x()-r.x())*m_image.width()/r.width(),0.0,double(m_image.width()-1)), std::clamp((p.y()-r.y())*m_image.height()/r.height(),0.0,double(m_image.height()-1))};
}
void Canvas::paintEvent(QPaintEvent *) {
    QPainter p(this); p.fillRect(rect(), parentWidget() ? parentWidget()->palette().color(QPalette::Window) : palette().color(QPalette::Window)); p.setRenderHint(QPainter::Antialiasing); QPainterPath clip; clip.addRoundedRect(QRectF(rect()),16,16); p.setClipPath(clip); p.fillRect(rect(),palette().color(QPalette::Window));
    if(m_image.isNull()) return;
    p.setRenderHint(QPainter::SmoothPixmapTransform); const auto target=imageRect();p.drawImage(target,m_image);
    if(m_dragging && m_tool!=Tool::Pen){p.save();p.translate(target.topLeft());p.scale(target.width()/m_image.width(),target.height()/m_image.height());paintMark(p,m_last);p.restore();}
}
void Canvas::pushUndo() { m_undo.append(m_image); while(m_undo.size()>1 && (m_undo.size()>20 || qint64(m_undo.size())*m_image.sizeInBytes()>128*1024*1024))m_undo.removeFirst(); m_redo.clear(); }
void Canvas::undo(){ if(m_undo.isEmpty())return; m_redo.append(m_image);m_image=m_undo.takeLast();m_modified=true;update();emit statusChanged(); }
void Canvas::redo(){ if(m_redo.isEmpty())return;m_undo.append(m_image);m_image=m_redo.takeLast();m_modified=true;update();emit statusChanged(); }
void Canvas::mousePressEvent(QMouseEvent *e){
    if(e->button()!=Qt::LeftButton || m_image.isNull() || !imageRect().contains(e->position()))return;
    auto pt=mapPoint(e->position());
    if(m_tool==Tool::Picker){ m_color=m_image.pixelColor(pt.toPoint());emit colorPicked(m_color);return; }
    pushUndo();m_start=m_last=pt;m_dragging=true;emit interactionChanged(true);
    if(m_tool==Tool::Pen){drawMark(m_image,pt);update();}
}
void Canvas::drawMark(QImage &image, const QPointF &end){ QPainter p(&image);paintMark(p,end); }
void Canvas::paintMark(QPainter &p, const QPointF &end){
    p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(m_color,m_width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    const QRectF r=QRectF(m_start,end).normalized();
    switch(m_tool){
    case Tool::Pen:p.drawLine(m_last,end);break;
    case Tool::Line:p.drawLine(m_start,end);break;
    case Tool::Arrow:{p.drawLine(m_start,end);const QLineF line(m_start,end);if(line.length()>0.5){const double a=std::atan2(line.dy(),line.dx()),len=std::max(12.0,double(m_width)*4);p.drawLine(end,end-QPointF(std::cos(a-0.55)*len,std::sin(a-0.55)*len));p.drawLine(end,end-QPointF(std::cos(a+0.55)*len,std::sin(a+0.55)*len));}break;}
    case Tool::Rectangle:p.drawRect(r);break;
    case Tool::Ellipse:p.drawEllipse(r);break;
    case Tool::Picker:break;
    }
}
void Canvas::mouseMoveEvent(QMouseEvent *e){if(!m_dragging)return;const auto pt=mapPoint(e->position());if(m_tool==Tool::Pen)drawMark(m_image,pt);m_last=pt;update();}
void Canvas::mouseReleaseEvent(QMouseEvent *e){
    if(e->button()!=Qt::LeftButton || !m_dragging)return;
    const auto pt=mapPoint(e->position());
    drawMark(m_image,pt);
    m_dragging=false;
    m_modified=true;
    update();
    emit interactionChanged(false);
    emit statusChanged();
}
