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
};
QTEST_MAIN(UiTest)
#include "ui_test.moc"
