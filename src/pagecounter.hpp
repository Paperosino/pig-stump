#pragma once
// Page counter shown under the screenshot.
//
// A child widget rather than part of the carousel's paintEvent: the canvas is
// also a child, so anything the parent draws is covered by it. The pill fades
// with the same spring as the paging controls and stays hidden when idle.

#include "motion.hpp"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QWidget>

class PageCounter : public QWidget {
    Q_OBJECT
public:
    explicit PageCounter(QWidget *parent = nullptr) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_NoSystemBackground);
        setAccessibleName("Номер снимка");
        m_opacity.setStiffness(320);
        m_opacity.setDamping(0.8);
        connect(&m_opacity, &motion::Spring::valueChanged, this, qOverload<>(&QWidget::update));
    }

    void setColors(const QColor &surface, const QColor &onSurface) {
        m_surface = surface;
        m_onSurface = onSurface;
        update();
    }
    void setReducedMotion(bool reduced) { m_opacity.setReducedMotion(reduced); }
    void setPages(int index, int total) {
        m_index = index;
        m_total = total;
        setVisible(total > 1);
        adjustGeometry();
        update();
    }
    // Anchored to the bottom centre of `area`, inside the image margin.
    void placeUnder(const QRect &area) {
        m_area = area;
        adjustGeometry();
    }
    void setRevealed(bool revealed) {
        m_opacity.setTarget(revealed ? 1.0 : 0.0);
        if (revealed)
            raise();
    }
    qreal opacity() const { return m_opacity.value(); }

protected:
    void paintEvent(QPaintEvent *) override {
        const qreal reveal = m_opacity.value();
        if (reveal <= 0.02 || m_total <= 1)
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setOpacity(reveal);
        QColor blob = m_surface;
        blob.setAlphaF(0.88);
        painter.setPen(Qt::NoPen);
        painter.setBrush(blob);
        const QRectF pill = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
        QColor label = m_onSurface;
        label.setAlphaF(0.95);
        painter.setPen(label);
        painter.drawText(pill, Qt::AlignCenter, QString("%1 / %2").arg(m_index + 1).arg(m_total));
    }

private:
    void adjustGeometry() {
        QFont font = this->font();
        if (font.pixelSize() > 0)
            font.setPixelSize(qRound(font.pixelSize() * 1.05));
        else
            font.setPointSizeF(font.pointSizeF() * 1.05);
        font.setBold(true);
        const QFontMetricsF metrics(font);
        const QString text = QString("%1 / %2").arg(qMax(1, m_index + 1)).arg(qMax(1, m_total));
        const int padX = 14, padY = 5;
        const int w = int(metrics.horizontalAdvance(text)) + padX * 2;
        const int h = int(metrics.height()) + padY * 2;
        const QRect anchor = m_area.isValid() ? m_area : QRect(0, 0, parentWidget() ? parentWidget()->width() : 0,
                                                               parentWidget() ? parentWidget()->height() : 0);
        setGeometry(anchor.center().x() - w / 2, anchor.bottom() - h - 4, w, h);
    }

    motion::Spring m_opacity;
    QColor m_surface{30, 30, 46}, m_onSurface{205, 214, 244};
    QRect m_area;
    int m_index = 0, m_total = 0;
};