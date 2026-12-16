#pragma once
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QQueue>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QTimer>
#include <QWheelEvent>
#include <cmath>
#include <cstdio>
#include <functional>

namespace engineTab {

static constexpr int kInitialViewportWidth = 800;
static constexpr int kInitialViewportHeight = 500;
static constexpr int kMinViewportDim = 1;
static constexpr int kMaxViewportDim = 4096;
static constexpr qsizetype kMaxLineBytes = 16 * 1024 * 1024;
static constexpr qsizetype kMaxBase64Bytes = 16 * 1024 * 1024;
static constexpr qsizetype kMaxStderrChunk = 4096;
static constexpr qint64 kMaxPendingWriteBytes = 16 * 1024;
static constexpr int kWheelCoalesceMs = 16;
static constexpr int kMaxWheelDelta = 4096;
static constexpr double kWheelPixelsPerNotch = 100.0;

static bool isLoopbackHost(const QString &host) {
  const QString h = host.trimmed().toLower();
  if (h == "127.0.0.1" || h == "localhost" || h == "::1" || h == "[::1]")
    return true;
  if (!h.startsWith("127."))
    return false;
  const QStringList parts = h.split('.');
  if (parts.size() != 4)
    return false;
  for (const QString &part : parts) {
    if (part.isEmpty() || part.size() > 3)
      return false;
    bool ok = false;
    int val = part.toInt(&ok);
    if (!ok || val < 0 || val > 255)
      return false;
    for (QChar ch : part)
      if (!ch.isDigit())
        return false;
  }
  return true;
}

static bool isLoopbackUrl(const QString &raw, QUrl *parsed = nullptr) {
  const QString trimmed = raw.trimmed();
  if (trimmed.isEmpty() || trimmed.size() > 4096 ||
      trimmed.contains(QRegularExpression("\\s")))
    return false;
  const QUrl u(trimmed, QUrl::StrictMode);
  if (!u.isValid() || (u.scheme() != "http" && u.scheme() != "https") ||
      u.host().isEmpty() || !u.userInfo().isEmpty() || u.port() == 0 ||
      !isLoopbackHost(u.host()))
    return false;
  if (parsed)
    *parsed = u;
  return true;
}

static int nextTabId() {
  static int seq = 0;
  return --seq;
}

class EngineCanvas final : public QWidget {
  QPixmap frame_;
  QPointF pressPosition_;
  enum class Gesture { Idle, Pressed, Dragging };
  Gesture gesture_ = Gesture::Idle;
  bool awaitingFrame_ = false;
  QPoint pressViewport_;
  QPoint lastViewport_;

  void advanceDrag(const QPointF &pos) {
    if (gesture_ == Gesture::Idle ||
        (gesture_ == Gesture::Pressed && withinTapDistance(pos)))
      return;
    gesture_ = Gesture::Dragging;
    int x = 0, y = 0;
    const QRect bounds = targetRect();
    if (!bounds.isValid()) {
      gesture_ = Gesture::Idle;
      return;
    }
    const QPointF edge(qBound(double(bounds.left()), pos.x(), double(bounds.right())),
                       qBound(double(bounds.top()), pos.y(), double(bounds.bottom())));
    if (!mapToViewport(edge, x, y)) {
      gesture_ = Gesture::Idle;
      return;
    }
    const QPoint delta = lastViewport_ - QPoint(x, y);
    lastViewport_ = QPoint(x, y);
    if (!delta.isNull() && onWheel)
      onWheel(pressViewport_.x(), pressViewport_.y(),
              qBound(-kMaxWheelDelta, delta.x(), kMaxWheelDelta),
              qBound(-kMaxWheelDelta, delta.y(), kMaxWheelDelta));
  }

  bool withinTapDistance(const QPointF &pos) const {
    return (pos - pressPosition_).manhattanLength() < QApplication::startDragDistance();
  }

  QSize logicalViewport_{kInitialViewportWidth, kInitialViewportHeight};

  QSize referenceSize() const {
    if (!frame_.isNull() && frame_.width() > 0 && frame_.height() > 0)
      return frame_.size();
    return logicalViewport_;
  }

  QRect targetRect() const {
    const QSize ref = referenceSize();
    if (ref.width() <= 0 || ref.height() <= 0 || width() <= 0 || height() <= 0)
      return {};
    if (ref == size())
      return QRect(0, 0, width(), height());
    const QSize fitted = ref.scaled(size(), Qt::KeepAspectRatio);
    return QRect((width() - fitted.width()) / 2,
                 (height() - fitted.height()) / 2, fitted.width(),
                 fitted.height());
  }

