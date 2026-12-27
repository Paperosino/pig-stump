#include "../src/editor.hpp"
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
class EditorTest : public QObject {
 Q_OBJECT
private slots:
 void spotlightAndLoupe(){
  Canvas c;
  c.resize(124,124);
  Canvas::Document doc;
  doc.image=QImage(100,100,QImage::Format_ARGB32_Premultiplied);
  doc.image.fill(Qt::white);
  for(int x=55;x<=59;++x)
   for(int y=30;y<=70;++y)doc.image.setPixelColor(x,y,Qt::blue);
  doc.savedKey=doc.image.cacheKey();
  c.restore(doc);
  auto mark=[&](Canvas::Tool tool) {
   c.setTool(tool);
   QTest::mousePress(&c,Qt::LeftButton,{},QPoint(92,92));
   QTest::mouseMove(&c,QPoint(32,32));
   QCOMPARE(c.image(),doc.image);
   QTest::mouseRelease(&c,Qt::LeftButton,{},QPoint(32,32));
  };
  mark(Canvas::Tool::Loupe);
  QCOMPARE(c.image().pixelColor(65,50),QColor(Qt::blue));
  QCOMPARE(c.image().pixelColor(26,26),QColor(Qt::white));
  c.undo();
  QCOMPARE(c.image(),doc.image);
  mark(Canvas::Tool::Spotlight);
  QCOMPARE(c.image().pixelColor(50,50),QColor(Qt::white));
  QVERIFY(c.image().pixelColor(5,5).red()<120);
  c.undo();
  QTest::mouseClick(&c,Qt::LeftButton,{},QPoint(50,50));
  QVERIFY(!c.modified());
  c.redo();
  QVERIFY(c.image().pixelColor(5,5).red()<120);
 }

 void zoomAndPanKeepSourceCoordinates(){
  Canvas c;
  c.resize(224,224);
  Canvas::Document doc;
  doc.image=QImage(400,400,QImage::Format_ARGB32_Premultiplied);
  doc.image.fill(Qt::white);
  doc.savedKey=doc.image.cacheKey();
  c.restore(doc);
  QCOMPARE(c.scale(),0.5);
  c.actualSize();
  QCOMPARE(c.scale(),1.);
  QWheelEvent wheel(QPointF(162,112),QPointF(162,112),{},QPoint(0,120),
                    Qt::NoButton,Qt::ControlModifier,Qt::NoScrollPhase,false);
  QApplication::sendEvent(&c,&wheel);
  QCOMPARE(c.scale(),1.25);
  QCOMPARE(c.document().center,QPointF(210,200));
  QTest::mousePress(&c,Qt::MiddleButton,{},QPoint(112,112));
  QTest::mouseRelease(&c,Qt::MiddleButton,{},QPoint(162,112));
  QCOMPARE(c.document().center,QPointF(170,200));
  QTest::keyPress(&c,Qt::Key_Space);
  QTest::mousePress(&c,Qt::LeftButton,{},QPoint(112,112));
  QTest::mouseMove(&c,QPoint(170,120));
  c.cancelInteraction();
  QTest::mouseRelease(&c,Qt::LeftButton,{},QPoint(170,120));
  QTest::keyRelease(&c,Qt::Key_Space);
  QCOMPARE(c.document().center,QPointF(170,200));
  QVERIFY(!c.modified());
  QVERIFY(c.document().undo.isEmpty());
  c.setColor(Qt::red);
  QTest::mouseClick(&c,Qt::LeftButton,{},QPoint(112,112));
  QCOMPARE(c.image().pixelColor(170,200),QColor(Qt::red));
  QTemporaryDir tmp;
  const auto file=tmp.filePath("all.png");
  QVERIFY(c.save(file));
  QCOMPARE(QImage(file).size(),QSize(400,400));
  c.undo();
  QCOMPARE(c.scale(),1.25);
  c.fit();
  QCOMPARE(c.scale(),0.5);
  QCOMPARE(c.image(),doc.image);
 }

