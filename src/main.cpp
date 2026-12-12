#include "carousel.hpp"
#include "expressivebutton.hpp"
#include "editor.hpp"
#include "motion.hpp"
#include "pageedge.hpp"
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QColorDialog>
#include <QCloseEvent>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QProcess>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QPainter>
#include <QVariantAnimation>
#include <QShortcut>
#include <QSlider>
#include <QStandardPaths>
#include <QDateTime>
#include <QTimer>
#include <QVBoxLayout>

class ExpressiveScrollBar : public QScrollBar {
public:
 explicit ExpressiveScrollBar(bool reduced, QWidget *parent=nullptr) : QScrollBar(Qt::Horizontal,parent), m_reduced(reduced) {
  setFixedHeight(18);setAccessibleName("Прокрутка инструментов");
  connect(this,&QScrollBar::valueChanged,this,QOverload<>::of(&ExpressiveScrollBar::update));
  connect(this,&QScrollBar::rangeChanged,this,[this]{update();});
  m_animation=new QVariantAnimation(this);m_animation->setDuration(160);m_animation->setEasingCurve(QEasingCurve::OutCubic);
  connect(m_animation,&QVariantAnimation::valueChanged,this,[this](const QVariant &v){m_thickness=v.toReal();update();});
 }
 void setColors(const QColor &track,const QColor &thumb){m_track=track;m_thumb=thumb;update();}
 void setReducedMotion(bool reduced){m_reduced=reduced;if(reduced&&m_animation->state()==QAbstractAnimation::Running){m_thickness=m_animation->endValue().toReal();m_animation->stop();update();}}
protected:
 void paintEvent(QPaintEvent *) override {
  QPainter p(this);p.setRenderHint(QPainter::Antialiasing);QRectF track(3,(height()-10)/2.0,width()-6,10);p.setPen(Qt::NoPen);p.setBrush(m_track);p.drawRoundedRect(track,5,5);
  const qreal range=maximum()-minimum(), page=qMax(1,pageStep());const qreal length=qBound(qreal(32),track.width()*page/(range+page),track.width());
  const qreal progress=range>0?(value()-minimum())/range:0;QRectF thumb(track.left()+(track.width()-length)*progress,(height()-m_thickness)/2.0,length,m_thickness);
  p.setBrush(m_thumb);p.drawRoundedRect(thumb,m_thickness/2,m_thickness/2);
 }
 void enterEvent(QEnterEvent *event) override {animateTo(12);QScrollBar::enterEvent(event);}
 void leaveEvent(QEvent *event) override {animateTo(7);QScrollBar::leaveEvent(event);}
private:
 void animateTo(qreal thickness){m_animation->stop();if(m_reduced){m_thickness=thickness;update();return;}m_animation->setStartValue(m_thickness);m_animation->setEndValue(thickness);m_animation->start();}
 QVariantAnimation *m_animation=nullptr;QColor m_track="#45475a",m_thumb="#a6e3a1";qreal m_thickness=7;bool m_reduced;
};