  bool mapToViewport(const QPointF &pos, int &px, int &py) const {
    const QRect target = targetRect();
    const QSize ref = referenceSize();
    if (!target.isValid() || target.width() <= 0 || target.height() <= 0 ||
        ref.width() <= 0 || ref.height() <= 0)
      return false;
    if (!QRectF(target).contains(pos))
      return false;
    const double rx = (pos.x() - target.x()) / double(target.width());
    const double ry = (pos.y() - target.y()) / double(target.height());
    px = qBound(0, int(std::lround(rx * ref.width())), qMax(0, ref.width() - 1));
    py = qBound(0, int(std::lround(ry * ref.height())),
                qMax(0, ref.height() - 1));
    return true;
  }

  static bool isSinglePrintableScalar(const QString &text) {
    if (text.size() == 1) {
      const QChar c = text.at(0);
      return !c.isSurrogate() && QChar::isPrint(c.unicode());
    }
    if (text.size() == 2 && text.at(0).isHighSurrogate() &&
        text.at(1).isLowSurrogate()) {
      const char32_t cp = QChar::surrogateToUcs4(text.at(0), text.at(1));
      return QChar::isPrint(cp);
    }
    return false;
  }

  static QString mapKeyEvent(const QKeyEvent *e) {
    switch (e->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
      return QStringLiteral("Enter");
    case Qt::Key_Backspace:
      return QStringLiteral("Backspace");
    case Qt::Key_Delete:
      return QStringLiteral("Delete");
    case Qt::Key_Left:
      return QStringLiteral("ArrowLeft");
    case Qt::Key_Right:
      return QStringLiteral("ArrowRight");
    case Qt::Key_Up:
      return QStringLiteral("ArrowUp");
    case Qt::Key_Down:
      return QStringLiteral("ArrowDown");
    case Qt::Key_Home:
      return QStringLiteral("Home");
    case Qt::Key_End:
      return QStringLiteral("End");
    default:
      break;
    }
    const QString text = e->text();
    if (isSinglePrintableScalar(text))
      return text;
    return {};
  }

public:
  std::function<void(int, int)> onClick;
  std::function<void(int, int, int, int)> onWheel;
  std::function<void(const QString &, bool)> onKey;
  std::function<void(int, int)> onResize;

  explicit EngineCanvas(QWidget *parent = nullptr) : QWidget(parent) {
    setObjectName("velaEngineCanvas");
    setAccessibleName("Vela Engine viewport");
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setMinimumSize(160, 120);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  }

  QSize sizeHint() const override {
    return QSize(kInitialViewportWidth, kInitialViewportHeight);
  }

  void setFrame(const QPixmap &pixmap) {
    if (frame_.size() != pixmap.size())
      gesture_ = Gesture::Idle;
    awaitingFrame_ = false;
    frame_ = pixmap;
    update();
  }

  void historyUnchanged() {
    gesture_ = Gesture::Idle;
    awaitingFrame_ = frame_.isNull();
  }

  void beginNavigation() {
    gesture_ = Gesture::Idle;
    awaitingFrame_ = true;
  }

  void clearFrame() {
    gesture_ = Gesture::Idle;
    frame_ = QPixmap();
    update();
  }

