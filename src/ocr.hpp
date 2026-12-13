#pragma once
#include <QImage>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <sys/file.h>
#include <sys/resource.h>

struct Recognition {
  QString text, error;
};

// Runs on the thread pool with an implicitly shared image, never on the GUI
// thread.
inline Recognition recognizeText(const QImage &image) {
  const auto runtime =
      QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
  QFile lock(runtime + "/hics-ocr.lock");
  if (runtime.isEmpty() || !lock.open(QIODevice::WriteOnly | QIODevice::Append))
    return {{}, "Не удалось открыть временный каталог OCR"};
  if (flock(lock.handle(), LOCK_EX | LOCK_NB) != 0)
    return {{}, "Распознавание текста уже выполняется"};
  QTemporaryFile input(runtime + "/pig-stump-in-XXXXXX"),
      output(runtime + "/pig-stump-out-XXXXXX");
  if (!input.open() || !output.open() ||
      !image.convertToFormat(QImage::Format_Grayscale8).save(&input, "PNG") ||
      !input.flush())
    return {{}, "Не удалось подготовить снимок"};
  QProcess child;
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("OMP_THREAD_LIMIT", "1");
  child.setProcessEnvironment(env);
  child.setStandardOutputFile(output.fileName());
  child.setStandardErrorFile(QProcess::nullDevice());
  child.setChildProcessModifier([] {
    const rlimit memory{512u << 20, 512u << 20}, bytes{256u << 10, 256u << 10};
    setrlimit(RLIMIT_AS, &memory);
    setrlimit(RLIMIT_FSIZE, &bytes);
    setpriority(PRIO_PROCESS, 0, 8);
  });
  child.start("tesseract", {input.fileName(), "stdout", "-l", "eng+rus",
                            "--oem", "1", "--psm", "6", "quiet"});
  if (!child.waitForStarted(3000))
    return {{}, "Не удалось запустить Tesseract"};
  if (!child.waitForFinished(18000)) {
    child.kill();
    child.waitForFinished(1000);
    return {{}, "Превышено время распознавания"};
  }
  if (child.exitStatus() != QProcess::NormalExit || child.exitCode() != 0 ||
      output.size() >= 256 * 1024)
    return {{}, "Ошибка OCR. Проверьте языковые пакеты rus и eng"};
  const auto text = QString::fromUtf8(output.readAll()).trimmed();
  return {text, text.isEmpty() ? QStringLiteral("Текст не найден") : QString()};
}