class Window : public QMainWindow {
public:
 explicit Window(const QString &path) {
  configPath=qEnvironmentVariable("XDG_CONFIG_HOME",QDir::homePath()+"/.config")+"/hics/shell.json";QFile cfg(configPath);bool reduced=false;if(cfg.open(QIODevice::ReadOnly))reduced=QJsonDocument::fromJson(cfg.readAll()).object().value("appearance").toObject().value("reducedMotion").toBool();
  const int fontId=QFontDatabase::addApplicationFont(":/pig-stump/material.ttf");
  const auto families=QFontDatabase::applicationFontFamilies(fontId);QFont iconFont(families.isEmpty()?QStringLiteral("Material Symbols Rounded"):families.first());
  auto iconButton=[&](ushort glyph,const QString &label){auto button=new ExpressiveButton(QString(QChar(glyph)));button->setFont(iconFont);button->setProperty("materialIcon",true);button->setAccessibleName(label);button->setToolTip(label);return button;};
  setWindowTitle("Пень свинявый · Pig Stump");resize(1120,760);setMinimumSize(420,350);
  auto root=new QWidget;root->setObjectName("root");auto layout=new QVBoxLayout(root);layout->setContentsMargins(18,18,18,18);layout->setSpacing(12);setCentralWidget(root);
  auto header=new QHBoxLayout;auto heading=new QLabel("Пень свинявый");heading->setObjectName("heading");auto subtitle=new QLabel("Редактор снимков");subtitle->setObjectName("subtitle");auto titles=new QVBoxLayout;titles->addWidget(heading);titles->addWidget(subtitle);header->addLayout(titles);header->addStretch();layout->addLayout(header);auto actions=new QHBoxLayout;actions->addStretch();
  auto open=iconButton(0xe2c8,"Открыть изображение");auto copy=iconButton(0xe14d,"Копировать изображение");auto save=iconButton(0xe161,"Сохранить как…");save->setObjectName("primary");save->setFilledAccent(true);actions->addWidget(open);actions->addWidget(copy);actions->addWidget(save);layout->addLayout(actions);
  auto toolsScroll=new QScrollArea;scrollbar=new ExpressiveScrollBar(reduced,toolsScroll);toolsScroll->setHorizontalScrollBar(scrollbar);toolsScroll->setWidgetResizable(true);toolsScroll->setFrameShape(QFrame::NoFrame);toolsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);toolsScroll->setFixedHeight(72);auto tools=new QWidget;auto row=new QHBoxLayout(tools);row->setContentsMargins(2,2,2,2);row->setSpacing(6);toolsScroll->setWidget(tools);layout->addWidget(toolsScroll);
  carousel=new Carousel;layout->addWidget(carousel,1);canvas=carousel->canvas();
  auto footer=new QHBoxLayout;status=new QLabel;status->setObjectName("subtitle");footer->addWidget(status);footer->addStretch();auto hint=new QLabel("Ctrl+Z — отмена · Ctrl+C — копировать");hint->setObjectName("subtitle");footer->addWidget(hint);layout->addLayout(footer);
  auto group=new QButtonGroup(this);group->setExclusive(true);
  auto addTool=[&](ushort glyph,Canvas::Tool tool,const QString &tip){auto button=iconButton(glyph,tip);button->setCheckable(true);button->setFilledAccent(true);group->addButton(button);row->addWidget(button);connect(button,&QPushButton::clicked,this,[this,tool]{canvas->setTool(tool);});return button;};
  addTool(0xe746,Canvas::Tool::Pen,"Рисование от руки")->setChecked(true);addTool(0xf108,Canvas::Tool::Line,"Прямая линия");addTool(0xe941,Canvas::Tool::Arrow,"Стрелка");addTool(0xeb54,Canvas::Tool::Rectangle,"Прямоугольник");addTool(0xef4a,Canvas::Tool::Ellipse,"Овал");addTool(0xe3b8,Canvas::Tool::Picker,"Взять цвет из снимка");
  auto undoButton=iconButton(0xe166,"Отменить");auto redoButton=iconButton(0xe15a,"Повторить");row->addWidget(undoButton);row->addWidget(redoButton);connect(undoButton,&QPushButton::clicked,canvas,&Canvas::undo);connect(redoButton,&QPushButton::clicked,canvas,&Canvas::redo);row->addSpacing(12);for(const char *color:{"#ff5454","#ffb86c","#f1fa8c","#50fa7b","#8be9fd","#bd93f9","#ffffff","#202020"}){auto swatch=new ExpressiveButton;swatch->setProperty("swatch",true);swatch->setSurface(QColor(color),QColor(color).lighter(125));swatch->setFixedSize(28,28);swatch->setToolTip(QString::fromLatin1(color));swatch->setAccessibleName(QString("Цвет %1").arg(color));swatch->setStyleSheet(QString("ExpressiveButton { background:%1; border: 2px solid rgba(128,128,128,130); border-radius:14px; } ExpressiveButton:hover { border: 3px solid #ffffff; }").arg(color));swatch->setRippleColor(Qt::white);row->addWidget(swatch);connect(swatch,&QPushButton::clicked,this,[this,color]{canvas->setColor(QColor(color));});}
  auto custom=iconButton(0xe40a,"Выбрать цвет…");row->addWidget(custom);auto sizeLabel=new QLabel(QString(QChar(0xe91a)));sizeLabel->setFont(iconFont);sizeLabel->setAccessibleName("Толщина линии");sizeLabel->setToolTip("Толщина линии");row->addWidget(sizeLabel);auto width=new QSlider(Qt::Horizontal);width->setRange(1,32);width->setValue(4);width->setAccessibleName("Толщина линии");width->setToolTip("Толщина линии");width->setFixedWidth(85);row->addWidget(width);row->addStretch();
  connect(width,&QSlider::valueChanged,canvas,&Canvas::setWidth);connect(custom,&QPushButton::clicked,this,[this]{auto color=QColorDialog::getColor(Qt::red,this,"Цвет линии");if(color.isValid())canvas->setColor(color);});connect(canvas,&Canvas::colorPicked,this,[this](const QColor &c){status->setText("Выбран цвет " + c.name());});
  connect(open,&QPushButton::clicked,this,[this]{if(!discardChanges())return;auto file=QFileDialog::getOpenFileName(this,"Открыть изображение",{},"Изображения (*.png *.jpg *.jpeg *.webp *.bmp)");if(!file.isEmpty())openFile(file);});
  connect(copy,&QPushButton::clicked,this,[this]{
   if(canvas->image().isNull())return;
   // QClipboard only serves while this process lives and Wayland clients may not
   // see the image at all. wl-copy owns the selection in its own process, so a
   // paste works even after the editor closes.
   // Copy what the canvas currently shows, including strokes: the file on disk
   // is only written on Save. wl-copy owns the selection in another process, so
   // a paste still works after this window closes; an in-process QClipboard
   // image dies with it and Wayland clients may not see it at all.
   const QString helper=QStringLiteral("/usr/share/hics/shell/assets/notification_tools.py");
   const QString staged=QDir(QDir::tempPath()).filePath(
       QStringLiteral("pig-stump-clipboard-%1.png").arg(QCoreApplication::applicationPid()));
   bool copied=false;
   if(QFile::exists(helper)&&canvas->image().save(staged,"PNG")){
     QProcess publish;
     publish.start("python3",{helper,"action","copy",staged,staged});
     copied=publish.waitForFinished(5000)&&publish.exitCode()==0;
     // The helper copies the bytes into wl-copy's own process before returning,
     // so the staging file is no longer needed.
     QFile::remove(staged);
   }
   if(!copied)QApplication::clipboard()->setImage(canvas->image());
   status->setText(copied?QStringLiteral("Изображение скопировано"):QStringLiteral("Копирование через wl-copy недоступно, использован Qt-буфер"));
  });
  connect(save,&QPushButton::clicked,this,[this]{saveAs();});connect(canvas,&Canvas::statusChanged,this,[this]{refresh();});connect(carousel,&Carousel::changed,this,[this]{refresh();});
  auto shortcut=[this](const QKeySequence &key,auto fn){auto s=new QShortcut(key,this);connect(s,&QShortcut::activated,this,fn);};
  shortcut(QKeySequence::Undo,[this]{canvas->undo();});shortcut(QKeySequence::Redo,[this]{canvas->redo();});shortcut(QKeySequence::Copy,[copy]{copy->click();});shortcut(QKeySequence::Save,[this]{saveCurrent();});shortcut(QKeySequence::SaveAs,[this]{saveAs();});shortcut(QKeySequence::Open,[open]{open->click();});
  const QString state=qEnvironmentVariable("XDG_STATE_HOME",QDir::homePath()+"/.local/state");schemePath=state+"/hics/scheme.json";watcher=new QFileSystemWatcher(this);const auto dir=QFileInfo(schemePath).absolutePath();if(QDir(dir).exists())watcher->addPath(dir);if(QFile::exists(schemePath))watcher->addPath(schemePath);const auto configDir=QFileInfo(configPath).absolutePath();if(QDir(configDir).exists())watcher->addPath(configDir);if(QFile::exists(configPath))watcher->addPath(configPath);auto changed=[this]{for(const auto &path:{schemePath,configPath})if(QFile::exists(path)&&!watcher->files().contains(path))watcher->addPath(path);applyTheme();};connect(watcher,&QFileSystemWatcher::fileChanged,this,[changed](const QString &){changed();});connect(watcher,&QFileSystemWatcher::directoryChanged,this,[changed](const QString &){changed();});applyTheme();
  if(!path.isEmpty())QTimer::singleShot(0,this,[this,path]{openFile(path);});else refresh();
  // Another launch forwards its path here instead of opening a second window.
  QLocalServer::removeServer("pig-stump-session");
  carousel->startWatching(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)+"/Screenshots");
  server=new QLocalServer(this);server->listen("pig-stump-session");
  connect(server,&QLocalServer::newConnection,this,[this]{while(auto socket=server->nextPendingConnection()){connect(socket,&QLocalSocket::disconnected,socket,&QLocalSocket::deleteLater);connect(socket,&QLocalSocket::readyRead,this,[this,socket]{const auto incoming=QString::fromUtf8(socket->readAll()).trimmed();if(!incoming.isEmpty()){raise();activateWindow();openFile(incoming);}});if(socket->canReadLine()){const auto incoming=QString::fromUtf8(socket->readAll()).trimmed();if(!incoming.isEmpty()){raise();activateWindow();openFile(incoming);}}}});
  if(!reduced){auto effect=new QGraphicsOpacityEffect(root);root->setGraphicsEffect(effect);auto anim=new QPropertyAnimation(effect,"opacity",effect);anim->setDuration(160);anim->setStartValue(0.0);anim->setEndValue(1.0);connect(anim,&QPropertyAnimation::finished,root,[root]{QTimer::singleShot(0,root,[root]{root->setGraphicsEffect(nullptr);});});anim->start(QAbstractAnimation::DeleteWhenStopped);}
 }