  void setLogicalViewport(int w, int h) {
    logicalViewport_ = QSize(qBound(kMinViewportDim, w, kMaxViewportDim),
                             qBound(kMinViewportDim, h, kMaxViewportDim));
    update();
  }

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), QColor("#0d131a"));
    const QRect target = targetRect();
    if (!frame_.isNull() && target.isValid()) {
      p.setRenderHint(QPainter::SmoothPixmapTransform,
                      frame_.size() != target.size());
      p.drawPixmap(target, frame_, frame_.rect());
      return;
    }
    p.setPen(QColor("#8ea0b5"));
    p.drawText(rect(), Qt::AlignCenter, "Vela Engine · waiting for frame");
  }

  bool event(QEvent *e) override {
    switch (e->type()) {
    case QEvent::Wheel:
    case QEvent::UngrabMouse:
    case QEvent::WindowDeactivate:
    case QEvent::FocusOut:
    case QEvent::Hide:
    case QEvent::TouchCancel:
      gesture_ = Gesture::Idle;
      break;
    default:
      break;
    }
    return QWidget::event(e);
  }

  void mousePressEvent(QMouseEvent *e) override {
    gesture_ = Gesture::Idle;
    if (e->button() != Qt::LeftButton) {
      QWidget::mousePressEvent(e);
      return;
    }
    setFocus(Qt::MouseFocusReason);
    pressPosition_ = e->position();
    if (!awaitingFrame_ && !frame_.isNull() &&
        mapToViewport(pressPosition_, pressViewport_.rx(), pressViewport_.ry())) {
      lastViewport_ = pressViewport_;
      gesture_ = Gesture::Pressed;
    }
    e->accept();
  }

  void mouseMoveEvent(QMouseEvent *e) override {
    if (gesture_ == Gesture::Idle || !(e->buttons() & Qt::LeftButton)) {
      gesture_ = Gesture::Idle;
      QWidget::mouseMoveEvent(e);
      return;
    }
    advanceDrag(e->position());
    e->accept();
  }

  void mouseReleaseEvent(QMouseEvent *e) override {
    if (e->button() != Qt::LeftButton) {
      QWidget::mouseReleaseEvent(e);
      return;
    }
    // A move may be coalesced away, or the pointer may return after a drag.
    advanceDrag(e->position());
    const bool tap = gesture_ == Gesture::Pressed;
    gesture_ = Gesture::Idle;
    e->accept();
    int px = 0, py = 0;
    if (tap && onClick && QRectF(targetRect()).contains(e->position()) &&
        mapToViewport(pressPosition_, px, py))
      onClick(px, py);
  }

  void wheelEvent(QWheelEvent *e) override {
    // Wheel input follows the pointer without stealing keyboard focus.
    const Qt::KeyboardModifiers mods = e->modifiers();
    if (mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
      QWidget::wheelEvent(e);
      return;
    }
    int px = 0;
    int py = 0;
    if (!mapToViewport(e->position(), px, py)) {
      QWidget::wheelEvent(e);
      return;
    }
    int dx = 0;
    int dy = 0;
    const QPoint pixelDelta = e->pixelDelta();
    if (!pixelDelta.isNull()) {
      dx = -pixelDelta.x();
      dy = -pixelDelta.y();
    } else {
      const QPoint angleDelta = e->angleDelta();
      if (!angleDelta.isNull()) {
        dx = int(std::lround(-double(angleDelta.x()) * kWheelPixelsPerNotch /
                             120.0));
        dy = int(std::lround(-double(angleDelta.y()) * kWheelPixelsPerNotch /
                             120.0));
      }
    }
    dx = qBound(-kMaxWheelDelta, dx, kMaxWheelDelta);
    dy = qBound(-kMaxWheelDelta, dy, kMaxWheelDelta);
    if (dx == 0 && dy == 0) {
      e->accept();
      return;
    }
    if (onWheel)
      onWheel(px, py, dx, dy);
    e->accept();
  }

  void keyPressEvent(QKeyEvent *e) override {
    if (!hasFocus()) {
      QWidget::keyPressEvent(e);
      return;
    }
    const Qt::KeyboardModifiers mods = e->modifiers();
    if (mods & ~(Qt::ShiftModifier | Qt::KeypadModifier)) {
      QWidget::keyPressEvent(e);
      return;
    }
    const QString key = mapKeyEvent(e);
    if (key.isEmpty()) {
      QWidget::keyPressEvent(e);
      return;
    }
    const bool shift = (mods & Qt::ShiftModifier) != 0;
    if (onKey)
      onKey(key, shift);
    e->accept();
  }

  void resizeEvent(QResizeEvent *e) override {
    gesture_ = Gesture::Idle;
    QWidget::resizeEvent(e);
    if (onResize)
      onResize(width(), height());
  }
};

class EngineTab final : public QWidget {
  QProcess *proc_ = nullptr;
  QTimer *resizeTimer_ = nullptr;
  QTimer *wheelTimer_ = nullptr;
  QLabel *badgeLabel_ = nullptr;
  QLabel *titleLabel_ = nullptr;
  QLabel *urlLabel_ = nullptr;
  QLabel *errorBanner_ = nullptr;
  QPushButton *restartButton_ = nullptr;
  QPushButton *backButton_ = nullptr;
  QPushButton *forwardButton_ = nullptr;
  QPushButton *reloadButton_ = nullptr;
  QPushButton *closeButton_ = nullptr;
  EngineCanvas *canvas_ = nullptr;

