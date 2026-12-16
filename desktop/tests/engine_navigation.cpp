// Build with c++ -fPIC engine_navigation.cpp $(pkg-config --cflags --libs Qt6Widgets)
// Run with QT_QPA_PLATFORM=offscreen. The same executable acts as a pipe peer.
#include <QtWidgets>
#include <iostream>

#include "../engine_tab.hpp"

static QByteArray line(const QJsonObject &obj) {
  return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

// Record real tab commands. Only the test controls delivery of helper events.
// A checkpoint drains earlier commands in FIFO order, even for a silent no-op.
static int peer() {
  QStringList commands;
  int id = 0, sequence = 0;
  std::string input;
  while (std::getline(std::cin, input)) {
    auto obj = QJsonDocument::fromJson(QByteArray::fromStdString(input)).object();
    const QString cmd = obj.value("cmd").toString();
    if (cmd == "close")
      return 0;
    if (cmd == "checkpoint") {
      obj = {{"event", "state"}, {"nav_id", id},
             {"title", obj.value("id").toString() + commands.join(',')}};
      commands.clear();
    } else if (!cmd.isEmpty()) {
      if (cmd == "load" || cmd == "reload" || cmd == "back" || cmd == "forward") {
        id = obj.value("nav_id").toInt();
        if (id <= 0 || (sequence && id != sequence + 1))
          return 2;
        sequence = id;
        if (cmd == "back" && id == 12)
          std::cout << line({{"event", "state"}, {"nav_id", id},
                             {"title", "queued-back"}}).constData() << std::flush;
      }
      if (cmd == "click" && obj.value("x").toInt() == 240)
        commands.append("old-click");
      else if (cmd != "resize")
        commands.append(cmd);
      continue;
    }
    std::cout << line(obj).constData() << std::flush;
  }
  return 0;
}

static QJsonObject frame(Qt::GlobalColor color) {
  QImage image(800, 500, QImage::Format_RGB32);
  image.fill(color);
  QBuffer png;
  if (!png.open(QIODevice::WriteOnly) || !image.save(&png, "PNG"))
    qFatal("PNG encoding failed");
  return {{"event", "frame"}, {"png", QString::fromLatin1(png.data().toBase64())}};
}

int main(int argc, char **argv) {
  if (qEnvironmentVariableIsSet("VELA_NAV_TEST_PEER"))
    return peer();
  QApplication app(argc, argv);
  const QString a = "http://127.0.0.1/a", b = "http://127.0.0.1/b";
  engineTab::EngineTab tab;
  auto *canvas = dynamic_cast<engineTab::EngineCanvas *>(
      tab.findChild<QWidget *>("velaEngineCanvas"));
  if (!canvas)
    qFatal("Missing canvas");
  canvas->resize(800, 500);
  qputenv("VELA_NAV_TEST_PEER", "1");
  tab.startWithBinary(app.applicationFilePath(), QUrl(a));
  auto *pipe = tab.findChild<QProcess *>();
  if (!pipe || !pipe->waitForStarted(2000) || !tab.isRunning())
    qFatal("Peer failed to start");

  auto send = [&](const QJsonObject &event) {
    const auto data = line(event);
    if (pipe->write(data) != data.size())
      qFatal("Peer write failed");
  };
  int sequence = 0, failures = 0;
  auto check = [&](const char *name, const QString &expected) {
    const QString id = QString::number(++sequence) + "/";
    send({{"cmd", "checkpoint"}, {"id", id}});
    while (!tab.currentTitle().startsWith(id))
      if (!pipe->waitForReadyRead(2000))
        qFatal("No checkpoint for %s", name);
    const QString actual = tab.currentTitle().mid(id.size());
    const bool ok = actual == expected;
    failures += !ok;
    std::printf("%s %s [%s] expected [%s]\n", ok ? "PASS" : "FAIL", name,
                qPrintable(actual), qPrintable(expected));
  };
  auto mouse = [&](QEvent::Type type, int x = 120) {
    const QPointF pos(x, 80);
    QMouseEvent event(type, pos, pos, Qt::LeftButton,
                      type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                       : Qt::NoButton,
                      Qt::NoModifier);
    QApplication::sendEvent(canvas, &event);
  };
  auto press = [&] { mouse(QEvent::MouseButtonPress); };
  auto release = [&] { mouse(QEvent::MouseButtonRelease); };
  auto tap = [&] { press(); release(); };
  auto tagged = [](QJsonObject event, int id) {
    event.insert("nav_id", id);
    return event;
  };
  // Distinguish a leaked pre-command release from a successful fresh tap.
  auto noOp = [&](bool back, int id) {
    mouse(QEvent::MouseButtonPress, 240);
    if (back)
      tab.goBack();
    else
      tab.goForward();
    mouse(QEvent::MouseButtonRelease, 240);
    tap(); // No helper event or frame since the history command.
    check("pending no-op", back ? "back" : "forward");
    press();
    send({{"event", "history"}, {"nav_id", id},
          {"can_go_back", !back}, {"can_go_forward", back}});
    check("no-op acknowledged", "");
    release();
    tap();
    check("no input until current pixels", "");
    send(tagged(frame(back ? Qt::red : Qt::blue), id));
    check("fresh frame after no-op", "");
    tap();
    check(back ? "back no-op" : "forward no-op",
          "click");
  };
  auto state = [&](const QString &url, int id) {
    send({{"event", "state"}, {"url", url}, {"nav_id", id}});
    while (tab.currentUrl() != url)
      if (!pipe->waitForReadyRead(2000))
        qFatal("Missing history state");
  };

  const auto pageA = frame(Qt::red), pageB = frame(Qt::blue);
  send(tagged(pageA, 1));
  check("initial", "load");
  tap();
  check("initial tap", "click");

  tab.navigate(b); // Sets currentUrl to B synchronously and calls beginNavigation.
  send(tagged(pageA, 1));     // Buffered before load, delivered after it.
  check("buffered A", "load");
  press();
  send({{"event", "state"}, {"url", b}, {"nav_id", 2}});
  send(tagged(pageA, 1));
  send(pageA);
  check("stale and untagged A after B state", "");

  send(tagged(pageB, 2));
  check("destination B", "");
  release();
  check("A press released on B", "");
  tap();
  check("fresh B tap", "click");

  tab.goBack();
  tap(); // Entire tap before the helper announces traversal.
  state(a, 3);
  check("back pending", "back");
  press();
  send(tagged(pageA, 3));
  check("back frame", "");
  release();
  check("back state before frame", "");
  tap();
  check("fresh A tap", "click");

  noOp(true, 4);
  tab.goForward();
  tap();
  state(b, 5);
  send(tagged(pageB, 5));
  check("forward pending", "forward");
  tap();
  check("fresh forward tap", "click");
  noOp(false, 6);

  press();
  tab.reload();
  send({{"event", "state"}, {"url", b}, {"nav_id", 7}});
  send(tagged(pageB, 5));
  check("same URL reload", "reload");
  release();
  tap();
  check("old B cannot unlock reload", "");
  press();
  send(tagged(pageB, 7));
  check("reloaded B", "");
  release();
  tap();
  check("only fresh reload tap", "click");
  tab.navigate(a);
  send({{"event", "state"}, {"url", a}, {"nav_id", 8}});
  send(tagged(pageB, 7));
  send(pageB);
  check("A state without destination frame", "load");
  tap();
  check("stale B cannot unlock A", "");
  send(tagged(pageA, 8));
  check("destination A", "");
  tap();
  check("fresh destination tap", "click");

  tab.reload();
  send({{"cmd", "close"}});
  if (!pipe->waitForFinished(2000))
    qFatal("Peer did not exit");
  for (auto *button : tab.findChildren<QPushButton *>())
    if (button->text() == "Restart Vela Engine")
      button->click();
  if (!pipe->waitForStarted(2000))
    qFatal("Peer did not restart");
  send(tagged(pageA, 9));
  check("old process frame", "load");
  tap();
  check("restart pending", "");
  send(tagged(pageA, 10));
  check("restart frame", "");
  tap();
  check("fresh restart tap", "click");
  press();
  send({{"event", "navigation"}, {"nav_id", 10}});
  send(tagged(pageB, 10));
  check("same URL replacement", "");
  release();
  check("no cross-document release", "");
  tap();
  check("fresh replacement tap", "click");
  tab.reload();
  tab.goBack();
  tap();
  check("only one navigation in flight", "reload");
  send(tagged(pageA, 11));
  // Wait for the peer to receive the second command before checkpointing.
  while (tab.currentTitle() != "queued-back")
    if (!pipe->waitForReadyRead(2000))
      qFatal("Back was not dispatched");
  tap();
  check("blocked until history response", "back");
  send({{"event", "history"}, {"nav_id", 12}, {"can_go_back", false}});
  send(tagged(pageA, 12));
  check("queue drained", "");
  tap();
  check("fresh tap after queue", "click");

  tab.reload();
  check("stalled navigation", "reload");
  auto *deadline = tab.findChild<QTimer *>("velaNavigationDeadline");
  if (!deadline || !deadline->isActive())
    return 2;
  QMetaObject::invokeMethod(deadline, "timeout");
  if (!pipe->waitForFinished(2000) || tab.isRunning())
    return 3;
  return failures ? 1 : 0;
}
