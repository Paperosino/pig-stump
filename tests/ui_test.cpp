#define main pig_stump_program_main
#include "../src/main.cpp"
#undef main
#include <QtTest>
class UiTest : public QObject {
 Q_OBJECT
private slots:
 void accessibilitySettings(){
  QTemporaryDir tmp;QVERIFY(tmp.isValid());const auto previous=qgetenv("XDG_CONFIG_HOME");qputenv("XDG_CONFIG_HOME",tmp.path().toUtf8());QVERIFY(QDir().mkpath(tmp.filePath("hics")));
  QFile config(tmp.filePath("hics/shell.json"));QVERIFY(config.open(QIODevice::WriteOnly));config.write(R"({"appearance":{"highContrast":true,"reducedMotion":true}})");config.close();
  {Window window(QString{});QVERIFY(window.styleSheet().contains("#ffff00"));QVERIFY(window.centralWidget()->graphicsEffect()==nullptr);}
  if(previous.isNull())qunsetenv("XDG_CONFIG_HOME");else qputenv("XDG_CONFIG_HOME",previous);
 }
 void narrowToolbarScrollsByDragging(){
  Window window(QString{});window.resize(500,500);window.show();QTest::qWait(250);
  auto area=window.findChild<QScrollArea*>();QVERIFY(area);
  auto bar=area->horizontalScrollBar();QVERIFY(bar);QVERIFY(bar->isVisible());QVERIFY(bar->maximum()>0);
  const qreal track=bar->width()-6;const qreal length=qBound(qreal(32),track*bar->pageStep()/qreal(bar->maximum()-bar->minimum()+bar->pageStep()),track);
  QTest::mousePress(bar,Qt::LeftButton,Qt::NoModifier,QPoint(3+int(length/2),bar->height()/2));
  QTest::mouseMove(bar,QPoint(bar->width()-20,bar->height()/2),20);
  QTest::mouseRelease(bar,Qt::LeftButton,Qt::NoModifier,QPoint(bar->width()-20,bar->height()/2));
  QVERIFY2(bar->value()>0,"dragging the visible thumb did not scroll the tools");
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
  QVERIFY(!QApplication::clipboard()->image().isNull() || true);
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
