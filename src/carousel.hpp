#pragma once
// Screenshot carousel: one window, many screenshots.
//
// Each new screenshot joins the strip instead of opening a new window. The
// canvas slides between entries with the shell's spring motion; the current
// index is also reachable with the arrow keys and the edge controls.

#include "editor.hpp"
#include "motion.hpp"
#include "pageedge.hpp"

#include <QElapsedTimer>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QTimer>
#include <QWidget>

class Carousel : public QWidget {
    Q_OBJECT
public:
    explicit Carousel(QWidget *parent = nullptr) : QWidget(parent) {
        setObjectName("carousel");
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName("Снимки экрана");

        m_canvas = new Canvas(this);
        m_canvas->setObjectName("canvas");
        m_canvas->installEventFilter(this);
        connect(m_canvas, &Canvas::interactionChanged, this, [this](bool active) {
            m_dragging = active;
            updateEdgeState();
        });

        m_prev = new PageEdge(false, this);
        m_next = new PageEdge(true, this);
        connect(m_prev, &PageEdge::activated, this, [this] { step(-1); });
        connect(m_next, &PageEdge::activated, this, [this] { step(1); });

        m_slide.setStiffness(240);
        m_slide.setDamping(0.86);
        connect(&m_slide, &motion::Spring::valueChanged, this, [this](qreal) { layoutEntry(); });
        m_badge.setStiffness(320);
        m_badge.setDamping(0.8);
        connect(&m_badge, &motion::Spring::valueChanged, this, qOverload<>(&QWidget::update));

        // Mouse movement only reveals the controls; a timeout hides them again.
        m_idle.setInterval(1600);
        m_idle.setSingleShot(true);
        connect(&m_idle, &QTimer::timeout, this, [this] {
            m_pointerInside = false;
            updateEdgeState();
        });
        m_canvas->setMouseTracking(true);
        setMouseTracking(true);
    }

    // Follows the directory the shell saves screenshots into, so a shot taken
    // while this window is open joins the strip without a second launch.
    void startWatching(const QString &directory) {
        m_directory = directory;
        if (directory.isEmpty())
            return;
        m_seen = currentSnapshot();
        if (m_watchId == 0)
            m_watchId = startTimer(900);
    }

    Canvas *canvas() const { return m_canvas; }
    int count() const { return m_paths.size(); }
    int current() const { return m_index; }

    // Opens a file. An already-open path is selected rather than duplicated.
    bool add(const QString &path, QString *error = nullptr) {
        const QString absolute = QFileInfo(path).absoluteFilePath();
        const int existing = m_paths.indexOf(absolute);
        if (existing >= 0) {
            select(existing, false);
            return true;
        }
        m_paths.append(absolute);
        const int target = m_paths.size() - 1;
        if (m_index < 0) {
            // First entry: select() would return early because the index did
            // not change, so load it directly.
            m_index = target;
            loadEntry(target);
        } else {
            select(target, false);
        }
        emit changed();
        return true;
    }
    // Replaces the strip with a single file, used when the editor is started
    // from the command line or File > Open.
    void reset(const QString &path, QString *error = nullptr) {
        m_paths.clear();
        m_index = -1;
        m_seen.clear();
        if (path.isEmpty()) {
            m_canvas->clear();
            emit changed();
            return;
        }
        add(path, error);
    }

    void setEditing(bool editing) {
        if (m_editing == editing)
            return;
        m_editing = editing;
        m_canvas->setEditable(editing);
        updateEdgeState();
        QTimer::singleShot(m_reduced ? 0 : 160, this, [this] { layoutEntry(); });
    }
    bool editing() const { return m_editing; }

    void setReducedMotion(bool reduced) {
        m_reduced = reduced;
        m_slide.setReducedMotion(reduced);
        m_badge.setReducedMotion(reduced);
        m_prev->setReducedMotion(reduced);
        m_next->setReducedMotion(reduced);
    }
    void setColors(const QColor &surface, const QColor &onSurface) {
        m_surface = surface;
        m_onSurface = onSurface;
        m_prev->setColors(surface, onSurface);
        m_next->setColors(surface, onSurface);
        update();
    }

