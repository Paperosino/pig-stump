#include "carousel.hpp"
#include "reference.hpp"
#include "editor.hpp"
#include "expressivebutton.hpp"
#include "motion.hpp"
#include "ocr.hpp"
#include "pageedge.hpp"
#include <QApplication>
#include <QIcon>
#include <QBuffer>
#include <QButtonGroup>
#include <QClipboard>
#include <QInputDialog>
#include <QLineEdit>
#include <QCloseEvent>
#include <QColorDialog>
#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QDropEvent>
#include <QImageReader>
#include <QMimeData>
#include <QUrl>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLibraryInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMainWindow>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QPropertyAnimation>
#include <QProxyStyle>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSlider>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QtConcurrentRun>

class DialogStyle final : public QProxyStyle {
public:
  int styleHint(StyleHint hint, const QStyleOption *opt, const QWidget *widget,
                QStyleHintReturn *data) const override {
    if (hint == SH_DialogButtonBox_ButtonsHaveIcons)
      return 0;
    return QProxyStyle::styleHint(hint, opt, widget, data);
  }
};

static void setupDialogs(QApplication &app) {
  app.setStyle(new DialogStyle);
  auto translations = new QTranslator(&app);
  if (translations->load("qtbase_ru",
                         QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
    app.installTranslator(translations);
}

class Window : public QMainWindow {
public:
  explicit Window(const QString &path) {
    configPath =
        qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + "/.config") +
        "/hics/shell.json";
    QFile cfg(configPath);
    bool reduced = false;
    if (cfg.open(QIODevice::ReadOnly))
      reduced = QJsonDocument::fromJson(cfg.readAll())
                    .object()
                    .value("appearance")
                    .toObject()
                    .value("reducedMotion")
                    .toBool();
    const int fontId =
        QFontDatabase::addApplicationFont(":/pig-stump/material.ttf");
    const auto families = QFontDatabase::applicationFontFamilies(fontId);
    QFont iconFont(families.isEmpty()
                       ? QStringLiteral("Material Symbols Rounded")
                       : families.first());
    auto iconButton = [&](ushort glyph, const QString &label) {
      auto button = new ExpressiveButton(QString(QChar(glyph)));
      button->setFont(iconFont);
      button->setProperty("materialIcon", true);
      button->setAccessibleName(label);
      button->setToolTip(label);
      return button;
    };
    setWindowTitle("Pig Stump");
    setAcceptDrops(true);
    resize(1120, 760);
    setMinimumSize(420, 350);
    auto root = new QWidget;
    root->setObjectName("root");
    auto layout = new QVBoxLayout(root);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(4);
    setCentralWidget(root);
    auto bar = new QHBoxLayout;
    bar->setSpacing(4);
    header = bar;
    layout->addLayout(bar);
    paletteRow = new QHBoxLayout;
    layout->addLayout(paletteRow);
    auto workspace = new QHBoxLayout;
    workspace->setSpacing(8);
    layout->addLayout(workspace, 1);
    toolsScroll = new QScrollArea;
    toolsScroll->setAccessibleName("Инструменты");
    toolsScroll->setWidgetResizable(true);
    toolsScroll->setFrameShape(QFrame::NoFrame);
    toolsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    toolsScroll->setFixedWidth(116);
    auto tools = new QWidget;
    tools->setObjectName("tools");
    auto rail = new QVBoxLayout(tools);
    rail->setContentsMargins(5, 6, 5, 6);
    rail->setSpacing(8);
    auto grid = new QGridLayout;
    grid->setSpacing(2);
    rail->addLayout(grid);
    toolsScroll->setWidget(tools);
    workspace->addWidget(toolsScroll);
    auto capture = iconButton(0xf7d2, "Новый снимок области через HICS (Ctrl+N)");
    capture->setObjectName("captureArea");
    capture->setToolTip("Выделить область (Ctrl+N)\n"
                        "Заморозить экран перед выделением (ПКМ или Ctrl+Shift+N)");
    capture->setFilledAccent(true);
    capture->setVisible(!QStandardPaths::findExecutable("hics").isEmpty());
    auto paste = iconButton(0xe14f, "Вставить снимок из буфера (Ctrl+V)");
    bar->addWidget(capture);
    auto open = iconButton(0xe2c8, "Открыть изображение");
    ocr = iconButton(0xf1c6, "Скопировать текст со снимка");
    ocr->setToolTip("Скопировать текст со снимка (Ctrl+Shift+T)");
    connect(ocr, &QPushButton::clicked, this, [this] {
      const auto image = canvas->image();
      if (image.isNull() || canvas->interacting() || recognizing)
        return;
      if (qint64(image.width()) * image.height() > 4096 * 2160) {
        status->setText(
            "Сначала кадрируйте снимок до 4096 × 2160 пикселей или меньше");
        return;
      }
      recognizing = true;
      ocr->setEnabled(false);
      status->setText("Распознавание текста…");
      auto watcher = new QFutureWatcher<Recognition>(this);
      connect(watcher, &QFutureWatcher<Recognition>::finished, this,
              [this, watcher] {
                const auto result = watcher->result();
                watcher->deleteLater();
                recognizing = false;
                refresh();
                if (!result.error.isEmpty()) {
                  status->setText(result.error);
                  return;
                }
                QApplication::clipboard()->setText(result.text);
                status->setText("Текст скопирован");
              });
      watcher->setFuture(QtConcurrent::run(recognizeText, image));
    });
    copy = iconButton(0xe14d, "Копировать изображение");
    save = iconButton(0xe161, "Сохранить как…");
    save->setObjectName("primary");
    save->setFilledAccent(true);
    closeImage = iconButton(0xe5cd, "Закрыть снимок");
    closeImage->setToolTip("Закрыть снимок (Ctrl+W)");
    auto actions = new QHBoxLayout;
    actions->setSpacing(2);
    bar->addWidget(open);
    bar->addWidget(paste);
    auto hint = new QLabel("Откройте снимок или нажмите Ctrl+V");
    hintLabel = hint;
    hint->setWordWrap(true);
    hint->setMaximumHeight(44);
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    hint->setAlignment(Qt::AlignCenter);
    bar->addStretch();
    bar->addStretch();
    pin = iconButton(0xf10d, "Закрепить копию снимка поверх окон (Ctrl+P)");
    connect(pin, &QPushButton::clicked, this, [this, iconFont, reduced] {
      if (canvas->interacting() || canvas->image().isNull()) return;
      if (referenceCount >= 8) {
        status->setText("Уже закреплено 8 снимков. Закройте один из них.");
        return;
      }
      auto reference = new ReferenceWindow(canvas->image(),screen(),palette(),iconFont,reduced);
      ++referenceCount;
      connect(reference,&QObject::destroyed,this,[this]{ --referenceCount; });
      reference->show();
      status->setText("Копия открыта · Колесо — размер · Esc — закрыть");
      status->setToolTip(reference->toolTip());
    });
    for (auto b : {pin, ocr, copy, save, closeImage})
      actions->addWidget(b);
    actions->setContentsMargins(0, 2, 0, 0);
    bar->addLayout(actions);
    bar->setAlignment(actions, Qt::AlignTop);
    carousel = new Carousel;
    workspace->addWidget(carousel, 1);
    canvas = carousel->canvas();
    auto footer = new QHBoxLayout;
    paletteBar = new QWidget;
    paletteBar->setObjectName("paintOptions");
    auto options = new QHBoxLayout(paletteBar);
    options->setContentsMargins(0,0,0,0);
    options->setSpacing(4);
    auto colors = new QGridLayout;
    colors->setSpacing(1);
    options->addLayout(colors);
    paletteRow->addWidget(paletteBar,0,Qt::AlignCenter);
    tools->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    toolsScroll->setAlignment(Qt::AlignTop);
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setObjectName("subtitle");
    status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    footer->addWidget(status, 1);
    footer->addWidget(hint,2);
    auto dimensions = new QLabel;
    dimensions->setObjectName("subtitle");
    info = dimensions;
    footer->addWidget(info);
    zoomBar = new QWidget;
    zoomBar->setObjectName("zoomBar");
    auto zoomLayout = new QHBoxLayout(zoomBar);
    zoomLayout->setContentsMargins(2, 2, 2, 2);
    zoomLayout->setSpacing(1);
    auto zoomButton = [=](const QString &text, const QString &label) {
      auto button = new QPushButton(text);
      button->setAccessibleName(label);
      button->setToolTip(label);
      button->setFocusPolicy(Qt::TabFocus);
      button->setCursor(Qt::PointingHandCursor);
      button->setMinimumSize(28,26);
      button->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
      zoomLayout->addWidget(button);
      return button;
    };
    auto minus = zoomButton("−","Отдалить (Ctrl+−)");
    auto percent = zoomButton("", "100% (Ctrl+1) · Вписать (Ctrl+0) · Ctrl+колесо — масштаб · СКМ — перемещение");
    auto plus = zoomButton("+","Приблизить (Ctrl++)");
    auto fit = zoomButton("Вписать","Показать весь снимок (Ctrl+0)");
    footer->addWidget(zoomBar);
    connect(minus, &QPushButton::clicked, this, [this]{canvas->zoom(.8);});
    connect(plus, &QPushButton::clicked, this, [this]{canvas->zoom(1.25);});
    connect(percent, &QPushButton::clicked, this, [this]{
      if (!canvas->fitted() && qFuzzyCompare(canvas->scale(),1.)) canvas->fit();
      else canvas->actualSize();
    });
    connect(fit, &QPushButton::clicked, canvas, &Canvas::fit);
    auto syncZoom = [this, percent, fit] {
      const auto ratio = canvas->scale()*100;
      percent->setText(QString::number(ratio, 'f', ratio < 10 ? 1 : 0) + "%");
      fit->setEnabled(!canvas->fitted());
    };
    connect(canvas, &Canvas::viewChanged, this, syncZoom);
    connect(canvas, &Canvas::statusChanged, this, syncZoom);
    syncZoom();
    layout->addLayout(footer);
    connect(paste, &QPushButton::clicked, this, [this] {
      if (canvas->interacting())
        return;
      const auto image = QApplication::clipboard()->image();
      if (image.isNull())
        status->setText("В буфере обмена нет изображения");
      else if (!carousel->addImage(image))
        status->setText("Не удалось вставить изображение · лимит 512 МиБ");
    });
    const auto requestCapture = [this, capture](bool freeze) {
      if (!capture->isVisible() || !capture->isEnabled() || canvas->interacting())
        return;
      auto picker = new QProcess(this);
      auto deadline = new QTimer(picker);
      deadline->setSingleShot(true);
      connect(deadline, &QTimer::timeout, picker, &QProcess::kill);
      auto failed = [this, capture, deadline, picker] {
        picker->deleteLater();
        deadline->stop();
        capture->setEnabled(true);
        setWindowState(windowState() & ~Qt::WindowMinimized);
        status->setText("Не удалось открыть выделение области. Проверьте, "
                        "запущена ли HICS.");
      };
      connect(picker, &QProcess::errorOccurred, this,
              [failed](QProcess::ProcessError e) {
                if (e == QProcess::FailedToStart)
                  failed();
              });
      connect(picker, &QProcess::finished, this,
              [failed, capture, deadline, picker](int code,
                                                  QProcess::ExitStatus exit) {
                deadline->stop();
                capture->setEnabled(true);
                if (code || exit != QProcess::NormalExit)
                  failed();
                else
                  picker->deleteLater();
              });
      capture->setEnabled(false);
      showMinimized();
      deadline->start(8000);
      picker->start("hics", {"screenshot", freeze ? "--freeze" : "--region"});
    };
    connect(capture, &QPushButton::clicked, this,
            [requestCapture] { requestCapture(false); });
    capture->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(capture, &QWidget::customContextMenuRequested, this,
            [requestCapture] { requestCapture(true); });
    auto group = new QButtonGroup(this);
    group->setExclusive(true);
    auto addTool = [&](ushort glyph, Canvas::Tool tool, const QString &tip) {
      auto button = iconButton(glyph, tip);
      button->setCheckable(true);
      button->setFilledAccent(true);
      group->addButton(button, static_cast<int>(tool));
      const int slot = grid->count();
      grid->addWidget(button, slot / 2, slot % 2);
      connect(button, &QPushButton::clicked, this, [this, tool, group] {
        if (tool == Canvas::Tool::Caption && !editCaption()) {
          group->button(static_cast<int>(canvas->tool()))->setChecked(true);
          return;
        }
        canvas->setTool(tool);
        canvas->setFocus();
        refresh();
        if (tool == Canvas::Tool::Crop)
          status->setText("Выделите область мышью · Esc — отменить");
      });
      return button;
    };
    addTool(0xe746, Canvas::Tool::Pen, "Рисование от руки")->setChecked(true);
    addTool(0xf108, Canvas::Tool::Line, "Линия · Shift — шаг 45°");
    addTool(0xe941, Canvas::Tool::Arrow, "Стрелка · Shift — шаг 45°");
    addTool(0xeb54, Canvas::Tool::Rectangle, "Прямоугольник · Shift — квадрат");
    addTool(0xef4a, Canvas::Tool::Ellipse, "Овал · Shift — круг");
    addTool(0xe3b8, Canvas::Tool::Picker, "Взять цвет из снимка");
    auto caption = addTool(0xe264, Canvas::Tool::Caption, "Подпись (T)");
    auto fill = addTool(0xe23a, Canvas::Tool::Fill, "Заливка прямоугольника (F)");
    auto highlight = addTool(0xe6d1, Canvas::Tool::Highlight, "Маркер (H)");
    auto redact =
        addTool(0xe8f5, Canvas::Tool::Redact, "Закрыть данные чёрным (B)");
    auto step = addTool(0xe400, Canvas::Tool::Step, "Пронумеровать шаги (N)");
    auto loupe = addTool(0xe8ff, Canvas::Tool::Loupe, "Лупа ×2 (L)");
    auto spotlight = addTool(0xe3dc, Canvas::Tool::Spotlight, "Фокус (S)");
    auto crop = addTool(0xe3be, Canvas::Tool::Crop, "Кадрировать");
    crop->setToolTip("Кадрировать (C) · выделите область мышью");

    auto updateHint = [=, this] {
      paletteBar->setVisible(!canvas->image().isNull());
      paletteBar->setEnabled(!redact->isChecked() && !crop->isChecked());
      if (canvas->image().isNull())
        hint->setText("Откройте снимок или нажмите Ctrl+V");
      else if (loupe->isChecked())
        hint->setText("Выделите деталь для увеличения вдвое");
      else if (spotlight->isChecked())
        hint->setText("Выделите область, чтобы затемнить фон");
      else if (caption->isChecked())
        hint->setText("Перетащите подпись · T — изменить текст");
      else if (step->isChecked())
        hint->setText(QString("Шаг %1 · щёлкните на снимке")
                          .arg(canvas->document().step));
      else if (redact->isChecked())
        hint->setText("Выделите область для чёрной заливки");
      else if (highlight->isChecked())
        hint->setText("Маркер · выделите область цветом");
      else if (auto active = group->checkedButton())
        hint->setText(active->accessibleName());
      hint->setToolTip(hint->text());
    };
    updateHint();
    connect(group, &QButtonGroup::buttonClicked, this, updateHint);
    connect(canvas, &Canvas::statusChanged, this, updateHint);
    auto transforms = new QGridLayout;
    transforms->setSpacing(2);
    rail->insertLayout(1, transforms);
    auto left = iconButton(0xe419, "Повернуть влево");
    auto right = iconButton(0xe41a, "Повернуть вправо");
    transforms->addWidget(left, 0, 0);
    transforms->addWidget(right, 0, 1);
    connect(left, &QPushButton::clicked, this, [this] { canvas->rotate(-90); });
    connect(right, &QPushButton::clicked, this, [this] { canvas->rotate(90); });
    undoButton = iconButton(0xe166, "Отменить");
    redoButton = iconButton(0xe15a, "Повторить");
    transforms->addWidget(undoButton, 1, 0);
    transforms->addWidget(redoButton, 1, 1);
    connect(undoButton, &QPushButton::clicked, canvas, &Canvas::undo);
    connect(redoButton, &QPushButton::clicked, canvas, &Canvas::redo);
    for (const char *color : {"#ff5454", "#ffb86c", "#f1fa8c", "#50fa7b",
                              "#8be9fd", "#bd93f9", "#ffffff", "#202020"}) {
      auto swatch = new ExpressiveButton;
      swatch->setProperty("swatch", true);
      swatch->setSwatch(QColor(color));
      swatch->setToolTip(QString::fromLatin1(color));
      swatch->setAccessibleName(QString("Цвет %1").arg(color));
      const int index = swatches.size();
      colors->addWidget(swatch, 0, index, Qt::AlignCenter);
      swatches.append(swatch);
      connect(swatch, &QPushButton::clicked, this,
              [this, color] { selectColor(QColor(color)); });
    }
    selectColor(currentColor);
    auto custom = iconButton(0xe40a, "Выбрать цвет…");
    custom->setFixedSize(30,32);
    colors->addWidget(custom, 0, swatches.size(), Qt::AlignCenter);
    auto width = new QSlider(Qt::Horizontal);
    width->setRange(1, 32);
    width->setValue(4);
    width->setAccessibleName("Толщина линии");
    width->setToolTip("Толщина линии");
    width->setMinimumWidth(44);
    width->setMaximumWidth(105);
    width->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    options->addWidget(width);
    auto pixels = new QLabel("4 px");
    pixels->setMinimumWidth(pixels->fontMetrics().horizontalAdvance("32 px"));
    pixels->setAlignment(Qt::AlignCenter);
    options->addWidget(pixels);
    auto updateSize = [=] {
      const auto label = caption->isChecked() ? "Размер текста" : "Толщина линии";
      width->setToolTip(label);
      width->setAccessibleName(label);
      pixels->setText(QString("%1 px").arg(caption->isChecked() ? 8 + 6*width->value() : width->value()));
    };
    connect(width, &QSlider::valueChanged, pixels, updateSize);
    connect(group, &QButtonGroup::buttonClicked, pixels, updateSize);
    connect(width, &QSlider::valueChanged, canvas, &Canvas::setWidth);
    connect(custom, &QPushButton::clicked, this, [this] {
      auto color = QColorDialog::getColor(currentColor, this, "Цвет линии",
                                          QColorDialog::DontUseNativeDialog);
      if (color.isValid())
        selectColor(color);
    });
    connect(canvas, &Canvas::colorPicked, this, [this](const QColor &c) {
      selectColor(c);
      status->setText("Выбран цвет " + c.name());
    });
    connect(open, &QPushButton::clicked, this, [this] {
      auto file = chooseFile();
      if (!file.isEmpty())
        openFile(file);
    });
    connect(closeImage, &QPushButton::clicked, this, [this] {
      if (!canvas->interacting() && discardChanges())
        carousel->removeCurrent();
    });
    connect(copy, &QPushButton::clicked, this, [this] {
      const QImage snapshot = canvas->image();
      if (snapshot.isNull() || canvas->interacting())
        return;
      // Keep the clipboard available after exit without writing a temporary
      // file.
      if (QApplication::platformName().startsWith("wayland")) {
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (snapshot.save(&buffer, "PNG")) {
          auto process = new QProcess(this);
          auto done = [this, process, snapshot](bool success) {
            if (process != publisher)
              return;
            publisher = nullptr;
            if (!success)
              QApplication::clipboard()->setImage(snapshot);
            status->setText(success ? "Изображение скопировано"
                                    : "Скопировано в буфер Qt");
            process->deleteLater();
          };
          if (publisher) {
            auto previous = publisher.data();
            publisher = nullptr;
            previous->kill();
            previous->deleteLater();
          }
          publisher = process;
          connect(process, &QProcess::errorOccurred, this,
                  [done](auto) { done(false); });
          connect(process, &QProcess::finished, this,
                  [done](int code, QProcess::ExitStatus exit) {
                    done(code == 0 && exit == QProcess::NormalExit);
                  });
          connect(process, &QProcess::started, this, [process, png] {
            process->write(png);
            process->closeWriteChannel();
          });
          QTimer::singleShot(5000, process, [process] {
            if (process->state() != QProcess::NotRunning)
              process->kill();
          });
          process->start("wl-copy", {"--type", "image/png"});
          return;
        }
      }
      QApplication::clipboard()->setImage(snapshot);
      status->setText("Изображение скопировано");
    });
    connect(save, &QPushButton::clicked, this, [this] { saveAs(); });
    connect(canvas, &Canvas::statusChanged, this, [this] { refresh(); });
    connect(carousel, &Carousel::changed, this, [this] { refresh(); });
    auto shortcut = [this](const QKeySequence &key, auto fn) {
      auto s = new QShortcut(key, this);
      connect(s, &QShortcut::activated, this, fn);
    };
    shortcut(QKeySequence("Ctrl++"), [plus] { plus->click(); });
    shortcut(QKeySequence("Ctrl+="), [plus] { plus->click(); });
    shortcut(QKeySequence("Ctrl+-"), [minus] { minus->click(); });
    shortcut(QKeySequence("Ctrl+0"), [this] { canvas->fit(); });
    shortcut(QKeySequence("Ctrl+1"), [this] { canvas->actualSize(); });
    shortcut(QKeySequence("Ctrl+P"), [this] { pin->click(); });
    shortcut(QKeySequence::Paste, [paste] { paste->click(); });
    shortcut(QKeySequence::New, [capture] { capture->click(); });
    shortcut(QKeySequence("Ctrl+Shift+N"), [requestCapture] { requestCapture(true); });
    shortcut(QKeySequence("L"), [loupe] { loupe->click(); });
    shortcut(QKeySequence("S"), [spotlight] { spotlight->click(); });
    shortcut(QKeySequence("T"), [caption] { caption->click(); });
    shortcut(QKeySequence("F"), [fill] { fill->click(); });
    shortcut(QKeySequence("H"), [highlight] { highlight->click(); });
    shortcut(QKeySequence("B"), [redact] { redact->click(); });
    shortcut(QKeySequence("N"), [step] { step->click(); });
    shortcut(QKeySequence::Undo, [this] { canvas->undo(); });
    shortcut(QKeySequence::Redo, [this] { canvas->redo(); });
    shortcut(QKeySequence("Ctrl+Shift+T"), [this] { ocr->click(); });
    shortcut(QKeySequence::Copy, [this] { copy->click(); });
    shortcut(QKeySequence("Ctrl+W"), [this] { closeImage->click(); });
    shortcut(QKeySequence("C"), [crop] { crop->click(); });
    shortcut(QKeySequence("Ctrl+R"), [right] { right->click(); });
    shortcut(QKeySequence("Ctrl+Shift+R"), [left] { left->click(); });
    shortcut(QKeySequence("PgUp"), [this] { carousel->step(-1); });
    shortcut(QKeySequence("PgDown"), [this] { carousel->step(1); });
    shortcut(QKeySequence::Save, [this] { saveCurrent(); });
    shortcut(QKeySequence::SaveAs, [this] { saveAs(); });
    shortcut(QKeySequence::Open, [open] { open->click(); });
    const QString state = qEnvironmentVariable(
        "XDG_STATE_HOME", QDir::homePath() + "/.local/state");
    schemePath = state + "/hics/scheme.json";
    watcher = new QFileSystemWatcher(this);
    const auto dir = QFileInfo(schemePath).absolutePath();
    if (QDir(dir).exists())
      watcher->addPath(dir);
    if (QFile::exists(schemePath))
      watcher->addPath(schemePath);
    const auto configDir = QFileInfo(configPath).absolutePath();
    if (QDir(configDir).exists())
      watcher->addPath(configDir);
    if (QFile::exists(configPath))
      watcher->addPath(configPath);
    auto changed = [this] {
      for (const auto &path : {schemePath, configPath})
        if (QFile::exists(path) && !watcher->files().contains(path))
          watcher->addPath(path);
      applyTheme();
    };
    connect(watcher, &QFileSystemWatcher::fileChanged, this,
            [changed](const QString &) { changed(); });
    connect(watcher, &QFileSystemWatcher::directoryChanged, this,
            [changed](const QString &) { changed(); });
    applyTheme();
    refresh();
    if (!path.isEmpty())
      QTimer::singleShot(0, this, [this, path] { openFile(path); });
    // Another launch forwards its path here instead of opening a second window.
    QLocalServer::removeServer("pig-stump-session");
    carousel->startWatching(
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) +
        "/Screenshots");
    server = new QLocalServer(this);
    server->listen("pig-stump-session");
    connect(server, &QLocalServer::newConnection, this, [this] {
      while (auto socket = server->nextPendingConnection()) {
        // A launch sends one UTF-8 path and LF. An empty path just raises us.
        socket->setReadBufferSize(16 * 1024);
        connect(socket, &QLocalSocket::disconnected, socket,
                &QLocalSocket::deleteLater);
        QTimer::singleShot(5000, socket, &QLocalSocket::deleteLater);
        const auto receive = [this, socket] {
          if (!socket->canReadLine())
            return;
          auto line = socket->readLine();
          line.chop(1);
          socket->close();
          if (isMinimized())
            setWindowState(windowState() & ~Qt::WindowMinimized);
          show();
          raise();
          activateWindow();
          if (!line.isEmpty())
            openFile(QString::fromUtf8(line));
        };
        connect(socket, &QLocalSocket::readyRead, this, receive);
        receive();
      }
    });
    if (!reduced) {
      auto effect = new QGraphicsOpacityEffect(root);
      root->setGraphicsEffect(effect);
      auto anim = new QPropertyAnimation(effect, "opacity", effect);
      anim->setDuration(160);
      anim->setStartValue(0.0);
      anim->setEndValue(1.0);
      connect(anim, &QPropertyAnimation::finished, root, [root] {
        QTimer::singleShot(0, root,
                           [root] { root->setGraphicsEffect(nullptr); });
      });
      anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
  }

protected:
  void resizeEvent(QResizeEvent *event) override {
    QMainWindow::resizeEvent(event);

    hintLabel->setVisible(width() >= 850);
    info->setVisible(width() >= 550);
    const bool wide = width() >= 820;
    if (wide != (header->indexOf(paletteBar) >= 0)) {
      if (wide) {
        paletteRow->removeWidget(paletteBar);
        header->insertWidget(4, paletteBar);
      } else {
        header->removeWidget(paletteBar);
        paletteRow->addWidget(paletteBar,0,Qt::AlignCenter);
      }
    }
  }
  static constexpr int dropLimit = 12;
  bool loadingDrop = false;

  bool canImport(const QDropEvent *event) const {
    if (loadingDrop || canvas->interacting() ||
        QApplication::activeModalWidget() ||
        !event->possibleActions().testFlag(Qt::CopyAction))
      return false;
    const auto urls = event->mimeData()->urls();
    for (const auto &url : urls.mid(0, dropLimit))
      if (url.isLocalFile() && url.host().isEmpty())
        return true;
    return false;
  }

  void dragEnterEvent(QDragEnterEvent *event) override {
    if (canImport(event)) {
      event->setDropAction(Qt::CopyAction);
      event->accept();
    }
  }

  void dropEvent(QDropEvent *event) override {
    if (!canImport(event))
      return;
    event->setDropAction(Qt::CopyAction);
    event->accept();
    const auto urls = event->mimeData()->urls();
    QStringList batch;
    qsizetype total = urls.size();
    for (const auto &url : urls.mid(0, dropLimit)) {
      if (!url.isLocalFile() || !url.host().isEmpty())
        continue;
      const auto path = QDir::cleanPath(url.toLocalFile());
      if (batch.contains(path))
        --total;
      else
        batch.append(path);
    }
    loadingDrop = true;
    status->setText("Открываем изображения…");
    using Documents = QList<Canvas::Document>;
    auto watcher = new QFutureWatcher<Documents>(this);
    const auto before = canvas->image().cacheKey();
    connect(watcher, &QFutureWatcher<Documents>::finished, this,
            [this, watcher, before, total, limited = urls.size() > dropLimit] {
              auto docs = watcher->future().takeResult();
              watcher->deleteLater();
              loadingDrop = false;
              // Do not steal a newer selection or interrupt an ongoing stroke.
              const bool activate = !canvas->interacting() &&
                                    !QApplication::activeModalWidget() &&
                                    canvas->image().cacheKey() == before;
              for (qsizetype i = 0; i < docs.size(); ++i)
                carousel->addDocument(std::move(docs[i]),
                                      activate && i == docs.size() - 1);
              if (activate)
                refresh();
              if (activate && total > docs.size()) {
                const auto reason =
                    limited ? QString("лимит %1 файлов").arg(dropLimit)
                            : QString("проверьте размер и формат");
                status->setText(QString("Открыто %1 из %2 · %3")
                                    .arg(docs.size())
                                    .arg(total)
                                    .arg(reason));
              }
            });
    watcher->setFuture(QtConcurrent::run([batch] {
      Documents docs;
      qint64 remaining = 256LL * 1024 * 1024;
      for (const auto &path : batch) {
        if (!QFileInfo(path).isFile())
          continue;
        const auto size = QImageReader(path).size();
        if (size.isEmpty() ||
            qint64(size.width()) * size.height() > remaining / 4)
          continue;
        Canvas::Document doc;
        if (!Canvas::read(path, doc, nullptr) ||
            doc.image.sizeInBytes() > remaining)
          continue;
        remaining -= doc.image.sizeInBytes();
        docs.append(std::move(doc));
      }
      return docs;
    }));
  }

  void closeEvent(QCloseEvent *event) override {
    if (canvas->interacting()) {
      event->ignore();
      return;
    }
    for (int i = 0; i < carousel->count(); ++i) {
      if (!carousel->modified(i))
        continue;
      carousel->select(i, false);
      if (!discardChanges()) {
        event->ignore();
        return;
      }
    }
    // A reference can keep the process alive after the editor closes.
    if (referenceCount)
      while (carousel->count()) carousel->removeCurrent();
    event->accept();
  }

private:
  QString captionText;
  bool editCaption() {
    QInputDialog dialog(this);
    dialog.setWindowTitle("Подпись на снимке");
    dialog.setLabelText("Текст подписи");
    dialog.setTextValue(captionText);
    dialog.setOkButtonText("Разместить");
    dialog.setCancelButtonText("Отмена");
    dialog.setMinimumWidth(360);
    if (auto input = dialog.findChild<QLineEdit *>()) {
      input->setMaxLength(200);
      input->setPlaceholderText("Введите текст");
      input->selectAll();
    }
    if (dialog.exec() != QDialog::Accepted ||
        !canvas->setCaption(dialog.textValue())) return false;
    captionText = dialog.textValue();
    return true;
  }
  void selectColor(const QColor &color) {
    currentColor = color;
    canvas->setColor(color);
    for (auto b : swatches)
      b->markSwatch(QColor(b->toolTip()) == color);
  }
  void openFile(const QString &path) {
    if (canvas->interacting() || QApplication::activeModalWidget()) {
      QTimer::singleShot(100, this, [this, path] { openFile(path); });
      return;
    }
    QString error;
    if (!carousel->add(path, &error))
      showError("Не удалось открыть изображение", error);
    refresh();
  }
  void showError(const QString &title, const QString &message) {
    QMessageBox box(QMessageBox::NoIcon, title, title, QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(message);
    box.exec();
  }
  bool discardChanges() {
    if (!canvas->modified())
      return true;
    QMessageBox prompt(
        QMessageBox::NoIcon, "Несохранённые изменения",
        QString("Сохранить изменения в снимке «%1»?")
            .arg(canvas->filePath().isEmpty() ? QString("Из буфера") : QFileInfo(canvas->filePath()).fileName()),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    prompt.setTextFormat(Qt::PlainText);
    prompt.setDefaultButton(QMessageBox::Save);
    prompt.button(QMessageBox::Discard)->setText("Не сохранять");
    prompt.setEscapeButton(QMessageBox::Cancel);
    const auto result = prompt.exec();
    return result == QMessageBox::Discard ||
           (result == QMessageBox::Save && saveAs());
  }
  bool saveAs() {
    if (canvas->interacting() || canvas->image().isNull())
      return false;
    const auto pictures =
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    QString suggested =
        canvas->filePath().isEmpty() ||
                canvas->filePath().startsWith(QDir::tempPath() + "/")
            ? (pictures.isEmpty() ? QDir::homePath() : pictures) +
                  "/Screenshot-" +
                  QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss") +
                  ".png"
            : canvas->filePath();
    const auto file = chooseFile(suggested);
    return !file.isEmpty() && saveFile(file);
  }
  QString chooseFile(const QString &suggested = {}) {
    const bool saving = !suggested.isEmpty();
    QFileDialog dialog(this);
    dialog.setOption(QFileDialog::DontUseNativeDialog);
    dialog.setWindowTitle(saving ? "Сохранить снимок" : "Открыть изображение");
    dialog.setAcceptMode(saving ? QFileDialog::AcceptSave
                                : QFileDialog::AcceptOpen);
    dialog.setFileMode(saving ? QFileDialog::AnyFile
                              : QFileDialog::ExistingFile);
    dialog.setLabelText(QFileDialog::LookIn, "Папка");
    dialog.setLabelText(QFileDialog::FileName, "Имя файла");
    dialog.setLabelText(QFileDialog::FileType, "Формат");
    if (saving) {
      dialog.setNameFilters({"PNG (*.png)", "JPEG (*.jpg *.jpeg)",
                             "WebP (*.webp)", "BMP (*.bmp)"});
      auto setSuffix = [&dialog](const QString &filter) {
        dialog.setDefaultSuffix(
            filter.section("*.", 1, 1).section(')', 0, 0).trimmed());
      };
      connect(&dialog, &QFileDialog::filterSelected, &dialog, setSuffix);
      const auto suffix = QFileInfo(suggested).suffix().toLower();
      for (const auto &filter : dialog.nameFilters())
        if (!suffix.isEmpty() && filter.contains("*." + suffix))
          dialog.selectNameFilter(filter);
      setSuffix(dialog.selectedNameFilter());
      dialog.selectFile(suggested);
    } else {
      dialog.setNameFilter("Изображения (*.png *.jpg *.jpeg *.webp *.bmp)");
    }
    return dialog.exec() == QDialog::Accepted ? dialog.selectedFiles().value(0)
                                              : QString();
  }
  bool saveCurrent() {
    return canvas->filePath().isEmpty() ||
                   canvas->filePath().startsWith(QDir::tempPath() + "/")
               ? saveAs()
               : saveFile(canvas->filePath());
  }
  bool saveFile(const QString &path) {
    if (canvas->interacting())
      return false;
    const int owner = carousel->indexOf(path);
    if (owner >= 0 && owner != carousel->current()) {
      showError("Не удалось сохранить",
                "Этот снимок уже открыт. Выберите другое имя.");
      return false;
    }
    QString error;
    if (!canvas->save(path, &error)) {
      showError("Не удалось сохранить", error);
      return false;
    }
    carousel->rememberSaved(path);
    return true;
  }
  void refresh() {
    const auto doc = canvas->document();
    const bool has = !doc.image.isNull();
    for (auto b : {pin, copy, save, closeImage})
      b->setEnabled(has);
    ocr->setEnabled(has && !recognizing);
    zoomBar->setVisible(has);
    toolsScroll->setVisible(has);
    toolsScroll->widget()->setEnabled(has);
    undoButton->setEnabled(!doc.undo.isEmpty());
    redoButton->setEnabled(!doc.redo.isEmpty());
    status->setToolTip(doc.path);
    status->setText(has ? (doc.path.isEmpty() ? QString("Из буфера") : QFileInfo(doc.path).fileName()) +
                              (doc.modified() ? " · изменено" : "")
                        : "Откройте изображение");
    info->setText(
        has ? QString("%1 × %2").arg(doc.image.width()).arg(doc.image.height())
            : QString());
  }
  QList<ExpressiveButton *> swatches;
  bool recognizing = false;
  int referenceCount = 0;
  ExpressiveButton *pin, *ocr, *copy, *save, *closeImage, *undoButton, *redoButton;
  QColor currentColor{"#ff5454"};
  QHBoxLayout *header, *paletteRow;
  QLabel *hintLabel;
  QWidget *paletteBar, *zoomBar;
  QScrollArea *toolsScroll;
  QLabel *info;
  QPointer<QProcess> publisher;
  void applyTheme() {
    QFile cfg(configPath);
    QJsonObject appearance;
    if (cfg.open(QIODevice::ReadOnly))
      appearance = QJsonDocument::fromJson(cfg.readAll())
                       .object()
                       .value("appearance")
                       .toObject();
    const bool contrast = appearance.value("highContrast").toBool();
    QFile file(schemePath);
    QJsonObject colors;
    if (file.open(QIODevice::ReadOnly))
      colors = QJsonDocument::fromJson(file.readAll())
                   .object()
                   .value("colours")
                   .toObject();
    auto color = [&](const char *key, const char *fallback) {
      QColor c("#" + colors.value(key).toString());
      return c.isValid() ? c.name() : QString(fallback);
    };
    const auto bg = contrast ? QString("#000000") : color("surface", "#1e1e2e"),
               panel = contrast ? QString("#202020")
                                : color("surfaceContainerHigh", "#313244"),
               text = contrast ? QString("#ffffff")
                               : color("onSurface", "#cdd6f4"),
               muted = contrast ? QString("#ffffff")
                                : color("onSurfaceVariant", "#b1b6cb"),
               accent =
                   contrast ? QString("#ffff00") : color("primary", "#a6e3a1"),
               onaccent = contrast ? QString("#000000")
                                   : color("onPrimary", "#101018");
    // Keep the standard dialog semantics (including overwrite checks) and
    // give child views, editors and popup menus the same palette.
    QPalette theme = palette();
    theme.setColor(QPalette::Window, QColor(bg));
    theme.setColor(QPalette::WindowText, QColor(text));
    theme.setColor(QPalette::Text, QColor(text));
    theme.setColor(QPalette::Base, QColor(panel));
    theme.setColor(QPalette::AlternateBase, QColor(bg));
    theme.setColor(QPalette::Button, QColor(panel));
    theme.setColor(QPalette::ButtonText, QColor(text));
    theme.setColor(QPalette::Highlight, QColor(accent));
    theme.setColor(QPalette::HighlightedText, QColor(onaccent));
    theme.setColor(QPalette::PlaceholderText, QColor(muted));
    setAttribute(Qt::WA_WindowPropagation);
    setPalette(theme);
    setStyleSheet(
        QString(
            R"(
          QDialog, QMessageBox, QFileDialog, QColorDialog { background:%1; color:%3; }
          QDialog QLabel { color:%3; padding:3px; }
          QDialog QLineEdit, QDialog QComboBox, QDialog QAbstractSpinBox,
          QDialog QAbstractItemView, QDialog QMenu {
            background:%2; color:%3; border:1px solid %2; border-radius:10px;
            padding:6px; selection-background-color:%5; selection-color:%6;
          }
          QDialog QHeaderView { padding:0; border:none; }
          QDialog QHeaderView::section { padding:3px 6px; color:%4; background:%2; border:none; }
          QMessageBox QLabel#qt_msgbox_label { font-weight:600; font-size:15px; padding:12px; }
          QDialog QAbstractItemView::item { padding:4px; border-radius:6px; }
          QDialog QAbstractItemView::item:selected, QDialog QMenu::item:selected {
            background:%5; color:%6;
          }
          QDialog QPushButton, QDialog QToolButton {
            background:%2; color:%3; border:2px solid transparent;
            min-height:24px; padding:4px; border-radius:14px;
          }
          QDialog QPushButton { min-width:68px; padding:6px 14px; border-radius:19px; }
          QDialog QPushButton:default, QDialog QToolButton:checked { background:%5; color:%6; }
          QDialog QPushButton:pressed, QDialog QToolButton:pressed {
            background:%5; color:%6; border-radius:7px;
          }
          QDialog QPushButton:disabled, QDialog QToolButton:disabled {
            background:%1; color:%4; border-color:%2;
          }
          QDialog QPushButton:focus, QDialog QToolButton:focus { border-color:%4; }
          QDialog QLineEdit:focus, QDialog QComboBox:focus, QDialog QAbstractSpinBox:focus,
          QDialog QAbstractItemView:focus { border-color:%5; }
          QDialog QScrollBar { background:%1; border:none; }
          QDialog QScrollBar::handle { background:%4; border-radius:5px; min-height:22px; min-width:22px; }
          QDialog QScrollBar::add-line, QDialog QScrollBar::sub-line { height:0; width:0; }
        )"
            "QMainWindow{background:%1;color:%3;font-size:13px;} "
            "QWidget{color:%3;font-size:13px;} QWidget#root{background:%1;} "
            "QWidget#zoomBar{background:%2;border-radius:15px;}"
            "QWidget#zoomBar QPushButton{color:%3;background:transparent;border:0;padding:0 6px;border-radius:12px;}"
            "QWidget#zoomBar QPushButton:disabled{color:%4;}"
            "QWidget#zoomBar QPushButton:focus,QWidget#zoomBar QPushButton:pressed{background:%5;color:%6;}"
            "QLabel#subtitle{color:%4;} QWidget#tools{background:%2;border-radius:20px;} "
            "ExpressiveButton{border:none;background:transparent;} "
            "QWidget#canvas{background:%2;border-radius:16px;} "
            "QScrollArea{background:%1;} "
            "QWidget#root QScrollBar:vertical{width:12px;background:transparent;margin:2px;}"
            "QWidget#root QScrollBar::handle:vertical{background:%5;border-radius:4px;min-height:32px;}"
            "QWidget#root QScrollBar::add-line:vertical,QWidget#root QScrollBar::sub-line:vertical{height:0;}"
            "QWidget#root QScrollBar::add-page:vertical,QWidget#root QScrollBar::sub-page:vertical{background:transparent;}"
            "QSlider::groove:horizontal{height:5px;border-radius:2px;"
            "background:%4;} QSlider::handle:horizontal{border:1px solid "
            "%6;width:15px;margin:-5px 0;background:%5;border-radius:7px;}")
            .arg(bg, panel, text, muted, accent, onaccent));
    carousel->setPalette(theme);
    QPalette pal = canvas->palette();
    pal.setColor(QPalette::Window, QColor(panel));
    canvas->setPalette(pal);
    canvas->update();

    carousel->setColors(QColor(panel), QColor(text));
    carousel->setReducedMotion(appearance.value("reducedMotion").toBool());
    for (auto button : findChildren<ExpressiveButton *>()) {
      button->setReducedMotion(appearance.value("reducedMotion").toBool());
      if (button->property("swatch").toBool())
        continue;
      button->setSurface(
          QColor(contrast ? panel : color("secondaryContainer", "#414158")),
          QColor(accent));
      button->setLabelColor(
          QColor(contrast ? text : color("onSecondaryContainer", "#eeeeff")),
          QColor(onaccent));
    }
  }
  Carousel *carousel = nullptr;
  Canvas *canvas = nullptr;

  QLabel *status = nullptr;
  QFileSystemWatcher *watcher = nullptr;
  QLocalServer *server = nullptr;
  QString schemePath, configPath;
};
int main(int argc, char **argv) {
  QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QApplication app(argc, argv);
  setupDialogs(app);
  app.setApplicationName("pig-stump");
  app.setDesktopFileName("pig-stump");
  app.setWindowIcon(QIcon(":/pig-stump/icon.png"));
  QCommandLineParser parser;
  parser.setApplicationDescription("Просмотр и редактирование снимков экрана");
  parser.addHelpOption();
  parser.addVersionOption();
  parser.addOption(
      {{"f", "file"}, "Открыть изображение (совместимо с swappy)", "путь"});
  parser.addPositionalArgument("изображение", "Открыть изображение",
                               "[изображение]");
  parser.process(app);
  QString file = parser.value("file");
  if (file.isEmpty() && !parser.positionalArguments().isEmpty())
    file = parser.positionalArguments().first();
  if (!file.isEmpty())
    file = QFileInfo(file).absoluteFilePath();
  // Forward launches from other working directories to the same window.
  QLocalSocket probe;
  probe.connectToServer("pig-stump-session");
  if (probe.waitForConnected(120)) {
    probe.write((file + "\n").toUtf8());
    probe.flush();
    probe.waitForBytesWritten(500);
    return 0;
  }
  Window window(file);
  window.show();
  return app.exec();
}
