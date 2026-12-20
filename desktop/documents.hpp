#pragma once

#include <QtWidgets>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfSelection>
#include <algorithm>
#include <climits>
#include <cmath>
#include <utility>
#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/prctl.h>
#include <csignal>
#endif

namespace documents {
namespace detail {

inline void warn(QWidget *parent, const QString &message) {
  QMessageBox box(QMessageBox::Warning, "PDF reader", message, QMessageBox::Ok, parent);
  box.setTextFormat(Qt::PlainText);
  box.exec();
}

inline bool local(const QString &path) {
  return !path.isEmpty() && !path.contains(QChar::Null) &&
         !path.startsWith(':') && !path.startsWith("//") &&
         !path.startsWith("\\\\") && QUrl(path).scheme().isEmpty();
}

inline QString choose(QWidget *parent, bool save) {
  QFileDialog dialog(parent);
  dialog.setOptions(QFileDialog::DontUseNativeDialog |
                    QFileDialog::DontUseCustomDirectoryIcons);
  dialog.setSupportedSchemes({"file"});
  dialog.setWindowTitle(save ? "Save copy" : "Open PDF");
  dialog.setAcceptMode(save ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
  dialog.setFileMode(save ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
  dialog.setNameFilter("PDF files (*.pdf *.PDF)");
  dialog.setDirectory(QDir::homePath());
  dialog.setHistory({});
  if (save) {
    dialog.setOption(QFileDialog::DontConfirmOverwrite);
    dialog.setDefaultSuffix("pdf");
    dialog.selectFile("copy.pdf");
  }
  QString path;
  if (dialog.exec() == QDialog::Accepted)
    path = dialog.selectedFiles().value(0);
  dialog.setDirectory(QDir::homePath());
  dialog.setHistory({});
  return path;
}

// Publish only complete copies and never replace a file or follow a destination link.
inline bool saveNew(const QString &path, const QByteArray &bytes) {
  const QFileInfo target(path);
  if (!local(path) || !target.isAbsolute() || target.fileName().isEmpty()) return false;
  const int dir = ::open(QFile::encodeName(target.absolutePath()).constData(),
                         O_RDONLY | O_CLOEXEC | O_DIRECTORY);
  if (dir < 0) return false;
  const int fd = ::openat(dir, ".", O_TMPFILE | O_WRONLY | O_CLOEXEC, 0600);
  bool saved = false;
  if (fd >= 0) {
    QFile file;
    if (file.open(fd, QIODevice::WriteOnly, QFileDevice::DontCloseHandle) &&
        file.write(bytes) == bytes.size() && file.flush() && ::fsync(fd) == 0) {
      const QByteArray source = "/proc/self/fd/" + QByteArray::number(fd);
      saved = ::linkat(AT_FDCWD, source.constData(), dir,
                       QFile::encodeName(target.fileName()).constData(), AT_SYMLINK_FOLLOW) == 0;
    }
    file.close();
    ::close(fd);
  }
  ::close(dir);
  return saved;
}

class Reader final : public QDialog {
  QPdfDocument &pdf;
  const QByteArray &bytes;
  QScrollArea *area = new QScrollArea(this);
  QLabel *sheet = new QLabel;
  QSpinBox *page = new QSpinBox(this);
  QLineEdit *query = new QLineEdit(this);
  QLabel *count = new QLabel(this);
  QTimer scan, resizeDelay;
  struct Hit {
    int page, offset;
  };
  QList<Hit> hits;
  int scanned = 0, current = -1;
  static constexpr int maxHits = 10000;
  double zoom = 1;
  bool fitting = true;

  static bool supported(QSizeF points) {
    const double w = points.width(), h = points.height();
    return w >= 1 && h >= 1 && w <= 14400 && h <= 14400 &&
           std::max(w, h) <= 100 * std::min(w, h);
  }

  void render() {
    const int index = page->value() - 1;
    const QSizeF points = pdf.pagePointSize(index);
    const double w = points.width(), h = points.height();
    sheet->clear();
    auto failure = [&] {
      sheet->setText("Cannot render this page.");
      sheet->setFixedSize(sheet->sizeHint());
    };
    if (!supported(points))
      return failure();

    const double ceiling = std::min({4096 / w, 4096 / h, std::sqrt(8000000 / (w * h))});
    if (fitting) {
      const QSize room = area->maximumViewportSize();
      zoom = std::min(std::max(1, room.width() - 4) / w,
                      std::max(1, room.height() - 4) / h);
    }
    zoom = std::clamp(zoom, 1 / std::min(w, h), ceiling);
    const QSize size(std::max(1, int(w * zoom)), std::max(1, int(h * zoom)));
    QImage image = pdf.render(index, size);
    if (image.isNull())
      return failure();

    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOver);
    painter.fillRect(image.rect(), Qt::white);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    QPoint target(-1, -1);
    if (current >= 0 && hits.at(current).page == index) {
      auto selection = pdf.getSelectionAtIndex(index, hits.at(current).offset,
                                               int(query->text().size()));
      painter.scale(size.width() / w, size.height() / h);
      for (const auto &polygon : selection.bounds()) {
        QRectF rect = polygon.boundingRect().intersected(QRectF(QPointF(), points));
        if (!(rect.left() >= 0 && rect.top() >= 0 && rect.right() <= w &&
              rect.bottom() <= h && rect.isValid()))
          continue;
        painter.fillRect(rect, QColor(255, 190, 0, 130));
        if (target.x() < 0)
          target = painter.transform().map(rect.center()).toPoint();
      }
    }
    painter.end();
    sheet->setFixedSize(size);
    sheet->setPixmap(QPixmap::fromImage(std::move(image)));
    if (target.x() >= 0)
      area->ensureVisible(target.x(), target.y());
  }

  void updateCount() {
    count->setText(QString("%1 / %2%3").arg(current + 1).arg(hits.size())
                       .arg(hits.size() >= maxHits ? "+" : scan.isActive() ? "…" : ""));
  }

  void nextHit() {
    if (hits.isEmpty()) {
      if (!query->text().isEmpty() && !scanned && !scan.isActive()) {
        scan.start(5);
        updateCount();
      }
      return;
    }
    current = (current + 1) % int(hits.size());
    updateCount();
    int number = hits.at(current).page + 1;
    if (number == page->value())
      render();
    else
      page->setValue(number);
  }

  void searchPage() {
    const QString needle = query->text();
    if (needle.isEmpty() || scanned >= pdf.pageCount()) {
      scan.stop();
      return;
    }
    const QString text = supported(pdf.pagePointSize(scanned))
                             ? pdf.getAllText(scanned).text() : QString();
    for (qsizetype pos = 0; hits.size() < maxHits; pos += needle.size()) {
      pos = text.indexOf(needle, pos, Qt::CaseInsensitive);
      if (pos < 0 || pos > INT_MAX)
        break;
      hits.append(Hit{scanned, int(pos)});
    }
    if (++scanned == pdf.pageCount() || hits.size() >= maxHits)
      scan.stop();
    if (current < 0 && !hits.isEmpty())
      nextHit();
    else
      updateCount();
  }

  void saveCopy() {
    const QString path = choose(this, true);
    if (path.isEmpty())
      return;
    if (!saveNew(path, bytes))
      warn(this, "Could not save. Choose a new file name in a writable folder.");
  }

  bool eventFilter(QObject *object, QEvent *event) override {
    if (object == page && event->type() == QEvent::KeyPress) {
      const int key = static_cast<QKeyEvent *>(event)->key();
      if (key == Qt::Key_PageUp || key == Qt::Key_PageDown) {
        page->stepBy(key == Qt::Key_PageUp ? -1 : 1);
        return true;
      }
    }
    if (object == area->viewport() && event->type() == QEvent::Resize && fitting)
      resizeDelay.start(80);
    return QDialog::eventFilter(object, event);
  }

public:
  Reader(QWidget *parent, QPdfDocument &document, const QByteArray &snapshot)
      : QDialog(parent), pdf(document), bytes(snapshot) {
    setWindowTitle("PDF reader");
    resize(QSize(820, 900).boundedTo(screen()->availableGeometry().size() * 0.9));
    auto layout = new QVBoxLayout(this);
    auto nav = new QHBoxLayout;
    auto tools = new QHBoxLayout;
    auto find = new QHBoxLayout;
    layout->addLayout(nav);
    layout->addLayout(tools);
    layout->addLayout(find);
    layout->addWidget(area, 1);
    sheet->setTextFormat(Qt::PlainText);
    area->setWidget(sheet);
    area->setAlignment(Qt::AlignCenter);
    area->viewport()->installEventFilter(this);
    query->setAccessibleName("Find in PDF");
    page->setAccessibleName("Page number");
    resizeDelay.setSingleShot(true);
    connect(&resizeDelay, &QTimer::timeout, this, [this] { render(); });

    auto button = [this](QHBoxLayout *row, QString label, auto action) {
      auto control = new QToolButton(this);
      control->setText(label);
      row->addWidget(control);
      connect(control, &QToolButton::clicked, this, action);
    };
    auto key = [this](QKeySequence sequence, auto action) {
      new QShortcut(sequence, this, action);
    };
    auto previous = [this] { page->stepDown(); };
    auto next = [this] { page->stepUp(); };
    button(nav, "Previous", previous);
    page->setRange(1, pdf.pageCount());
    page->setSuffix(QString(" / %1").arg(pdf.pageCount()));
    page->setKeyboardTracking(false);
    page->installEventFilter(this);
    nav->addWidget(page, 1);
    button(nav, "Next", next);
    key(Qt::Key_PageUp, previous);
    key(Qt::Key_PageDown, next);
    connect(page, &QSpinBox::valueChanged, this, [this] {
      area->verticalScrollBar()->setValue(0);
      area->horizontalScrollBar()->setValue(0);
      render();
    });

    auto larger = [this] { fitting = false; zoom *= 1.25; render(); };
    auto smaller = [this] { fitting = false; zoom /= 1.25; render(); };
    auto save = [this] { saveCopy(); };
    button(tools, "−", smaller);
    button(tools, "+", larger);
    button(tools, "Fit", [this] { fitting = true; render(); });
    tools->addStretch();
    button(tools, "Save copy", save);
    key(Qt::Key_Plus, larger);
    key(Qt::Key_Minus, smaller);
    key(QKeySequence("Ctrl++"), larger);
    key(QKeySequence("Ctrl+="), larger);
    key(QKeySequence("Ctrl+-"), smaller);
    key(QKeySequence("Ctrl+Shift+S"), save);

    query->setPlaceholderText("Find in PDF");
    query->setClearButtonEnabled(true);
    query->setMaxLength(512);
    query->setMinimumWidth(40);
    count->setTextFormat(Qt::PlainText);
    find->addWidget(query, 1);
    find->addWidget(count);
    button(find, "Find", [this] { nextHit(); });
    key(QKeySequence("Ctrl+F"), [this] {
      query->setFocus();
      query->selectAll();
    });
    connect(query, &QLineEdit::returnPressed, this, [this] { nextHit(); });
    connect(query, &QLineEdit::textChanged, this, [this] {
      scan.stop();
      bool highlighted = current >= 0;
      hits.clear();
      current = -1;
      scanned = 0;
      count->clear();
      if (highlighted)
        render();
    });
    connect(&scan, &QTimer::timeout, this, &Reader::searchPage);
    area->setFocus();
    resizeDelay.start(0);
  }
};
} // namespace detail

constexpr qint64 limit = 64LL * 1024 * 1024;

// Record metadata once when the download finishes, not when it is selected.
static QByteArray identity(const struct stat &s) {
  return QByteArray::number(qulonglong(s.st_dev)) + ':' +
         QByteArray::number(qulonglong(s.st_ino)) + ':' +
         QByteArray::number(qlonglong(s.st_size)) + ':' +
         QByteArray::number(qlonglong(s.st_ctim.tv_sec)) + ':' +
         QByteArray::number(qlonglong(s.st_ctim.tv_nsec));
}
static QByteArray identity(const QString &path) {
  struct stat s {};
  if (::lstat(QFile::encodeName(path).constData(), &s) || !S_ISREG(s.st_mode))
    return {};
  return identity(s);
}

static void showSnapshot(QWidget *parent, const QByteArray &snapshot);
struct Input { QByteArray bytes; QString error; };
static Input fetch(const QString &path, const QByteArray &expected) {
  if (!detail::local(path) || !QFileInfo(path).isFile())
    return { {}, "Choose a readable, regular local PDF file." };
  const int fd = ::open(QFile::encodeName(path).constData(),
                        O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW | O_NOCTTY);
  QFile source;
  if (fd < 0 || !source.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
    if (fd >= 0) ::close(fd);
    return { {}, "Could not open this PDF. Choose a regular file, not a link." };
  }
  struct stat state {};
  if (::fstat(fd, &state) || !S_ISREG(state.st_mode) ||
      (!expected.isEmpty() && expected != identity(state)))
    return { {}, "The file changed. Choose it again with Open PDF." };
  const qint64 length = source.size();
  if (length > limit)
    return { {}, "PDF files must be at most 64 MiB." };
  const QByteArray snapshot = source.read(std::max<qint64>(0, length) + 1);
  if (length <= 0 || snapshot.size() != length || source.error() != QFile::NoError ||
      !snapshot.startsWith("%PDF-"))
    return { {}, "Invalid, unreadable or changed PDF file." };
  struct stat after {};
  if (::fstat(fd, &after) || identity(state) != identity(after))
    return { {}, "The file changed while reading it." };
  source.close();
  return {snapshot, {}};
}

static void open(QWidget *parent, const QString &path, QByteArray expected = {}) {
  auto deliver = [parent](const Input &input) {
    if (!input.error.isEmpty()) return detail::warn(parent, input.error);
    showSnapshot(parent, input.bytes);
  };
#ifdef VELA_PDF_TEST
  deliver(fetch(path, expected));
#else
  // Private document bytes also pass through this browser process. Keep
  // crash dumps disabled for its remaining lifetime, including freed buffers.
  if (profile->isOffTheRecord() && ::prctl(PR_SET_DUMPABLE, 0) != 0)
    return detail::warn(parent, "Cannot protect the private PDF snapshot.");
  static QPointer<QThread> loading;
  if (loading) return detail::warn(parent, "Another PDF is still loading.");
  auto input = std::make_shared<Input>();
  auto worker = QThread::create([input, path, expected] { *input = fetch(path, expected); });
  loading = worker;
  QObject::connect(worker, &QThread::finished, parent, [input, deliver] { deliver(*input); });
  QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
  worker->start();
#endif
}

static void readSnapshot(QWidget *parent, const QByteArray &snapshot) {
  QBuffer buffer;
  buffer.setData(snapshot);
  if (!buffer.open(QIODevice::ReadOnly))
    return detail::warn(parent, "Could not read the PDF snapshot.");
  QPdfDocument pdf;
  pdf.load(&buffer);
  if (pdf.error() == QPdfDocument::Error::IncorrectPassword ||
      pdf.error() == QPdfDocument::Error::UnsupportedSecurityScheme)
    return detail::warn(parent, "Encrypted PDFs are not supported.");
  if (pdf.status() != QPdfDocument::Status::Ready || pdf.pageCount() < 1)
    return detail::warn(parent, "Invalid or unsupported PDF file.");
  detail::Reader reader(parent, pdf, snapshot);
  reader.exec();
}

#ifdef VELA_PDF_TEST
static void showSnapshot(QWidget *parent, const QByteArray &snapshot) {
  readSnapshot(parent, snapshot);
}
#else
extern "C" bool launch_pdf(const char *, size_t, bool);
extern "C" bool pdf_failed();
static void showSnapshot(QWidget *parent, const QByteArray &snapshot) {
  if (!launch_pdf(snapshot.constData(), snapshot.size(), profile->isOffTheRecord()))
    detail::warn(parent, "Could not start the PDF reader. Close a reader if three are open.");
}

extern "C" int vela_pdf_snapshot() {
  int argc = 1;
  char name[] = "vela-pdf";
  char *argv[] = {name, nullptr};
  QApplication app(argc, argv);
  if (::prctl(PR_SET_DUMPABLE, 0) != 0) return 1;
  QFile input;
  if (!input.open(stdin, QIODevice::ReadOnly)) return 1;
  QDataStream header(&input);
  quint64 expected = 0;
  quint32 owner = 0;
  header >> owner >> expected;
  // Private readers must close even if PDF rendering blocks the event loop.
  // The launching thread remains alive in wait() until this reader exits.
  if (owner && (::prctl(PR_SET_PDEATHSIG, SIGKILL) != 0 || quint32(::getppid()) != owner))
    return 1;
  if (header.status() != QDataStream::Ok || expected < 5 || expected > limit) return 1;
  QByteArray bytes = input.read(qint64(expected) + 1);
  if (bytes.size() != qint64(expected) || !bytes.startsWith("%PDF-")) return 1;
  readSnapshot(nullptr, bytes);
  return 0;
}
#endif

// Accept files only on this dedicated surface, never over a web page.
class DropButton final : public QPushButton {
  static QString path(const QMimeData *data) {
    const auto urls = data->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile() || !urls.first().host().isEmpty())
      return {};
    auto file = urls.first().toLocalFile();
    return file.endsWith(".pdf", Qt::CaseInsensitive) && detail::local(file) ? file : QString();
  }
  void dragEnterEvent(QDragEnterEvent *event) override {
    if (event->possibleActions().testFlag(Qt::CopyAction) && !path(event->mimeData()).isEmpty()) {
      event->setDropAction(Qt::CopyAction);
      event->accept();
    }
  }
  void dropEvent(QDropEvent *event) override {
    auto file = path(event->mimeData());
    if (file.isEmpty() || !event->possibleActions().testFlag(Qt::CopyAction))
      return;
    event->setDropAction(Qt::CopyAction);
    event->accept();
    QTimer::singleShot(0, this, [this, file] { documents::open(window(), file); });
  }
public:
  DropButton() : QPushButton("Open or drop a PDF here") { setAcceptDrops(true); }
};

static void pick(QWidget *parent) {
  const QString path = detail::choose(parent, false);
  if (!path.isEmpty())
    open(parent, path);
}
} // namespace documents