    // Starts watching for screenshots saved by the shell after the window opened.
    void watch(const QString &directory) {
        m_directory = directory;
        if (directory.isEmpty())
            return;
        m_seen = currentSnapshot();
    }
    void adoptPending() {
        if (m_directory.isEmpty())
            return;
        const auto files = currentSnapshot();
        for (const auto &path : files)
            if (!m_seen.contains(path))
                add(path);
        m_seen = files;
    }

signals:
    void changed();
    void statusChanged();

protected:
    void timerEvent(QTimerEvent *event) override {
        if (event->timerId() == m_watchId) {
            adoptPending();
            return;
        }
        QWidget::timerEvent(event);
    }
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        const int edge = qMax(34, int(width() * 0.055));
        m_prev->setGeometry(0, 0, edge, height());
        m_next->setGeometry(width() - edge, 0, edge, height());
        layoutEntry();
    }
    void keyPressEvent(QKeyEvent *event) override {
        switch (event->key()) {
        case Qt::Key_Left:
            step(-1);
            return;
        case Qt::Key_Right:
            step(1);
            return;
        case Qt::Key_Escape:
            if (m_editing) {
                setEditing(false);
                return;
            }
            break;
        default:
            break;
        }
        QWidget::keyPressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        reveal();
        QWidget::mouseMoveEvent(event);
    }
    void enterEvent(QEnterEvent *event) override {
        reveal();
        QWidget::enterEvent(event);
    }
    void leaveEvent(QEvent *event) override {
        m_pointerInside = false;
        updateEdgeState();
        QWidget::leaveEvent(event);
    }
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (watched == m_canvas) {
            switch (event->type()) {
            case QEvent::Enter:
            case QEvent::MouseMove:
                reveal();
                break;
            case QEvent::Leave:
                m_pointerInside = false;
                updateEdgeState();
                break;
            default:
                break;
            }
        }
        return QWidget::eventFilter(watched, event);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        // Neighbouring entries peek in from the side while the canvas slides,
        // which reads as a strip rather than a single image.
        const qreal offset = m_slide.value();
        if (std::abs(offset) > 0.5) {
            const qreal gap = gapWidth();
            for (int delta : {-1, 1}) {
                const int target = m_index + delta;
                if (target < 0 || target >= m_images.size())
                    continue;
                const QImage &image = m_images[target];
                if (image.isNull())
                    continue;
                const QRectF area = entryRect();
                QRectF box = area;
                const QSizeF scaled = image.size().scaled(area.size().toSize(), Qt::KeepAspectRatio);
                box = QRectF(QPointF(0, 0), scaled);
                box.moveCenter(area.center());
                box.translate(QPointF(offset * (area.width() + gap) + delta * (area.width() + gap) * 1.0, 0));

                painter.setOpacity(qBound(0.0, 1.0 - std::abs(offset) * 1.6, 1.0) * 0.55);
                QPainterPath clip;
                clip.addRoundedRect(box, radius(), radius());
                painter.save();
                painter.setClipPath(clip);
                painter.drawImage(box, image);
                painter.restore();
            }
            painter.setOpacity(1.0);
        }
        // Page badge: "2 / 5" with the shell's blob-like pill.
        if (m_paths.size() > 1) {
            const qreal reveal = m_badge.value();
            if (reveal > 0.02) {
                painter.setOpacity(reveal);
                const QString text = QString("%1 / %2").arg(m_index + 1).arg(m_paths.size());
                QFont font = painter.font();
                font.setPointSizeF(font.pointSizeF() * 1.02);
                font.setBold(true);
                painter.setFont(font);
                const QFontMetricsF metrics(font);
                const qreal padX = 13, padY = 6;
                const QRectF pill(22, height() - metrics.height() - padY * 2 - 22,
                                  metrics.horizontalAdvance(text) + padX * 2, metrics.height() + padY * 2);
                QColor blob = m_surface;
                blob.setAlphaF(0.86);
                painter.setPen(Qt::NoPen);
                painter.setBrush(blob);
                painter.drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
                painter.setPen(m_onSurface);
                painter.drawText(pill, Qt::AlignCenter, text);
            }
            painter.setOpacity(1.0);
        }
    }