  QByteArray stdoutBuf_;
  QString currentUrl_;
  QString currentTitle_;
  QString errorMessage_;
  QUrl initialUrl_;
  bool loadSent_ = false;
  qint64 nextId_ = 0;
  qint64 displayedId_ = 0;
  QQueue<QJsonObject> navigations_;
  QTimer *navigationDeadline_ = nullptr;
  bool navigationTimedOut_ = false;
  bool processActive_ = false;
  bool closing_ = false;
  int lastSentWidth_ = kInitialViewportWidth;
  int lastSentHeight_ = kInitialViewportHeight;
  bool hasPendingWheel_ = false;
  int pendingWheelX_ = 0;
  int pendingWheelY_ = 0;
  int pendingWheelDx_ = 0;
  int pendingWheelDy_ = 0;

  void notifyStateChanged() {
    updateHeader();
    if (onStateChanged)
      onStateChanged();
  }

  void updateHeader() {
    const QString shownTitle =
        currentTitle_.isEmpty() ? "Vela Engine" : currentTitle_;
    titleLabel_->setText(
        titleLabel_->fontMetrics().elidedText(shownTitle, Qt::ElideRight, 260));
    titleLabel_->setToolTip(shownTitle);

    urlLabel_->setText(
        urlLabel_->fontMetrics().elidedText(currentUrl_, Qt::ElideMiddle, 380));
    urlLabel_->setToolTip(currentUrl_);

    const bool canAct = processActive_ && !closing_;
    backButton_->setEnabled(canAct);
    forwardButton_->setEnabled(canAct);
    reloadButton_->setEnabled(canAct);

    errorBanner_->setText(errorMessage_);
    errorBanner_->setVisible(!errorMessage_.isEmpty());
  }

  void showError(const QString &message) {
    errorMessage_ = message.left(1024);
    std::fprintf(stderr, "[vela-engine] %s\n",
                 errorMessage_.toUtf8().constData());
    std::fflush(stderr);
    notifyStateChanged();
  }

  void clearError() {
    if (!errorMessage_.isEmpty()) {
      errorMessage_.clear();
      notifyStateChanged();
    }
  }

  void cancelPageInput() {
    canvas_->beginNavigation();
    clearPendingWheel();
  }

  qint64 expectedId() const {
    return navigations_.isEmpty() ? displayedId_
                                  : navigations_.head().value("nav_id").toInteger();
  }

  void enqueueNavigation(QJsonObject command) {
    if (navigations_.size() >= 8) {
      showError("Too many pending navigation requests");
      return;
    }
    command.insert("nav_id", ++nextId_);
    navigations_.enqueue(command);
    if (navigations_.size() == 1)
      startNavigation();
  }

  void startNavigation() {
    cancelPageInput();
    const auto command = navigations_.head();
    if (command.contains("url"))
      currentUrl_ = command.value("url").toString();
    navigationDeadline_->start();
    loadSent_ = sendCommand(command);
    notifyStateChanged();
  }

  void finishNavigation() {
    navigationDeadline_->stop();
    navigations_.dequeue();
    if (!navigations_.isEmpty())
      startNavigation();
  }

  bool sendCommand(const QJsonObject &cmd) {
    if (!proc_ || proc_->state() != QProcess::Running || closing_)
      return false;
    QByteArray line = QJsonDocument(cmd).toJson(QJsonDocument::Compact);
    line.append('\n');
    const qint64 written = proc_->write(line);
    if (written != line.size()) {
      showError("Vela Engine failed to write command to helper stdin");
      return false;
    }
    return true;
  }

  bool sendInputCommand(const QJsonObject &cmd) {
    if (!navigations_.isEmpty() || !processActive_ || !loadSent_ || closing_ || !proc_ ||
        proc_->state() != QProcess::Running)
      return false;
    if (proc_->bytesToWrite() >= kMaxPendingWriteBytes)
      return false;
    return sendCommand(cmd);
  }

  void clearPendingWheel() {
    hasPendingWheel_ = false;
    pendingWheelX_ = 0;
    pendingWheelY_ = 0;
    pendingWheelDx_ = 0;
    pendingWheelDy_ = 0;
    if (wheelTimer_)
      wheelTimer_->stop();
  }

  void flushPendingWheel() {
    if (!hasPendingWheel_)
      return;
    const int x = pendingWheelX_;
    const int y = pendingWheelY_;
    const int dx = pendingWheelDx_;
    const int dy = pendingWheelDy_;
    hasPendingWheel_ = false;
    pendingWheelDx_ = 0;
    pendingWheelDy_ = 0;
    if (dx == 0 && dy == 0)
      return;
    sendInputCommand(QJsonObject{
        {"cmd", "wheel"}, {"x", x}, {"y", y}, {"dx", dx}, {"dy", dy}});
  }

