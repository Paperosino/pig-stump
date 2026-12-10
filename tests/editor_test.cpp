#include "../src/editor.hpp"
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
class EditorTest : public QObject {
 Q_OBJECT
private slots:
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
 void reportsInvalidFile(){Canvas c;QString error;QVERIFY(!c.load("/not/a/file",&error));QVERIFY(!error.isEmpty());}
};
QTEST_MAIN(EditorTest)
#include "editor_test.moc"