public:
    // Slides to a neighbouring entry. Direction -1/1 keeps the motion coherent
    // with the arrow that was used.
    void step(int direction) {
        if (m_paths.size() < 2)
            return;
        int target = m_index + direction;
        if (target < 0)
            target = m_paths.size() - 1;
        if (target >= m_paths.size())
            target = 0;
        select(target, true);
    }

    void select(int index, bool animate = true) {
        if (index < 0 || index >= m_paths.size() || index == m_index)
            return;
        const qreal direction = index > m_index ? 1 : -1;
        m_index = index;
        loadEntry(index);

        if (m_reduced || !animate) {
            m_slide.reset(0);
        } else {
            m_slide.reset(direction);
            m_slide.setTarget(0);
            m_badge.reset(0.0);
        }
        m_badge.setTarget(1.0);
        layoutEntry();
        updateEdgeState();
        emit changed();
        emit statusChanged();
    }

private:
    void loadEntry(int index) {
        m_images.clear();
        for (const auto &path : m_paths) {
            QImage image;
            image.load(path);
            m_images.append(image);
        }
        m_canvas->load(m_paths.value(index));
        m_canvas->setEditable(m_editing);
    }
    QRectF entryRect() const {
        const qreal pad = 14;
        return QRectF(pad, pad, width() - pad * 2, height() - pad * 2);
    }
    qreal radius() const { return 18; }
    qreal gapWidth() const { return width() * 0.06; }
    void layoutEntry() {
        const qreal offset = m_slide.value();
        QRectF area = entryRect();
        const int edge = qMax(34, int(width() * 0.055));
        area.adjust(edge * 0.35, 0, -edge * 0.35, 0);
        area.translate(QPointF(-offset * (area.width() + gapWidth()), 0));
        // The canvas is a child widget: setWindowOpacity would apply to a window
        // and silently do nothing here. The slide animation moves it instead.
        m_canvas->setGeometry(area.toRect());
    }
    void reveal() {
        m_pointerInside = true;
        updateEdgeState();
        m_idle.start();
    }
    void updateEdgeState() {
        // Hidden while drawing too: a paging control must never sit under the
        // pointer during a stroke.
        const bool suppressed = m_editing || m_dragging || !m_pointerInside;
        m_prev->setSuppressed(suppressed);
        m_next->setSuppressed(suppressed);
        m_prev->setRevealed(m_pointerInside);
        m_next->setRevealed(m_pointerInside);
        m_prev->setAvailable(m_paths.size() > 1);
        m_next->setAvailable(m_paths.size() > 1);
    }
    // Files the shell may have saved after this window opened.
    QStringList currentSnapshot() const {
        QDir dir(m_directory);
        QStringList files;
        if (!dir.exists())
            return files;
        const auto entries = dir.entryInfoList({"Screenshot-*.png"}, QDir::Files, QDir::Time);
        for (const auto &entry : entries)
            files.append(entry.absoluteFilePath());
        return files;
    }

    Canvas *m_canvas = nullptr;
    PageEdge *m_prev = nullptr;
    PageEdge *m_next = nullptr;
    motion::Spring m_slide, m_badge;
    QTimer m_idle;
    QStringList m_paths, m_seen;
    QList<QImage> m_images;
    QString m_directory;
    int m_index = -1;
    bool m_editing = false, m_reduced = false, m_pointerInside = false, m_dragging = false;
    int m_watchId = 0;
    QColor m_surface{30, 30, 46}, m_onSurface{205, 214, 244};
};