 void shiftConstrainsDrawing() {
  Canvas c;
  c.resize(124,124);
  Canvas::Document doc;
  doc.image=QImage(100,100,QImage::Format_ARGB32_Premultiplied);
  doc.image.fill(Qt::white);
  auto draw=[&](Canvas::Tool tool,QPoint from,QPoint to,Qt::KeyboardModifiers modifiers){
   c.restore(doc);
   c.setTool(tool);
   QTest::mousePress(&c,Qt::LeftButton,{},from+QPoint(12,12));
   QTest::mouseRelease(&c,Qt::LeftButton,modifiers,to+QPoint(12,12));
   return c.image();
  };
  auto check=[&](Canvas::Tool tool,QPoint from,QPoint to,QPoint expected){
   const QImage snapped=draw(tool,from,to,Qt::ShiftModifier);
   QCOMPARE(snapped,draw(tool,from,expected,Qt::NoModifier));
   QVERIFY(snapped!=draw(tool,from,to,Qt::NoModifier));
  };
  check(Canvas::Tool::Line,{10,10},{70,20},{70,10});
  check(Canvas::Tool::Line,{80,80},{72,10},{80,10});
  check(Canvas::Tool::Arrow,{10,80},{70,40},{60,30});
  check(Canvas::Tool::Rectangle,{80,80},{30,50},{30,30});
  check(Canvas::Tool::Ellipse,{10,60},{70,85},{49,99});
 }

 void stepAndRedaction() {
  QTemporaryDir tmp;
  Canvas c;
  c.resize(224,224);
  QImage image(100,100,QImage::Format_ARGB32);
  image.fill(Qt::white);
  QVERIFY(image.save(tmp.filePath("original.png")));
  QVERIFY(c.load(tmp.filePath("original.png")));
  c.setTool(Canvas::Tool::Step);
  QTest::mouseClick(&c,Qt::LeftButton,{},QPoint(100,100));
  QCOMPARE(c.document().step,2);
  QVERIFY(c.image().pixelColor(41,41)!=QColor(Qt::white));
  c.undo();
  QCOMPARE(c.document().step,1);
  c.redo();
  QCOMPARE(c.document().step,2);
  c.setTool(Canvas::Tool::Highlight);
  QTest::mousePress(&c,Qt::LeftButton,{},QPoint(20,20));
  QTest::mouseRelease(&c,Qt::LeftButton,{},QPoint(60,60));
  QVERIFY(c.image().pixelColor(12,12).green()>100);
  QVERIFY(c.image().pixelColor(12,12).green()<255);
  c.setTool(Canvas::Tool::Redact);
  c.setColor(Qt::transparent);
  QTest::mousePress(&c,Qt::LeftButton,{},QPoint(115,115));
  QTest::mouseRelease(&c,Qt::LeftButton,{},QPoint(220,220));
  QVERIFY(c.save(tmp.filePath("shared.png")));
  QImage saved(tmp.filePath("shared.png"));
  QCOMPARE(saved.pixelColor(99,99),QColor(Qt::black));
  QCOMPARE(saved.pixelColor(60,60),QColor(Qt::black));
  c.undo();
  QCOMPARE(c.image().pixelColor(99,99),QColor(Qt::white));
 }

