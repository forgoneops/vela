#define VELA_PDF_TEST
#include "../documents.hpp"
#include <QtGui/QPdfWriter>

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QTemporaryDir root;
  if (!root.isValid()) return 1;
  auto reject = [&](QString name, QString expected) {
    bool seen = false;
    QTimer::singleShot(0, &app, [&] {
      auto dialog = QApplication::activeModalWidget();
      auto message = qobject_cast<QMessageBox *>(dialog);
      seen = message && message->text().contains(expected);
      if (dialog) dialog->close();
    });
    documents::open(nullptr, root.filePath(name));
    if (!seen) qFatal("Expected rejection: %s", qPrintable(expected));
    qInfo() << "PASS" << expected;
  };
  reject("missing.pdf", "readable");
  QFile bad(root.filePath("bad.pdf"));
  if (!bad.open(QIODevice::WriteOnly)) return 1;
  bad.write("%PDF-1.7\nbroken");
  bad.close();
  reject("bad.pdf", "Invalid");
  if (!bad.resize(64 * 1024 * 1024 + 1)) return 1;
  reject("bad.pdf", "64 MiB");
  auto original = root.filePath("original.pdf");
  {
    QPdfWriter pdf(original);
    QPainter painter(&pdf);
    painter.drawText(100, 100, "Test");
  }
  auto copy = root.filePath("copy.pdf");
  auto alias = root.filePath("alias.pdf");
  if (!documents::detail::saveNew(copy, "first") ||
      documents::detail::saveNew(copy, "overwrite") ||
      !QFile::link(copy, alias) || documents::detail::saveNew(alias, "overwrite")) return 1;
  QFile check(copy);
  if (!check.open(QIODevice::ReadOnly) || check.readAll() != "first") return 1;
  documents::DropButton drop;
  drop.show();
  QMimeData mime;
  auto accepts = [&](QList<QUrl> urls, Qt::DropAction action) {
    mime.setUrls(urls);
    QDragEnterEvent enter(QPointF(2, 2), action, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&drop, &enter);
    return enter.isAccepted();
  };
  const auto url = QUrl::fromLocalFile(original);
  if (accepts({QUrl("https://example.org/a.pdf")}, Qt::CopyAction) ||
      accepts({url, url}, Qt::CopyAction) || accepts({url}, Qt::MoveAction) ||
      !accepts({url}, Qt::CopyAction)) return 1;
  QDropEvent event(QPointF(2, 2), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(&drop, &event);
  if (!event.isAccepted()) return 1;
  bool opened = false;
  QTimer::singleShot(50, &app, [&] {
    auto reader = QApplication::activeModalWidget();
    opened = reader && reader->findChild<QSpinBox *>();
    if (reader) reader->close();
    app.quit();
  });
  app.exec();
  if (!opened || !QFile::exists(original)) return 1;
  if (QProcess::execute("qpdf", {"--encrypt", "test", "owner", "256", "--",
                                 original, root.filePath("locked.pdf")}) != 0)
    return 1;
  reject("locked.pdf", "Encrypted");
}