  void handleWheel(int x, int y, int dx, int dy) {
    if (!navigations_.isEmpty() || !processActive_ || !loadSent_ || closing_)
      return;
    if (wheelTimer_ && !wheelTimer_->isActive() && !hasPendingWheel_) {
      if (sendInputCommand(QJsonObject{
              {"cmd", "wheel"}, {"x", x}, {"y", y}, {"dx", dx}, {"dy", dy}})) {
        wheelTimer_->start(kWheelCoalesceMs);
      }
      return;
    }
    pendingWheelX_ = x;
    pendingWheelY_ = y;
    pendingWheelDx_ =
        qBound(-kMaxWheelDelta, pendingWheelDx_ + dx, kMaxWheelDelta);
    pendingWheelDy_ =
        qBound(-kMaxWheelDelta, pendingWheelDy_ + dy, kMaxWheelDelta);
    hasPendingWheel_ = (pendingWheelDx_ != 0 || pendingWheelDy_ != 0);
    if (wheelTimer_ && !wheelTimer_->isActive() && hasPendingWheel_)
      wheelTimer_->start(kWheelCoalesceMs);
  }

  void sendResizeIfNeeded() {
    if (!loadSent_ || !processActive_ || closing_ || !canvas_)
      return;
    const int w = qBound(kMinViewportDim, canvas_->width(), kMaxViewportDim);
    const int h = qBound(kMinViewportDim, canvas_->height(), kMaxViewportDim);
    if (w == lastSentWidth_ && h == lastSentHeight_)
      return;
    lastSentWidth_ = w;
    lastSentHeight_ = h;
    canvas_->setLogicalViewport(w, h);
    sendCommand(QJsonObject{{"cmd", "resize"}, {"width", w}, {"height", h}});
  }

  void handleStdout() {
    if (!proc_ || closing_)
      return;
    proc_->setReadChannel(QProcess::StandardOutput);
    while (proc_ && proc_->bytesAvailable() > 0 && !closing_) {
      const qsizetype budget = kMaxLineBytes - stdoutBuf_.size() + 1;
      const QByteArray chunk = proc_->read(budget);
      if (chunk.isEmpty())
        break;
      stdoutBuf_.append(chunk);
      qsizetype nl = -1;
      while ((nl = stdoutBuf_.indexOf('\n')) >= 0) {
        QByteArray line = stdoutBuf_.left(nl).trimmed();
        stdoutBuf_.remove(0, nl + 1);
        if (!line.isEmpty())
          handleEventLine(line);
        if (closing_)
          return;
      }
      if (stdoutBuf_.size() > kMaxLineBytes) {
        stdoutBuf_.clear();
        processActive_ = false;
        showError(
            "Vela Engine stdout exceeded buffer limit; terminating helper");
        terminateHelperProcess();
        return;
      }
    }
  }

  void handleStderr() {
    if (!proc_)
      return;
    proc_->setReadChannel(QProcess::StandardError);
    qsizetype emitted = 0;
    bool truncated = false;
    while (proc_->bytesAvailable() > 0) {
      const QByteArray data = proc_->read(kMaxStderrChunk);
      if (data.isEmpty())
        break;
      if (emitted < kMaxStderrChunk) {
        const qsizetype take = qMin(data.size(), kMaxStderrChunk - emitted);
        std::fwrite(data.constData(), 1, size_t(take), stderr);
        emitted += take;
        if (take < data.size())
          truncated = true;
      } else {
        truncated = true;
      }
    }
    proc_->setReadChannel(QProcess::StandardOutput);
    if (truncated)
      std::fprintf(stderr, "\n[vela-engine stderr truncated]\n");
    std::fflush(stderr);
  }