 void drawUndoRedoAndSave(){
  QTemporaryDir tmp;QImage image(100,100,QImage::Format_ARGB32);image.fill(Qt::white);const auto original=tmp.filePath("source.png");QVERIFY(image.save(original));
  Canvas canvas;canvas.resize(224,224);canvas.show();QString error;QVERIFY2(canvas.load(original,&error),qPrintable(error));canvas.setColor(Qt::red);canvas.setWidth(8);
  QTest::mousePress(&canvas,Qt::LeftButton,Qt::NoModifier,QPoint(35,35));QTest::mouseMove(&canvas,QPoint(100,100),10);QTest::mouseRelease(&canvas,Qt::LeftButton,Qt::NoModifier,QPoint(100,100));
  QVERIFY(canvas.modified());QVERIFY(canvas.image()!=image);canvas.undo();QCOMPARE(canvas.image().pixelColor(20,20),QColor(Qt::white));canvas.redo();QVERIFY(canvas.image()!=image);
  const auto saved=tmp.filePath("out.png");QVERIFY2(canvas.save(saved,&error),qPrintable(error));QVERIFY(!canvas.modified());QImage result(saved);QCOMPARE(result.size(),image.size());QCOMPARE(result.pixelColor(20,20),canvas.image().pixelColor(20,20));
 }
 void drawingTools_data(){QTest::addColumn<int>("tool");QTest::newRow("line")<<int(Canvas::Tool::Line);QTest::newRow("arrow")<<int(Canvas::Tool::Arrow);QTest::newRow("rectangle")<<int(Canvas::Tool::Rectangle);QTest::newRow("ellipse")<<int(Canvas::Tool::Ellipse);}
 void drawingTools(){QFETCH(int,tool);QTemporaryDir tmp;QImage image(100,100,QImage::Format_ARGB32);image.fill(Qt::white);auto file=tmp.filePath("source.png");QVERIFY(image.save(file));Canvas c;c.resize(224,224);c.show();QVERIFY(c.load(file));c.setTool(Canvas::Tool(tool));c.setColor(Qt::blue);QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,QPoint(35,35));QTest::mouseMove(&c,QPoint(150,150),10);QCOMPARE(c.image().pixelColor(20,20),QColor(Qt::white));QTest::mouseRelease(&c,Qt::LeftButton,Qt::NoModifier,QPoint(150,150));QVERIFY(c.image()!=image);c.undo();QCOMPARE(c.image().pixelColor(20,20),QColor(Qt::white));}
 void pickerReadsRenderedImage(){QTemporaryDir tmp;QImage image(20,20,QImage::Format_ARGB32);image.fill(Qt::green);auto file=tmp.filePath("source.png");QVERIFY(image.save(file));Canvas c;c.resize(120,120);c.show();QVERIFY(c.load(file));c.setTool(Canvas::Tool::Picker);QSignalSpy spy(&c,&Canvas::colorPicked);QTest::mouseClick(&c,Qt::LeftButton,Qt::NoModifier,QPoint(60,60));QCOMPARE(spy.count(),1);QCOMPARE(spy.first().first().value<QColor>(),QColor(Qt::green));QVERIFY(!c.modified());}
 void geometryAndHistory(){
  QTemporaryDir tmp;
  QImage source(100,100,QImage::Format_ARGB32_Premultiplied);
  source.fill(Qt::white);
  source.setPixelColor(10,20,Qt::red);
  auto path=tmp.filePath("original.png");
  QVERIFY(source.save(path));
  Canvas c;
  c.resize(224,224);
  c.show();
  QVERIFY(c.load(path));
  c.setTool(Canvas::Tool::Crop);
  const auto original=c.image();
  const auto cropped=original.copy(10,20,60,40);
  QPoint a(32,52),b(152,132);
  for(int i=0;i<2;++i){
   QTest::mousePress(&c,Qt::LeftButton,{},a);
   QTest::mouseMove(&c,b);
   QCOMPARE(c.image(),original);
   QTest::mouseRelease(&c,Qt::LeftButton,{},b);
   QCOMPARE(c.image(),cropped);
   c.undo();
   QVERIFY(!c.modified());
   std::swap(a,b);
  }
  QTest::mousePress(&c,Qt::LeftButton,{},a);
  c.cancelInteraction();
  QTest::mouseRelease(&c,Qt::LeftButton,{},b);
  QCOMPARE(c.image(),original);
  c.setTool(Canvas::Tool::Pen);
  QTest::mousePress(&c,Qt::LeftButton,{},a);
  c.cancelInteraction();
  QTest::mouseRelease(&c,Qt::LeftButton,{},b);
  QCOMPARE(c.image(),original);
  c.redo();
  c.rotate(90);
  QCOMPARE(c.image().size(),QSize(40,60));
  QCOMPARE(c.image().pixelColor(39,0),QColor(Qt::red));
  auto out=tmp.filePath("edited.png");
  QVERIFY(c.save(out));
  QCOMPARE(QImage(out).convertToFormat(c.image().format()),c.image());
  c.rotate(-90);
  QCOMPARE(c.image(),cropped);
  QVERIFY(c.modified());
  c.undo();
  QVERIFY(!c.modified());
 }
 void reportsInvalidFile(){Canvas c;QString error;QVERIFY(!c.load("/not/a/file",&error));QVERIFY(!error.isEmpty());}
};
QTEST_MAIN(EditorTest)
#include "editor_test.moc"
