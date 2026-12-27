#define main pig_stump_program_main
#include "../src/main.cpp"
#undef main
#include <QtTest>
class UiTest : public QObject {
 Q_OBJECT
private slots:
 void initTestCase(){setupDialogs(*qApp);}
 void accessibilitySettings(){
  QTemporaryDir tmp;QVERIFY(tmp.isValid());const auto previous=qgetenv("XDG_CONFIG_HOME");qputenv("XDG_CONFIG_HOME",tmp.path().toUtf8());QVERIFY(QDir().mkpath(tmp.filePath("hics")));
  QFile config(tmp.filePath("hics/shell.json"));QVERIFY(config.open(QIODevice::WriteOnly));config.write(R"({"appearance":{"highContrast":true,"reducedMotion":true}})");config.close();
  {Window window(QString{});QVERIFY(window.styleSheet().contains("#ffff00"));QVERIFY(window.centralWidget()->graphicsEffect()==nullptr);}
  if(previous.isNull())qunsetenv("XDG_CONFIG_HOME");else qputenv("XDG_CONFIG_HOME",previous);
 }
 void captureReturnsToSameWindow(){
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const auto path = tmp.filePath("снимок 1.png");
  QImage image(120,80,QImage::Format_RGB32); image.fill(Qt::red);
  QVERIFY(image.save(path));
  QFile command(tmp.filePath("hics"));
  QVERIFY(command.open(QIODevice::WriteOnly));
  command.write("#!/bin/sh\nprintf '%s' \"$*\" > \"$0.log\"\n");
  command.close();
  QVERIFY(command.setPermissions(QFile::ReadOwner|QFile::ExeOwner));
  const auto env = qgetenv("PATH");
  const auto restorePath = qScopeGuard([env]{qputenv("PATH",env);});
  qputenv("PATH",tmp.path().toUtf8());
  Window window(QString{});window.show();
  auto button = window.findChild<QPushButton*>("captureArea");
  QVERIFY(button);
  for(int mode=0;mode<3;++mode){
   QVERIFY(QTest::qWaitForWindowActive(&window,1000));
   if(mode==2){
    const QPoint center=button->rect().center();
    QContextMenuEvent rightClick(QContextMenuEvent::Mouse,center,button->mapToGlobal(center));
    QApplication::sendEvent(button,&rightClick);
   } else {
    QTest::keyClick(&window,Qt::Key_N,mode==0 ? Qt::ControlModifier : Qt::ControlModifier|Qt::ShiftModifier);
   }
   QTRY_VERIFY(window.findChildren<QProcess*>().isEmpty());
   QVERIFY(window.isMinimized());
   QFile log(tmp.filePath("hics.log"));
   QVERIFY(log.open(QIODevice::ReadOnly));
   QCOMPARE(log.readAll(),mode==0 ? QByteArray("screenshot --region") : QByteArray("screenshot --freeze"));
   QVERIFY(log.remove());
   QLocalSocket client;
   client.connectToServer("pig-stump-session");
   QVERIFY(client.waitForConnected());
   const auto bytes=path.toUtf8();
   client.write(bytes.left(5));client.flush();
   QCoreApplication::processEvents();
   QCOMPARE(window.findChild<Carousel*>()->count(),mode==0 ? 0 : 1);
   client.write(bytes.mid(5)+"\n");client.flush();
   QTRY_VERIFY(!window.isMinimized());
   QCOMPARE(window.findChild<Carousel*>()->count(),1);
  }
 }
 void captionsAndFill(){
  Window window(QString{});
  window.show();
  auto carousel=window.findChild<Carousel*>();
  QImage image(480,240,QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::white);
  QVERIFY(carousel->addImage(image));
  auto canvas=carousel->canvas();
  QVERIFY(QTest::qWaitForWindowActive(&window));
  QTimer::singleShot(0,&window,[]{
   auto dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
   QVERIFY(dialog);
   dialog->setTextValue("Привет, HICS");
   dialog->accept();
  });
  QTest::keyClick(&window,Qt::Key_T);
  QCOMPARE(canvas->tool(),Canvas::Tool::Caption);
  // Offscreen has no window manager to reactivate the parent after a modal.
  if (QGuiApplication::platformName()=="offscreen") window.activateWindow();
  QVERIFY(QTest::qWaitForWindowActive(&window));
  const auto point=canvas->rect().center();
  QTest::mousePress(canvas,Qt::LeftButton,{},point);
  QTest::mouseMove(canvas,point+QPoint(15,10));
  QCOMPARE(canvas->image(),image);
  QTest::mouseRelease(canvas,Qt::LeftButton,{},point+QPoint(15,10));
  QVERIFY(canvas->image()!=image);
  canvas->undo();
  QCOMPARE(canvas->image(),image);
  QTest::keyClick(&window,Qt::Key_F);
  QCOMPARE(canvas->tool(),Canvas::Tool::Fill);
  QTimer::singleShot(0,&window,[]{
   auto dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
   QVERIFY(dialog);
   dialog->reject();
  });
  QTest::keyClick(&window,Qt::Key_T);
  QCOMPARE(canvas->tool(),Canvas::Tool::Fill);
  if (QGuiApplication::platformName()=="offscreen") window.activateWindow();
  QVERIFY(QTest::qWaitForWindowActive(&window));
  const auto center = canvas->rect().center();
  const int radius=qBound(2,qMin(canvas->width()-24,canvas->height()-24)/8,40);
  QTest::mousePress(canvas,Qt::LeftButton,{},center-QPoint(radius,radius));
  QVERIFY2(canvas->interacting(),qPrintable(QString("Canvas %1 x %2").arg(canvas->width()).arg(canvas->height())));
  QTest::mouseRelease(canvas,Qt::LeftButton,{},center+QPoint(radius,radius));
  QCOMPARE(canvas->image().pixelColor(240,120),QColor("#ff5454"));
  canvas->undo();
  QCOMPARE(canvas->image(),image);
 }
 void shortToolRailScrollsByDragging(){
  Window window(QString{});window.resize(420,350);window.show();QTest::qWait(250);
  QImage pasted(100,100,QImage::Format_RGB32);pasted.fill(Qt::blue);
  QApplication::clipboard()->setImage(pasted);
  QTest::keyClick(&window,Qt::Key_V,Qt::ControlModifier);
  QTRY_COMPARE(window.findChild<Carousel*>()->count(),1);
  auto area=window.findChild<QScrollArea*>();QVERIFY(area);
  auto palette=window.findChild<QWidget*>("paintOptions");
  QVERIFY(palette && palette->isVisible());
  QVERIFY(palette->geometry().bottom()<area->geometry().top());
  QVERIFY(window.width()<=420);

  QVERIFY(area->geometry().right()<window.findChild<Carousel*>()->geometry().left());
  QCOMPARE(area->horizontalScrollBar()->maximum(),0);
  auto bar=area->verticalScrollBar();QVERIFY(bar);QTRY_VERIFY(bar->isVisible());QVERIFY(bar->maximum()>0);
  if(qEnvironmentVariableIsSet("HICS_SHOT_DIR")){
    QTest::qWait(250);
    window.grab().save(qEnvironmentVariable("HICS_SHOT_DIR")+"/narrow.png");
  }
  const QPoint start(bar->width()/2,15);
  QTest::mousePress(bar,Qt::LeftButton,Qt::NoModifier,start);
  QTest::mouseMove(bar,QPoint(start.x(),bar->height()-20),20);
  QTest::mouseRelease(bar,Qt::LeftButton,Qt::NoModifier,QPoint(start.x(),bar->height()-20));
  QVERIFY2(bar->value()>0,"dragging the visible thumb did not scroll the tools");
 }
 void toolRailAdaptsToResize(){
  Window window(QString{});
  window.resize(1120,700);
  window.show();
  auto carousel=window.findChild<Carousel*>();
  auto palette=window.findChild<QWidget*>("paintOptions");
  auto rail=window.findChild<QScrollArea*>();
  const auto demo=qEnvironmentVariable("PIG_STUMP_DEMO");
  if(!demo.isEmpty()){
   QVERIFY(carousel->add(demo));
  } else {
   QImage image(100,100,QImage::Format_RGB32);image.fill(Qt::white);
   QVERIFY(carousel->addImage(image));
  }
  for(int w : {1120,480,1120}){
   window.resize(w,700);
   QTRY_COMPARE(window.width(),w);
   QTRY_VERIFY(palette->geometry().bottom()<carousel->geometry().top());
   QVERIFY(rail->geometry().right()<carousel->geometry().left());
   QCOMPARE(rail->horizontalScrollBar()->maximum(),0);
  }
  if(!demo.isEmpty() && qEnvironmentVariableIsSet("HICS_SHOT_DIR")){
   QTest::qWait(500);
   const auto dir=qEnvironmentVariable("HICS_SHOT_DIR");
   window.grab().save(dir+"/editor.png");
   auto canvas=carousel->canvas();
   auto annotate=[&](Qt::Key key,QPoint a,QPoint b){
    QTest::keyClick(&window,key);
    QTest::mousePress(canvas,Qt::LeftButton,{},canvas->mapFrom(&window,a));
    QTest::mouseMove(canvas,canvas->mapFrom(&window,b));
    QTest::mouseRelease(canvas,Qt::LeftButton,{},canvas->mapFrom(&window,b));
   };
   annotate(Qt::Key_S,{355,299},{889,632});
   annotate(Qt::Key_L,{731,462},{905,636});
   QTest::qWait(400);
   window.grab().save(dir+"/detail.png");
  }
 }
 void referenceIsIndependent(){
  Window window(QString{});
  window.show();
  auto carousel=window.findChild<Carousel*>();
  QTemporaryDir tmp;
  QImage image(600,400,QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::cyan);
  const auto file=tmp.filePath("reference.png");
  QVERIFY(image.save(file));
  QVERIFY(carousel->add(file));
  QVERIFY(QTest::qWaitForWindowActive(&window));
  carousel->canvas()->rotate(90);
  const auto edited=carousel->canvas()->image();
  QTest::keyClick(&window,Qt::Key_P,Qt::ControlModifier);
  QPointer<ReferenceWindow> ref;
  for (auto widget:QApplication::topLevelWidgets())
   if(auto candidate=dynamic_cast<ReferenceWindow*>(widget)) ref=candidate;
  QVERIFY(ref);
  QVERIFY(ref->isVisible());
  QVERIFY(!ref->parentWidget());
  QCOMPARE(ref->image(),edited);
  carousel->canvas()->undo();
  QCOMPARE(ref->image(),edited);
  QVERIFY(window.close());
  QCOMPARE(carousel->count(),0);
  QVERIFY(ref->isVisible());
  ref->close();
  QTRY_VERIFY(ref.isNull());
 }
 void galleryRemembersView(){
  Carousel carousel;
  QImage image(600,400,QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::red);
  QVERIFY(carousel.addImage(image));
  auto canvas=carousel.canvas();
  canvas->actualSize();
  canvas->zoom(3);
  const auto center=canvas->document().center;
  image.fill(Qt::blue);
  QVERIFY(carousel.addImage(image));
  QVERIFY(canvas->fitted());
  carousel.select(0,false);
  QCOMPARE(canvas->scale(),3.);
  QCOMPARE(canvas->document().center,center);
  QVERIFY(canvas->document().undo.isEmpty());
 }
 void watchNewScreenshots(){
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const auto dir = tmp.filePath("Pictures/Screenshots");
  Carousel carousel;
  carousel.setReducedMotion(true);
  carousel.resize(500,400);
  carousel.show();
  carousel.startWatching(dir);
  QVERIFY(QDir().mkpath(dir));

  QImage image(120,80,QImage::Format_RGB32);
  image.fill(Qt::cyan);
  QByteArray png;
  QBuffer buffer(&png);
  QVERIFY(buffer.open(QIODevice::WriteOnly));
  QVERIFY(image.save(&buffer,"PNG"));
  const auto first=dir+"/Screenshot-1.png";
  QFile file(first);
  QVERIFY(file.open(QIODevice::WriteOnly));
  QCOMPARE(file.write(png.left(8)),8);
  QVERIFY(file.flush());
  QTest::qWait(300);
  QCOMPARE(carousel.count(),0);
  QCOMPARE(file.write(png.mid(8)),png.size()-8);
  file.close();
  QTRY_COMPARE(carousel.count(),1);
  QCOMPARE(carousel.canvas()->filePath(),first);

  const auto second=dir+"/Screenshot-2.png";
  QVERIFY(image.save(second));
  QVERIFY(carousel.add(second));
  carousel.removeCurrent();
  QDialog modal;
  modal.setModal(true);
  modal.show();
  const auto third=dir+"/Screenshot-3.png";
  QVERIFY(image.save(third));
  QTest::qWait(300);
  QCOMPARE(carousel.count(),1);
  modal.close();
  QTRY_COMPARE(carousel.count(),2);
  QCOMPARE(carousel.indexOf(second),-1);
  QCOMPARE(carousel.canvas()->filePath(),third);

  auto canvas=carousel.canvas();
  QTest::mousePress(canvas,Qt::LeftButton,{},canvas->rect().center());
  QVERIFY(canvas->interacting());
  const auto fourth=dir+"/Screenshot-4.png";
  QVERIFY(image.save(fourth));
  QTest::qWait(300);
  QCOMPARE(carousel.count(),2);
  QTest::mouseRelease(canvas,Qt::LeftButton,{},canvas->rect().center());
  QTRY_COMPARE(carousel.count(),3);
  QCOMPARE(carousel.canvas()->filePath(),fourth);
 }
 void carouselKeepsOneWindowAndPagesWithKeys(){
  QTemporaryDir tmp;QVERIFY(tmp.isValid());
  QList<QString> paths;
  for(int i=0;i<3;++i){
   const QString path=tmp.filePath(QString("shot%1.png").arg(i));
   QImage image(320+i*40,200+i*20,QImage::Format_ARGB32_Premultiplied);
   image.fill(QColor::fromHsv(60*i,180,220));QVERIFY(image.save(path));paths.append(path);
  }
  Window window(QString{});window.resize(900,650);window.show();QTest::qWait(120);
  auto carousel=window.findChild<Carousel*>();QVERIFY(carousel);
  // Each added screenshot joins the strip instead of opening another window.
  for(const auto &path:paths)QVERIFY(carousel->add(path));
  QCOMPARE(carousel->count(),3);
  QCOMPARE(window.findChildren<Carousel*>().size(),1);
  // Re-adding selects the existing entry rather than duplicating it.
  QVERIFY(carousel->add(paths.first()));QCOMPARE(carousel->count(),3);QCOMPARE(carousel->current(),0);
  // Arrow keys page the strip.
  carousel->setFocus();QTest::keyClick(carousel,Qt::Key_Right);QCOMPARE(carousel->current(),1);
  QTest::keyClick(carousel,Qt::Key_Right);QCOMPARE(carousel->current(),2);
  QTest::keyClick(carousel,Qt::Key_Right);QCOMPARE(carousel->current(),0);
  QTest::keyClick(carousel,Qt::Key_Left);QCOMPARE(carousel->current(),2);
 }
 void pastedImagesAreIndependentUnsavedDocuments(){
  QTemporaryDir tmp;QVERIFY(tmp.isValid());
  Carousel carousel;
  carousel.setReducedMotion(true);
  QImage image(100,60,QImage::Format_RGB32);
  image.fill(Qt::red);
  image.setDevicePixelRatio(2);
  QVERIFY(carousel.addImage(image));
  auto canvas=carousel.canvas();
  QVERIFY(canvas->filePath().isEmpty());
  QVERIFY(carousel.modified(0));
  QCOMPARE(canvas->image().size(),image.size());
  QCOMPARE(canvas->image().devicePixelRatio(),1.0);
  QCOMPARE(image.devicePixelRatio(),2.0);
  canvas->rotate(90);
  QVERIFY(carousel.addImage(image));
  QCOMPARE(carousel.count(),2);
  QCOMPARE(carousel.current(),1);
  QVERIFY(!carousel.addImage(QImage()));
  QCOMPARE(carousel.count(),2);
  QCOMPARE(carousel.current(),1);
  QVERIFY(canvas->save(tmp.filePath("pasted.png")));
  QVERIFY(!carousel.modified(1));
  carousel.select(0,false);
  QCOMPARE(canvas->image().size(),QSize(60,100));
  QVERIFY(canvas->modified());
  QVERIFY(canvas->filePath().isEmpty());
 }
 void independentEdits(){
  QTemporaryDir tmp;
  auto a=tmp.filePath("a.png"), b=tmp.filePath("b.png");
  QImage image(100,60,QImage::Format_RGB32);
  image.fill(Qt::red);QVERIFY(image.save(a));
  image.fill(Qt::blue);QVERIFY(image.save(b));
  Carousel carousel;
  carousel.setReducedMotion(true);
  auto c=carousel.canvas();
  QVERIFY(carousel.add(a));
  c->rotate(90);
  auto edited=c->image();
  QVERIFY(carousel.add(b));
  c->rotate(-90);
  auto second=c->image();
  QVERIFY(carousel.add(a));
  QCOMPARE(c->image(),edited);
  c->undo();
  QVERIFY(!c->modified());
  QVERIFY(carousel.add(b));
  QCOMPARE(c->image(),second);
  QVERIFY(c->modified());
  QVERIFY(!carousel.add(tmp.filePath("unknown.png")));
  QCOMPARE(c->image(),second);
  carousel.removeCurrent();
  QCOMPARE(carousel.count(),1);
  QVERIFY(QFile::exists(b));
  c->redo();
  QCOMPARE(c->image(),edited);
  carousel.removeCurrent();
  QVERIFY(c->image().isNull());
 }
 void offlineTextRecognition(){
  if (QStandardPaths::findExecutable("tesseract").isEmpty()) QSKIP("Tesseract unavailable");
  QImage image(800,120,QImage::Format_RGB32);
  image.fill(Qt::white);
  QPainter painter(&image);
  painter.setFont(QFont("DejaVu Sans",34));
  painter.drawText(image.rect(),Qt::AlignCenter,"Привет Linux 123");
  painter.end();
  auto result=recognizeText(image);
  QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
  QCOMPARE(result.text,QString("Привет Linux 123"));
  image.fill(Qt::white);
  QVERIFY(!recognizeText(image).error.isEmpty());
 }
 void dropLocalImages(){
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  Window window(QString{});
  window.show();
  auto carousel=window.findChild<Carousel*>();
  const auto first=tmp.filePath("первая картинка.png");
  const auto second=tmp.filePath("second.png");
  const auto third=tmp.filePath("third.png");
  QImage image(60,40,QImage::Format_RGB32);image.fill(Qt::red);
  for(const auto &file : {first,second,third}) QVERIFY(image.save(file));
  QVERIFY(carousel->add(first));
  carousel->canvas()->rotate(90);
  QVERIFY(carousel->modified(0));
  QMimeData mime;
  mime.setUrls({QUrl("https://example.invalid/photo.png")});
#if QT_VERSION >= QT_VERSION_CHECK(6,12,0)
  const QPointF dropPoint(5,5);
#else
  const QPoint dropPoint(5,5);
#endif
  QDragEnterEvent remote(dropPoint,Qt::CopyAction,&mime,Qt::LeftButton,{});
  QApplication::sendEvent(&window,&remote);
  QVERIFY(!remote.isAccepted());
  mime.setUrls({QUrl::fromLocalFile(first),QUrl::fromLocalFile(second),
                QUrl::fromLocalFile(second),QUrl::fromLocalFile(tmp.filePath("missing.png")),
                QUrl::fromLocalFile(third)});
  QDragEnterEvent enter(dropPoint,Qt::CopyAction,&mime,Qt::LeftButton,{});
  QApplication::sendEvent(&window,&enter);
  QVERIFY(enter.isAccepted());
  QDropEvent drop({5,5},Qt::CopyAction|Qt::MoveAction,&mime,Qt::LeftButton,{});
  QApplication::sendEvent(&window,&drop);
  QVERIFY(drop.isAccepted());
  QCOMPARE(drop.dropAction(),Qt::CopyAction);
  QTRY_COMPARE(carousel->count(),3);
  QCOMPARE(carousel->canvas()->filePath(),third);
  carousel->select(0,false);
  QVERIFY(carousel->modified(0));
  QCOMPARE(carousel->canvas()->image().size(),QSize(40,60));
  carousel->canvas()->undo();
  QVERIFY(!carousel->modified(0));
 }
 void themedDialogs(){
  Window window(QString{});
  QFileDialog files(&window);
  files.setOption(QFileDialog::DontUseNativeDialog);
  QColorDialog colors(&window);
  colors.setOption(QColorDialog::DontUseNativeDialog);
  QMessageBox prompt(QMessageBox::NoIcon,"Снимок","Сохранить изменения?",
                     QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,&window);
  const QList<QDialog*> dialogs{&files,&colors,&prompt};
  for(auto dialog:dialogs){
   dialog->show();
   QApplication::processEvents();
   auto shot=dialog->grab().toImage();
   if(qEnvironmentVariableIsSet("HICS_SHOT_DIR"))
    shot.save(qEnvironmentVariable("HICS_SHOT_DIR")+"/"+dialog->metaObject()->className()+".png");
   QCOMPARE(shot.pixelColor(1,1),window.palette().color(QPalette::Window));
   auto button=dialog->findChild<QPushButton*>();
   QVERIFY(button);
   QVERIFY(button->height()>=32);
   dialog->reject();
  }
 }
 void closeEditedScreenshot(){
  QTemporaryDir tmp;
  auto path=tmp.filePath("shot.png");
  QImage image(100,60,QImage::Format_RGB32);
  image.fill(Qt::red);
  QVERIFY(image.save(path));
  Window window(QString{});
  window.show();
  auto carousel=window.findChild<Carousel*>();
  QVERIFY(carousel->add(path));
  carousel->canvas()->rotate(90);
  ExpressiveButton *close=nullptr;
  for(auto b:window.findChildren<ExpressiveButton*>())
   if(b->accessibleName()=="Закрыть снимок")close=b;
  QVERIFY(close);
  for(auto choice:{QMessageBox::Cancel,QMessageBox::Discard}){
   QTimer::singleShot(0,&window,[choice]{
    auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    QVERIFY(box);
    box->button(choice)->click();
   });
   close->click();
   QCOMPARE(carousel->count(),choice==QMessageBox::Cancel?1:0);
  }
  QCOMPARE(QImage(path).size(),image.size());
 }
 void copyUsesASeparateProcess(){
  // An in-process QClipboard image dies with the window and Wayland clients may
  // not see it, so the copy must hand the bytes to wl-copy.
  QTemporaryDir tmp;const QString path=tmp.filePath("shot.png");
  QImage image(200,150,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::darkGreen);QVERIFY(image.save(path));
  Window window(QString{});window.resize(900,650);window.show();QTest::qWait(150);
  auto carousel=window.findChild<Carousel*>();QVERIFY(carousel);QVERIFY(carousel->add(path));
  ExpressiveButton *copy=nullptr;
  for(auto b:window.findChildren<ExpressiveButton*>())if(b->accessibleName()==QStringLiteral("Копировать изображение"))copy=b;
  QVERIFY(copy);
  QSignalSpy spy(copy,&QPushButton::clicked);
  carousel->canvas()->rotate(90);
  const auto edited=carousel->canvas()->image();
  carousel->canvas()->zoom(4);
  copy->click();
  QCOMPARE(spy.count(),1);
  if(QApplication::platformName().startsWith("wayland")){
   QTRY_VERIFY(window.findChildren<QProcess*>().isEmpty());
   QProcess paste;
   paste.start("wl-paste",{"--type","image/png","--no-newline"});
   QVERIFY(paste.waitForFinished(3000));
   QCOMPARE(QImage::fromData(paste.readAllStandardOutput()).convertToFormat(edited.format()),edited);
  } else {
   QCOMPARE(QApplication::clipboard()->image().convertToFormat(edited.format()),edited);
  }
 }
 void accentButtonKeepsReadableContrast(){
  QTemporaryDir tmp;const QString path=tmp.filePath("shot.png");
  QImage image(160,120,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::darkBlue);QVERIFY(image.save(path));
  Window window(QString{});window.resize(900,650);window.show();QTest::qWait(150);
  QVERIFY(window.findChild<Carousel*>()->add(path));
  // The filled save button is the one that used to show light text on the light
  // accent surface.
  ExpressiveButton *filled=nullptr;
  for(auto b:window.findChildren<ExpressiveButton*>())if(b->objectName()==QStringLiteral("primary"))filled=b;
  QVERIFY(filled);
  const QImage shot=filled->grab().toImage();
  auto luma=[](const QColor &c){auto ch=[](double v){v/=255.0;return v<=0.03928?v/12.92:std::pow((v+0.055)/1.055,2.4);};
    return 0.2126*ch(c.red())+0.7152*ch(c.green())+0.0722*ch(c.blue());};
  // Lightest and darkest pixel approximate the fill and the glyph.
  double light=0,dark=1;
  for(int y=0;y<shot.height();++y)for(int x=0;x<shot.width();++x){const double l=luma(shot.pixelColor(x,y));light=qMax(light,l);dark=qMin(dark,l);}
  const double ratio=(light+0.05)/(dark+0.05);
  QVERIFY2(ratio>=4.5,QByteArray::number(ratio).constData());
 }
 void edgeControlsHideWhileEditing(){
  QTemporaryDir tmp;const QString path=tmp.filePath("shot.png");
  QImage image(400,300,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::darkCyan);QVERIFY(image.save(path));
  Window window(QString{});window.resize(900,650);window.show();QTest::qWait(120);
  auto carousel=window.findChild<Carousel*>();QVERIFY(carousel);QVERIFY(carousel->add(path));
  // A second entry makes the paging controls meaningful.
  const QString second=tmp.filePath("shot2.png");QImage other(320,240,QImage::Format_ARGB32_Premultiplied);other.fill(Qt::darkMagenta);QVERIFY(other.save(second));QVERIFY(carousel->add(second));
  const auto edges=window.findChildren<PageEdge*>();QCOMPARE(edges.size(),2);
  // Paging controls exist for the strip and stay out of the way while drawing.
  QVERIFY(!carousel->editing());
  carousel->setEditing(true);QVERIFY(carousel->editing());
  QTest::qWait(60);
  for(auto edge:edges)QVERIFY(edge->opacity()<0.05);
  carousel->setEditing(false);QTest::qWait(60);
  // Reveal the paging controls for the reference capture.
  {QMouseEvent move(QEvent::MouseMove,QPointF(450,400),QPointF(450,400),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(carousel,&move);}
  QTest::qWait(500);
  for(auto edge:window.findChildren<PageEdge*>())QVERIFY(edge->isEnabled() && edge->opacity()>0.9);
  {
   // Buttons must keep their Material surface: a subclass that draws itself
   // loses the stylesheet fill unless it renders the whole control.
   auto primary=window.findChildren<ExpressiveButton*>();
   QVERIFY(!primary.isEmpty());
   ExpressiveButton *button=nullptr;
   for(auto b:primary)if(b->isVisible()&&b->width()>20){button=b;break;}
   QVERIFY(button);
   const QImage shot=button->grab().toImage();
   QSet<QRgb> colours;
   for(int y=0;y<shot.height();++y)for(int x=0;x<shot.width();++x)colours.insert(shot.pixel(x,y));
   QVERIFY2(colours.size()>1,"button rendered as a flat rectangle");
   const QImage surface=shot;QRgb centre=surface.pixel(surface.width()/2,surface.height()/2);const QPoint at=button->mapTo(&window,QPoint(0,0));
  }
  // Pointer activity reveals the counter and the paging controls.
  {QMouseEvent move(QEvent::MouseMove,QPointF(450,400),QPointF(450,400),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(carousel,&move);}
  QTest::qWait(700);
  {
   auto counters=window.findChildren<PageCounter*>();QCOMPARE(counters.size(),1);
   QVERIFY2(counters.first()->opacity()>0.9,"counter did not reveal on pointer activity");
   // Idle hides it again, together with the paging controls.
   QTest::qWait(2200);
   QVERIFY2(counters.first()->opacity()<0.05,"counter did not hide when idle");
  }
  {QMouseEvent move(QEvent::MouseMove,QPointF(450,400),QPointF(450,400),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(carousel,&move);}
  QTest::qWait(700);
  // Visual reference for manual review; harmless when the directory is absent.
  if(qEnvironmentVariableIsSet("HICS_SHOT_DIR")){QTest::qWait(250);window.repaint();QTest::qWait(120);{const auto full=window.grab();full.save(qEnvironmentVariable("HICS_SHOT_DIR")+"/carousel.png");for(auto b:window.findChildren<ExpressiveButton*>())if(b->isVisible()){b->grab().save(qEnvironmentVariable("HICS_SHOT_DIR")+"/button.png");break;}}}
 }
};
QTEST_MAIN(UiTest)
#include "ui_test.moc"