  void handleEventLine(const QByteArray &line) {
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
      std::fprintf(stderr, "[vela-engine] malformed NDJSON event: %s\n",
                   err.errorString().toUtf8().constData());
      std::fflush(stderr);
      return;
    }
    const QJsonObject obj = doc.object();
    const QString ev = obj.value("event").toString();
    if (ev == "state" || ev == "frame" || ev == "history") {
      if (!processActive_ || expectedId() == 0 ||
          obj.value("nav_id").toInteger(-1) != expectedId())
        return;
    }
    if (ev == "history") {
      if (navigations_.isEmpty())
        return;
      const auto cmd = navigations_.head().value("cmd").toString();
      if ((cmd == "back" && obj.value("can_go_back") == QJsonValue(false)) ||
          (cmd == "forward" && obj.value("can_go_forward") == QJsonValue(false))) {
        canvas_->historyUnchanged();
        finishNavigation();
      }
      return;
    }
    if (ev == "state") {
      const QString nextUrl = obj.value("url").toString().left(4096);
      const QString nextTitle = obj.value("title").toString().left(512);
      if (!nextUrl.isEmpty() && nextUrl != currentUrl_) {
        cancelPageInput();
        currentUrl_ = nextUrl;
      }
      currentTitle_ = nextTitle;
      if (processActive_)
        errorMessage_.clear();
      notifyStateChanged();
      return;
    }
    if (ev == "frame") {
      const QByteArray b64 = obj.value("png").toString().toLatin1();
      if (b64.isEmpty() || b64.size() > kMaxBase64Bytes) {
        showError("Vela Engine received invalid or oversized PNG frame");
        return;
      }
      const QByteArray raw = QByteArray::fromBase64(b64);
      QImage img;
      if (raw.isEmpty() || !img.loadFromData(raw, "PNG")) {
        showError("Vela Engine failed to decode PNG frame");
        return;
      }
      const auto pixmap = QPixmap::fromImage(img);
      if (pixmap.isNull())
        return;
      canvas_->setFrame(pixmap);
      if (!navigations_.isEmpty()) {
        displayedId_ = expectedId();
        finishNavigation();
      }
      if (processActive_)
        clearError();
      return;
    }
    if (ev == "error") {
      const QString msg = obj.value("message").toString().left(1024);
      showError(msg.isEmpty() ? "Vela Engine reported an unknown error"
                              : "Vela Engine error: " + msg);
      return;
    }
  }

  void terminateHelperProcess() {
    if (!proc_)
      return;
    QObject::disconnect(proc_, nullptr, this, nullptr);
    if (proc_->state() != QProcess::NotRunning) {
      if (proc_->state() == QProcess::Running) {
        const QByteArray closeCmd = "{\"cmd\":\"close\"}\n";
        proc_->write(closeCmd);
        proc_->closeWriteChannel();
      }
      if (!proc_->waitForFinished(400)) {
        proc_->terminate();
        if (!proc_->waitForFinished(400)) {
          proc_->kill();
          proc_->waitForFinished(400);
        }
      }
    }
    processActive_ = false;
  }

