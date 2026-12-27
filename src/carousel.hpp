#pragma once
// Screenshot carousel: one window, many screenshots.
//
// Each new screenshot joins the strip instead of opening a new window. The
// canvas slides between entries with the shell's spring motion; the current
// index is also reachable with the arrow keys and the edge controls.

#include "editor.hpp"
#include "motion.hpp"
#include "pagecounter.hpp"
#include "pageedge.hpp"

#include <QApplication>
#include <QElapsedTimer>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSet>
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
        connect(m_canvas, &Canvas::statusChanged, this, [this] {
            if (m_index >= 0)
                m_documents[m_index] = m_canvas->document();
        });
        connect(m_canvas, &Canvas::interactionChanged, this, [this](bool active) {
            m_dragging = active;
            updateEdgeState();
        });

        m_counter = new PageCounter(this);
        m_prev = new PageEdge(false, this);
        m_next = new PageEdge(true, this);
        connect(m_prev, &PageEdge::activated, this, [this] { step(-1); });
        connect(m_next, &PageEdge::activated, this, [this] { step(1); });

        m_slide.setStiffness(240);
        m_slide.setDamping(0.86);
        connect(&m_slide, &motion::Spring::valueChanged, this, [this](qreal) { layoutEntry(); });

        // Mouse movement only reveals the controls; a timeout hides them again.
        m_idle.setInterval(1600);
        m_idle.setSingleShot(true);
        connect(&m_idle, &QTimer::timeout, this, [this] {
            m_pointerInside = false;
            updateEdgeState();
        });
        m_rescan.setSingleShot(true);
        const auto schedule = [this] { m_rescan.start(120); };
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, schedule);
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, schedule);
        connect(&m_rescan, &QTimer::timeout, this, &Carousel::adoptPending);
        m_canvas->setMouseTracking(true);
        setMouseTracking(true);
    }

    // Follows the directory the shell saves screenshots into, so a shot taken
    // while this window is open joins the strip without a second launch.
    void startWatching(const QString &directory) {
        m_rescan.stop();
        const auto paths = m_watcher.directories() + m_watcher.files();
        if (!paths.isEmpty()) m_watcher.removePaths(paths);
        m_seen.clear();
        m_directory = directory.isEmpty() ? QString{} : QDir(directory).absolutePath();
        if (m_directory.isEmpty()) return;
        armDirectory();
        const auto files = currentSnapshot();
        m_seen = QSet<QString>(files.begin(), files.end());
    }

    Canvas *canvas() const { return m_canvas; }
    int count() const { return m_documents.size(); }
    int current() const { return m_index; }
    bool modified(int index) const { return m_documents.at(index).modified(); }
    int indexOf(const QString &path) const {
        const auto absolute = QFileInfo(path).absoluteFilePath();
        for (int i=0; i<count(); ++i)
            if (m_documents.at(i).path == absolute) return i;
        return -1;
    }

    bool add(const QString &path, QString *error = nullptr) {
        const int existing = indexOf(path);
        if (existing >= 0) {
            select(existing, false);
            return true;
        }
        Canvas::Document doc;
        if (!Canvas::read(QFileInfo(path).absoluteFilePath(), doc, error)) return false;
        addDocument(std::move(doc), true);
        return true;
    }

    // A watcher or IPC launch may have opened this path during decoding.
    // Always retain its existing pixels and history in that case.
    void addDocument(Canvas::Document doc, bool activate) {
        const int existing = indexOf(doc.path);
        if (existing >= 0) {
            if (activate) select(existing, false);
            return;
        }
        // Closing this entry must not make a queued scan reopen it.
        rememberSaved(doc.path);
        m_documents.append(std::move(doc));
        if (activate || m_index < 0) {
            select(count()-1, false);
        } else {
            layoutEntry();
            updateEdgeState();
            emit changed();
        }
    }

    bool addImage(const QImage &image) {
        // Match Canvas::read's allocation limit, including expansion to 32 bpp.
        constexpr qint64 limit = 512LL * 1024 * 1024;
        if (m_dragging || image.isNull() || image.sizeInBytes() > limit ||
            qint64(image.width()) * image.height() > limit / 4)
            return false;
        Canvas::Document doc;
        doc.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (doc.image.isNull()) return false;
        doc.image.setDevicePixelRatio(1);
        // Keep path empty and savedKey zero until the first successful Save As.
        m_documents.append(std::move(doc));
        select(count()-1, false);
        return true;
    }

    void removeCurrent() {
        if (m_index < 0 || m_dragging) return;
        const int previous = m_index;
        m_documents.removeAt(previous);
        m_index = -1;
        if (!m_documents.isEmpty()) {
            select(qMin(previous, count()-1), false);
            return;
        }
        m_slide.reset(0);
        m_canvas->clear();
        updateEdgeState();
        emit changed();
    }

    void rememberSaved(const QString &path) {
        const auto absolute = QFileInfo(path).absoluteFilePath();
        if (QFileInfo(absolute).absolutePath() == m_directory)
            m_seen.insert(absolute);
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
        m_counter->setReducedMotion(reduced);
        m_prev->setReducedMotion(reduced);
        m_next->setReducedMotion(reduced);
    }
    void setColors(const QColor &surface, const QColor &onSurface) {
        m_surface = surface;
        m_onSurface = onSurface;
        m_prev->setColors(surface, onSurface);
        m_next->setColors(surface, onSurface);
        m_counter->setColors(surface, onSurface);
        update();
    }