protected:
 void closeEvent(QCloseEvent *event) override {if(discardChanges())event->accept();else event->ignore();}
private:
 void openFile(const QString &path){QString error;if(!carousel->add(path,&error))QMessageBox::warning(this,"Не удалось открыть изображение",error);refresh();}
 bool discardChanges(){if(!canvas->modified())return true;auto result=QMessageBox::question(this,"Несохранённые изменения","Сохранить изменения перед закрытием?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);return result==QMessageBox::Discard || (result==QMessageBox::Save && saveAs());}
 bool saveAs(){if(canvas->image().isNull())return false;const auto pictures=QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);QString suggested=canvas->filePath().isEmpty() || canvas->filePath().startsWith(QDir::tempPath()+"/") ? (pictures.isEmpty()?QDir::homePath():pictures)+"/Screenshot-"+QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss")+".png" : canvas->filePath();auto file=QFileDialog::getSaveFileName(this,"Сохранить снимок",suggested,"PNG (*.png);;JPEG (*.jpg);;WebP (*.webp)");if(file.isEmpty())return false;if(QFileInfo(file).suffix().isEmpty())file+=".png";return saveFile(file);}
 bool saveCurrent(){return canvas->filePath().isEmpty() || canvas->filePath().startsWith(QDir::tempPath()+"/") ? saveAs() : saveFile(canvas->filePath());}
 bool saveFile(const QString &path){QString error;if(!canvas->save(path,&error)){QMessageBox::warning(this,"Не удалось сохранить",error);return false;}return true;}
 void refresh(){status->setText(canvas->image().isNull()?"Откройте изображение":QFileInfo(canvas->filePath()).fileName()+QString(" · %1 × %2").arg(canvas->image().width()).arg(canvas->image().height())+(canvas->modified()?" · изменено":""));}
 void applyTheme(){QFile cfg(configPath);QJsonObject appearance;if(cfg.open(QIODevice::ReadOnly))appearance=QJsonDocument::fromJson(cfg.readAll()).object().value("appearance").toObject();scrollbar->setReducedMotion(appearance.value("reducedMotion").toBool());const bool contrast=appearance.value("highContrast").toBool();QFile file(schemePath);QJsonObject colors;if(file.open(QIODevice::ReadOnly))colors=QJsonDocument::fromJson(file.readAll()).object().value("colours").toObject();auto color=[&](const char *key,const char *fallback){QColor c("#"+colors.value(key).toString());return c.isValid()?c.name():QString(fallback);};const auto bg=contrast?QString("#000000"):color("surface","#1e1e2e"),panel=contrast?QString("#202020"):color("surfaceContainerHigh","#313244"),text=contrast?QString("#ffffff"):color("onSurface","#cdd6f4"),muted=contrast?QString("#ffffff"):color("onSurfaceVariant","#b1b6cb"),accent=contrast?QString("#ffff00"):color("primary","#a6e3a1"),onaccent=contrast?QString("#000000"):color("onPrimary","#101018");setStyleSheet(QString("QMainWindow{background:%1;color:%3;font-size:13px;} QWidget{color:%3;font-size:13px;} QWidget#root{background:%1;} QLabel#heading{font-size:22px;font-weight:700;} QLabel#subtitle{color:%4;} ExpressiveButton{background:%2;border:0;border-radius:15px;padding:8px 13px;} ExpressiveButton[materialIcon=true]{font-size:22px;min-width:28px;padding:7px;} ExpressiveButton:hover{background:%5;color:%6;} ExpressiveButton:checked,ExpressiveButton#primary{background:%5;color:%6;font-weight:600;} QWidget#canvas{background:%2;border-radius:16px;} QScrollArea{background:transparent;} QScrollBar:horizontal{height:18px;background:transparent;margin:3px;} QScrollBar::handle:horizontal{background:transparent;min-width:32px;} QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal{width:0px;} QScrollBar::add-page:horizontal,QScrollBar::sub-page:horizontal{background:transparent;} QSlider::groove:horizontal{height:5px;border-radius:2px;background:%2;} QSlider::handle:horizontal{width:15px;margin:-5px 0;background:%5;border-radius:7px;}").arg(bg,panel,text,muted,accent,onaccent));QPalette pal=canvas->palette();pal.setColor(QPalette::Window,QColor(panel));canvas->setPalette(pal);canvas->update();scrollbar->setColors(QColor(panel).lighter(130),QColor(accent));carousel->setColors(QColor(panel),QColor(text));carousel->setReducedMotion(appearance.value("reducedMotion").toBool());for(auto button:findChildren<ExpressiveButton*>()){button->setReducedMotion(appearance.value("reducedMotion").toBool());if(button->property("swatch").toBool())continue;button->setSurface(QColor(panel),QColor(accent));button->setLabelColor(QColor(text),QColor(onaccent));}scrollbar->setReducedMotion(appearance.value("reducedMotion").toBool());}
 Carousel *carousel=nullptr;Canvas *canvas=nullptr;ExpressiveScrollBar *scrollbar=nullptr;QLabel *status=nullptr;QFileSystemWatcher *watcher=nullptr;QLocalServer *server=nullptr;QString schemePath,configPath;
};
int main(int argc,char **argv){QApplication app(argc,argv);app.setApplicationName("pig-stump");app.setDesktopFileName("pig-stump");QCommandLineParser parser;parser.setApplicationDescription("Просмотр и редактирование снимков экрана");parser.addHelpOption();parser.addVersionOption();parser.addOption({{"f","file"},"Открыть изображение (совместимо с swappy)","путь"});parser.addPositionalArgument("изображение","Открыть изображение","[изображение]");parser.process(app);QString file=parser.value("file");if(file.isEmpty()&&!parser.positionalArguments().isEmpty())file=parser.positionalArguments().first();// A second launch (the shell starts the editor for every screenshot) must not
// open another window: hand the path to the running instance instead.
    QLocalSocket probe;probe.connectToServer("pig-stump-session");if(probe.waitForConnected(120)){
        probe.write((file+"\n").toUtf8());probe.flush();probe.waitForBytesWritten(500);return 0;
    }
    Window window(file);window.show();return app.exec();}
