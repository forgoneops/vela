#pragma once
#include <QApplication>
#include <QMouseEvent>
#include <QWheelEvent>
#include <cstdio>

// Included from engine_tab.hpp. Sends Qt mouse events at EngineCanvas.
// No Servo process and no Wayland pointer.
extern "C" int vela_engine_canvas_pointer_test() {
  qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
  int argc = 1;
  char arg0[] = "vela";
  char *argv[] = {arg0, nullptr};
  QApplication app(argc, argv);
  constexpr int kThreshold = 4;
  app.setStartDragDistance(kThreshold);
  if (QApplication::startDragDistance() != kThreshold) {
    std::fprintf(stderr, "engine canvas pointer: drag threshold did not stick\n");
    return 1;
  }

  engineTab::EngineCanvas canvas;
  canvas.setLogicalViewport(engineTab::kInitialViewportWidth,
                            engineTab::kInitialViewportHeight);
  canvas.setFixedSize(engineTab::kInitialViewportWidth,
                      engineTab::kInitialViewportHeight);
  canvas.show();
  canvas.activateWindow();
  app.processEvents();
  if (canvas.width() != engineTab::kInitialViewportWidth ||
      canvas.height() != engineTab::kInitialViewportHeight) {
    std::fprintf(stderr, "engine canvas pointer: viewport is not 1:1 (%d x %d)\n",
                 canvas.width(), canvas.height());
    return 1;
  }

  int clicks = 0;
  int clickX = 0;
  int clickY = 0;
  int wheels = 0;
  int wx[4]{};
  int wy[4]{};
  int wdx[4]{};
  int wdy[4]{};
  canvas.onClick = [&](int x, int y) {
    if (clicks == 0) {
      clickX = x;
      clickY = y;
    }
    ++clicks;
  };
  canvas.onWheel = [&](int x, int y, int dx, int dy) {
    if (wheels < 4) {
      wx[wheels] = x;
      wy[wheels] = y;
      wdx[wheels] = dx;
      wdy[wheels] = dy;
    }
    ++wheels;
  };
  auto fail = [](const char *msg) {
    std::fprintf(stderr, "engine canvas pointer: %s\n", msg);
    return 1;
  };
  auto send = [&](QEvent::Type type, QPointF pos, Qt::MouseButton button,
                  Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, pos, button, buttons, Qt::NoModifier);
    QApplication::sendEvent(&canvas, &event);
  };
  auto press = [&](qreal x, qreal y) {
    send(QEvent::MouseButtonPress, QPointF(x, y), Qt::LeftButton,
         Qt::LeftButton);
  };
  auto move = [&](qreal x, qreal y) {
    send(QEvent::MouseMove, QPointF(x, y), Qt::NoButton, Qt::LeftButton);
  };
  auto release = [&](qreal x, qreal y) {
    send(QEvent::MouseButtonRelease, QPointF(x, y), Qt::LeftButton,
         Qt::NoButton);
  };
  auto reset = [&] {
    clicks = 0;
    wheels = 0;
  };
  auto wheelIs = [&](int index, int x, int y, int dx, int dy, const char *msg) {
    char buf[160];
    if (wheels <= index || wx[index] != x || wy[index] != y ||
        wdx[index] != dx || wdy[index] != dy) {
      std::snprintf(buf, sizeof buf,
                    "%s (wheels=%d sample=%d got %d,%d %+d,%+d)", msg, wheels,
                    index, index < wheels ? wx[index] : -1,
                    index < wheels ? wy[index] : -1,
                    index < wheels ? wdx[index] : 0,
                    index < wheels ? wdy[index] : 0);
      std::fprintf(stderr, "engine canvas pointer: %s\n", buf);
      return false;
    }
    return true;
  };

  canvas.clearFocus();
  press(120, 80);
  if (clicks != 0)
    return fail("left press clicked before release");
  if (QApplication::focusWidget() != &canvas)
    return fail("left press did not move focus to the surface");
  release(120, 80);
  if (clicks != 1 || clickX != 120 || clickY != 80 || wheels != 0)
    return fail("a stationary release should click once at the press point");

  reset();
  press(200, 150);
  move(204, 150);
  release(204, 150);
  if (clicks != 1 || clickX != 200 || clickY != 150 || wheels != 0)
    return fail("movement at the drag threshold should still click at the press");

  reset();
  press(300, 220);
  move(302, 222);
  if (wheels != 0 || clicks != 0)
    return fail("movement inside the drag threshold should not scroll or click");
  move(308, 229);
  if (clicks != 0)
    return fail("crossing the drag threshold should not click");
  if (!wheelIs(0, 308, 229, -6, -7, "crossing sample"))
    return 1;
  move(301, 221);
  if (!wheelIs(1, 301, 221, 7, 8, "later drag sample"))
    return 1;
  release(301, 221);
  if (clicks != 0 || wheels != 2)
    return fail("a drag that returns inside the threshold must not click");

  reset();
  press(10, 10);
  move(10, 30);
  release(10, 30);
  if (clicks != 0 || wheels != 1 ||
      !wheelIs(0, 10, 30, 0, -20, "jump from the press"))
    return fail(
        "a jump from the press should scroll by that movement and not click");

  reset();
  press(50, 40);
  move(52, 41);
  release(53, 42);
  if (clicks != 1 || clickX != 50 || clickY != 40 || wheels != 0)
    return fail("a tap after a drag should click once at the new press point");

  reset();
  send(QEvent::MouseButtonPress, QPointF(60, 70), Qt::RightButton,
       Qt::RightButton);
  send(QEvent::MouseMove, QPointF(60, 90), Qt::NoButton, Qt::RightButton);
  send(QEvent::MouseButtonRelease, QPointF(60, 90), Qt::RightButton,
       Qt::NoButton);
  if (clicks != 0 || wheels != 0)
    return fail("a right-button drag should not click or scroll");

  reset();
  {
    QWheelEvent blocked(QPointF(40, 50), QPointF(40, 50), QPoint(0, -30),
                        QPoint(), Qt::NoButton, Qt::ControlModifier,
                        Qt::NoScrollPhase, false);
    QApplication::sendEvent(&canvas, &blocked);
  }
  if (wheels != 0 || clicks != 0)
    return fail("a modified wheel should not scroll the engine page");
  {
    QWheelEvent plain(QPointF(40, 50), QPointF(40, 50), QPoint(0, -30), QPoint(),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&canvas, &plain);
  }
  if (clicks != 0 || !wheelIs(0, 40, 50, 0, 30, "plain wheel"))
    return fail("a plain wheel should still reach the engine page");
  return 0;
}