signals:
    void changed();
    void statusChanged();

protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        m_prev->setGeometry(1, (height()-52)/2, 36, 52);
        m_next->setGeometry(width()-37, (height()-52)/2, 36, 52);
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
            if (m_dragging) { m_canvas->cancelInteraction(); return; }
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
        if (std::abs(offset) > 0.005) {
            const qreal gap = gapWidth();
            for (int delta : {-1, 1}) {
                const int target = m_index + delta;
                if (target < 0 || target >= count())
                    continue;
                const QImage &image = m_documents.at(target).image;
                if (image.isNull())
                    continue;
                const QRectF area = entryRect();
                QRectF box = area;
                const QSizeF scaled = image.size().scaled(area.size().toSize(), Qt::KeepAspectRatio);
                box = QRectF(QPointF(0, 0), scaled);
                box.moveCenter(area.center());
                box.translate(QPointF(offset * (area.width() + gap) + delta * (area.width() + gap) * 1.0, 0));

                painter.setOpacity(qBound(0.0, std::abs(offset), 1.0) * 0.55);
                QPainterPath clip;
                clip.addRoundedRect(box, radius(), radius());
                painter.save();
                painter.setClipPath(clip);
                painter.drawImage(box, image);
                painter.restore();
            }
            painter.setOpacity(1.0);
        }
    }

public:
    // Slides to a neighbouring entry. Direction -1/1 keeps the motion coherent
    // with the arrow that was used.
    void step(int direction) {
        if (count() < 2)
            return;
        int target = m_index + direction;
        if (target < 0)
            target = count() - 1;
        if (target >= count())
            target = 0;
        select(target, true);
    }

    void select(int index, bool animate = true) {
        if (m_dragging || index < 0 || index >= count() || index == m_index)
            return;
        const qreal direction = index > m_index ? 1 : -1;
        m_index = index;
        m_canvas->restore(m_documents.at(index));

        if (m_reduced || !animate) {
            m_slide.reset(0);
        } else {
            m_slide.reset(direction);
            m_slide.setTarget(0);
        }
        layoutEntry();
        m_counter->setPages(m_index, count());
        updateEdgeState();
        emit changed();
        emit statusChanged();
    }

private:
    QRectF entryRect() const {
        const qreal pad = 12;
        return QRectF(pad, pad, width() - pad * 2, height() - pad * 2);
    }
    qreal radius() const { return 18; }
    qreal gapWidth() const { return width() * 0.06; }
    void layoutEntry() {
        const qreal offset = m_slide.value();
        QRectF area = entryRect();
        if (count()>1) area.adjust(13, 0, -13, 0);
        area.translate(QPointF(offset * (area.width() + gapWidth()), 0));
        // The canvas is a child widget: setWindowOpacity would apply to a window
        // and silently do nothing here. The slide animation moves it instead.
        m_canvas->setGeometry(area.toRect());
        m_counter->placeUnder(area.toRect());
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
        m_counter->setPages(m_index, count());
        m_prev->setRevealed(m_pointerInside);
        m_next->setRevealed(m_pointerInside);
        // The counter shares the reveal: visible while the pointer is active,
        // faded out on idle and while editing.
        m_counter->setRevealed(m_pointerInside && !m_editing);
        m_prev->setAvailable(count() > 1);
        m_next->setAvailable(count() > 1);
    }
    void armDirectory() {
        // Pictures or Screenshots can be created by the very first capture.
        QString path = m_directory;
        while (!QFileInfo(path).isDir()) {
            const QString parent = QFileInfo(path).absolutePath();
            if (path == parent) return;
            path = parent;
        }
        const auto watched = m_watcher.directories();
        if (watched.contains(path)) return;
        if (m_watcher.addPath(path) && !watched.isEmpty())
            m_watcher.removePaths(watched);
    }

    void adoptPending() {
        if (m_directory.isEmpty()) return;
        if (m_dragging || QApplication::activeModalWidget()) {
            // Defer this notification without touching the disk until idle.
            m_rescan.start(300);
            return;
        }
        armDirectory();
        const auto files = currentSnapshot();
        m_seen.intersect(QSet<QString>(files.begin(), files.end()));
        for (auto it = files.crbegin(); it != files.crend(); ++it) {
            if (m_seen.contains(*it)) continue;
            // A directory watch sees creation but not subsequent writes. Arm
            // the file before reading so even a concurrent final write wins.
            const auto pending = m_watcher.files();
            if (!pending.contains(*it) && pending.size() < 32)
                m_watcher.addPath(*it);
            add(*it);
        }
        // Keep only incomplete files under observation, never closed images.
        for (const auto &path : m_watcher.files())
            if (m_seen.contains(path)) m_watcher.removePath(path);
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
    PageCounter *m_counter = nullptr;
    PageEdge *m_next = nullptr;
    motion::Spring m_slide;
    QTimer m_idle;
    QSet<QString> m_seen;
    QFileSystemWatcher m_watcher;
    QTimer m_rescan;
    QList<Canvas::Document> m_documents;
    QString m_directory;
    int m_index = -1;
    bool m_editing = false, m_reduced = false, m_pointerInside = false, m_dragging = false;
    QColor m_surface{30, 30, 46}, m_onSurface{205, 214, 244};
};