public:
  std::function<void()> onStateChanged;
  std::function<void()> onCloseRequested;

  explicit EngineTab(QWidget *parent = nullptr) : QWidget(parent) {
    setObjectName("velaEngineTab");
    setAccessibleName("Vela Engine tab");
    setProperty("engineTab", true);
    setProperty("ephemeral", true);
    setProperty("id", nextTabId());

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *header = new QWidget(this);
    header->setObjectName("velaEngineHeader");
    header->setStyleSheet(
        "QWidget#velaEngineHeader{background:#15202c;border-bottom:1px solid "
        "#263441}"
        "QLabel#velaEngineBadge{background:#34241c;color:#ffad7c;border:1px "
        "solid #ff985e;border-radius:4px;padding:2px 8px;font:12px 'Martian "
        "Mono'}"
        "QLabel#velaEngineTitle{color:#f2eee7;font:13px 'Adwaita Sans';padding:"
        "0 6px}"
        "QLabel#velaEngineUrl{color:#9eb0c4;font:12px 'Martian Mono';padding:0 "
        "6px}"
        "QPushButton#velaEngineBack,QPushButton#velaEngineForward,QPushButton#"
        "velaEngineReload,QPushButton#velaEngineClose{background:#1d2b3a;color:"
        "#e6eef7;border:1px solid #2f4358;border-radius:4px;padding:3px "
        "9px;min-width:0;min-height:24px;font:12px 'Adwaita Sans'}"
        "QPushButton#velaEngineBack:hover,QPushButton#velaEngineForward:hover,"
        "QPushButton#velaEngineReload:hover,QPushButton#velaEngineClose:hover{"
        "background:#293c50}"
        "QPushButton#velaEngineBack:disabled,QPushButton#velaEngineForward:"
        "disabled,QPushButton#velaEngineReload:disabled{color:#617081;"
        "background:#16202b;border-color:#22303e}");

    auto *hrow = new QHBoxLayout(header);
    hrow->setContentsMargins(8, 5, 8, 5);
    hrow->setSpacing(6);

    badgeLabel_ = new QLabel("Vela Engine", header);
    badgeLabel_->setObjectName("velaEngineBadge");
    badgeLabel_->setAccessibleName("Vela Engine");
    badgeLabel_->setTextFormat(Qt::PlainText);
    hrow->addWidget(badgeLabel_);

    auto makeBtn = [&](const QString &text, const QString &objName,
                       const QString &accName, auto fn) {
      auto *b = new QPushButton(text, header);
      b->setObjectName(objName);
      b->setAccessibleName(accName);
      b->setToolTip(accName);
      b->setAutoDefault(false);
      b->setCursor(Qt::PointingHandCursor);
      hrow->addWidget(b);
      QObject::connect(b, &QPushButton::clicked, this, fn);
      return b;
    };

    backButton_ =
        makeBtn("Back", "velaEngineBack", "Vela Engine Back", [this] { goBack(); });
    forwardButton_ = makeBtn("Forward", "velaEngineForward",
                             "Vela Engine Forward", [this] { goForward(); });
    reloadButton_ = makeBtn("Reload", "velaEngineReload", "Vela Engine Reload",
                            [this] { reload(); });

    titleLabel_ = new QLabel("Vela Engine", header);
    titleLabel_->setObjectName("velaEngineTitle");
    titleLabel_->setAccessibleName("Vela Engine title");
    titleLabel_->setTextFormat(Qt::PlainText);
    hrow->addWidget(titleLabel_);

    urlLabel_ = new QLabel(header);
    urlLabel_->setObjectName("velaEngineUrl");
    urlLabel_->setAccessibleName("Vela Engine URL");
    urlLabel_->setTextFormat(Qt::PlainText);
    hrow->addWidget(urlLabel_, 1);

    closeButton_ = makeBtn("Close", "velaEngineClose", "Vela Engine Close",
                           [this] {
                             if (onCloseRequested)
                               onCloseRequested();
                           });

    root->addWidget(header);

    errorBanner_ = new QLabel(this);
    errorBanner_->setObjectName("velaEngineError");
    errorBanner_->setAccessibleName("Vela Engine error");
    errorBanner_->setTextFormat(Qt::PlainText);
    errorBanner_->setWordWrap(true);
    errorBanner_->setStyleSheet(
        "QLabel#velaEngineError{background:#3b1d1d;color:#ffd5cf;border-bottom:"
        "1px solid #7a3535;padding:8px 12px;font:13px 'Adwaita Sans'}");
    errorBanner_->hide();
    root->addWidget(errorBanner_);
    restartButton_ = new QPushButton("Restart Vela Engine", this);
    restartButton_->setMinimumHeight(44);
    restartButton_->hide();
    root->addWidget(restartButton_);
    QObject::connect(restartButton_, &QPushButton::clicked, this, [this] {
      if (closing_ || !proc_ || proc_->state() != QProcess::NotRunning)
        return;
      QUrl target;
      if (!isLoopbackUrl(currentUrl_, &target)) {
        showError("Cannot restart: the page must have a local URL.");
        return;
      }
      restartButton_->hide();
      clearPendingWheel();
      initialUrl_ = target;
      stdoutBuf_.clear();
      currentTitle_.clear();
      errorMessage_.clear();
      lastSentWidth_ = kInitialViewportWidth;
      lastSentHeight_ = kInitialViewportHeight;
      canvas_->setLogicalViewport(lastSentWidth_, lastSentHeight_);
      notifyStateChanged();
      proc_->start();
    });

    canvas_ = new EngineCanvas(this);
    canvas_->onClick = [this](int x, int y) {
      flushPendingWheel();
      sendInputCommand(QJsonObject{{"cmd", "click"}, {"x", x}, {"y", y}});
    };
    canvas_->onWheel = [this](int x, int y, int dx, int dy) {
      handleWheel(x, y, dx, dy);
    };
    canvas_->onKey = [this](const QString &key, bool shift) {
      flushPendingWheel();
      sendInputCommand(
          QJsonObject{{"cmd", "key"}, {"key", key}, {"shift", shift}});
    };
    canvas_->onResize = [this](int, int) {
      if (loadSent_ && processActive_ && !closing_ && resizeTimer_)
        resizeTimer_->start(80);
    };
    root->addWidget(canvas_, 1);

    // A missing destination frame must never unlock the previous document.
    navigationDeadline_ = new QTimer(this);
    navigationDeadline_->setObjectName("velaNavigationDeadline");
    navigationDeadline_->setSingleShot(true);
    navigationDeadline_->setInterval(30000);
    QObject::connect(navigationDeadline_, &QTimer::timeout, this, [this] {
      if (closing_ || !processActive_ || navigations_.isEmpty())
        return;
      navigationTimedOut_ = true;
      processActive_ = false;
      proc_->kill();
    });

    resizeTimer_ = new QTimer(this);
    resizeTimer_->setSingleShot(true);
    QObject::connect(resizeTimer_, &QTimer::timeout, this,
                     [this] { sendResizeIfNeeded(); });

    wheelTimer_ = new QTimer(this);
    wheelTimer_->setSingleShot(true);
    QObject::connect(wheelTimer_, &QTimer::timeout, this,
                     [this] { flushPendingWheel(); });

    updateHeader();
  }

  ~EngineTab() override { closeEngine(); }

  void startWithBinary(const QString &binRaw, const QUrl &url) {
    initialUrl_ = url;
    currentUrl_ = url.toString(QUrl::FullyEncoded);
    updateHeader();

    const QString bin = binRaw.trimmed();
    const QFileInfo fi(bin);
    if (bin.isEmpty() || !fi.isAbsolute() || !fi.exists() || !fi.isFile() ||
        !fi.isExecutable()) {
      showError(
          bin.isEmpty()
              ? "Vela Engine binary missing: set VELA_ENGINE_BIN to an "
                "absolute executable path"
              : "Vela Engine binary missing or not executable: " + bin);
      return;
    }

    proc_ = new QProcess(this);
    proc_->setProcessChannelMode(QProcess::SeparateChannels);
    proc_->setProgram(bin);
    proc_->setArguments({});

    QObject::connect(proc_, &QProcess::started, this, [this] {
      if (closing_)
        return;
      processActive_ = true;
      navigationTimedOut_ = false;
      navigations_.clear();
      displayedId_ = 0;
      enqueueNavigation({{"cmd", "load"},
                         {"url", initialUrl_.toString(QUrl::FullyEncoded)}});
      if (loadSent_ && resizeTimer_)
        resizeTimer_->start(80);
    });
    QObject::connect(proc_, &QProcess::readyReadStandardOutput, this,
                     [this] { handleStdout(); });
    QObject::connect(proc_, &QProcess::readyReadStandardError, this,
                     [this] { handleStderr(); });
    QObject::connect(proc_, &QProcess::errorOccurred, this,
                     [this](QProcess::ProcessError) {
                       if (closing_)
                         return;
                       processActive_ = false;
                       showError("Vela Engine process error: " +
                                 proc_->errorString());
                     });
    QObject::connect(
        proc_, &QProcess::finished, this,
        [this](int exitCode, QProcess::ExitStatus exitStatus) {
          if (closing_)
            return;
          processActive_ = false;
          loadSent_ = false;
          resizeTimer_->stop();
          clearPendingWheel();
          canvas_->clearFrame();
          restartButton_->show();
          navigationDeadline_->stop();
          if (navigationTimedOut_) {
            showError("Vela Engine navigation timed out. Check the page and helper version.");
            return;
          }
          showError(
              QString("Vela Engine process %1 (code %2)")
                  .arg(exitStatus == QProcess::CrashExit ? "crashed" : "exited")
                  .arg(exitCode));
        });

    proc_->start();
  }

  void navigate(const QString &input) {
    QUrl target;
    if (!isLoopbackUrl(input, &target)) {
      showError("Vela Engine rejected non-loopback or invalid URL: " +
                input.trimmed().left(256));
      return;
    }
    if (!processActive_ || closing_) {
      showError("Vela Engine is not running; cannot navigate");
      return;
    }
    clearError();
    enqueueNavigation({{"cmd", "load"}, {"url", target.toString(QUrl::FullyEncoded)}});
  }

  void goBack() {
    if (processActive_ && loadSent_ && !closing_)
      enqueueNavigation({{"cmd", "back"}});
  }

  void goForward() {
    if (processActive_ && loadSent_ && !closing_)
      enqueueNavigation({{"cmd", "forward"}});
  }

  void reload() {
    if (processActive_ && loadSent_ && !closing_)
      enqueueNavigation({{"cmd", "reload"}});
  }

  void closeEngine() {
    if (closing_)
      return;
    closing_ = true;
    if (resizeTimer_)
      resizeTimer_->stop();
    clearPendingWheel();
    stdoutBuf_.clear();
    terminateHelperProcess();
  }

  bool isRunning() const { return processActive_ && !closing_; }
  QString currentUrl() const { return currentUrl_; }
  QString currentTitle() const { return currentTitle_; }
  QString tabDisplayTitle() const {
    if (currentTitle_.isEmpty())
      return "Vela Engine";
    return ("Vela Engine · " + currentTitle_).left(28);
  }
};

static EngineTab *asEngineTab(QWidget *w) {
  return dynamic_cast<EngineTab *>(w);
}

static bool isEngineTab(QWidget *w) { return asEngineTab(w) != nullptr; }

} // namespace engineTab
