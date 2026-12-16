// Run with QT_QPA_PLATFORM=offscreen. Send release directly: a compositor
// may otherwise synthesize a move and hide the missing-move regression.
#include <QtWidgets>

#include "../engine_tab.hpp"

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  engineTab::EngineCanvas canvas;
  canvas.resize(400, 250);
  canvas.setFrame(QPixmap(800, 500));
  QList<QPoint> clicks;
  QList<QPoint> deltas;
  QList<QPoint> targets;
  canvas.onWheel = [&](int x, int y, int dx, int dy) {
    targets.append(QPoint(x, y));
    deltas.append(QPoint(dx, dy));
  };
  canvas.onClick = [&](int x, int y) { clicks.append(QPoint(x, y)); };
  auto send = [&](QEvent::Type type, QPointF pos) {
    QMouseEvent e(type, pos, pos,
                  type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                  type == QEvent::MouseButtonRelease ? Qt::NoButton
                                                     : Qt::LeftButton,
                  Qt::NoModifier);
    QApplication::sendEvent(&canvas, &e);
  };
  const QPointF start(120, 80), far(120, 150);
  send(QEvent::MouseButtonPress, start);
  send(QEvent::MouseButtonRelease, far);
  if (!clicks.isEmpty())
    return 1;
  send(QEvent::MouseButtonPress, start);
  send(QEvent::MouseMove, far);
  send(QEvent::MouseButtonRelease, start);
  if (!clicks.isEmpty())
    return 2;
  if (deltas != QList<QPoint>{QPoint(0, -140), QPoint(0, -140), QPoint(0, 140)})
    return 7;
  for (const QPoint &target : targets)
    if (target != QPoint(240, 160))
      return 9;
  send(QEvent::MouseButtonPress, start);
  canvas.clearFrame();
  canvas.setFrame(QPixmap(800, 500));
  send(QEvent::MouseButtonRelease, start);
  if (!clicks.isEmpty())
    return 10;
  send(QEvent::MouseButtonPress, start);
  canvas.beginNavigation();  // URL changed without resizing the viewport.
  canvas.setFrame(QPixmap(800, 500));
  send(QEvent::MouseButtonRelease, start);
  if (!clicks.isEmpty())
    return 11;
  send(QEvent::MouseButtonPress, start);
  send(QEvent::MouseButtonRelease, QPointF(120, -40));
  if (!clicks.isEmpty() || deltas.last() != QPoint(0, 160))
    return 12;
  canvas.beginNavigation();
  send(QEvent::MouseButtonPress, start);
  canvas.setFrame(QPixmap(800, 500));
  send(QEvent::MouseButtonRelease, start);
  if (!clicks.isEmpty())
    return 13;
  for (auto type : {QEvent::UngrabMouse, QEvent::WindowDeactivate, QEvent::Hide,
                    QEvent::TouchCancel, QEvent::FocusOut}) {
    send(QEvent::MouseButtonPress, start);
    QEvent cancel(type);
    QFocusEvent focusOut(QEvent::FocusOut);
    QHideEvent hide;
    if (type == QEvent::FocusOut)
      QApplication::sendEvent(&canvas, &focusOut);
    else if (type == QEvent::Hide)
      QApplication::sendEvent(&canvas, &hide);
    else
      QApplication::sendEvent(&canvas, &cancel);
    send(QEvent::MouseButtonRelease, start);
    if (!clicks.isEmpty())
      return 3;
  }
  send(QEvent::MouseButtonPress, start);
  QWheelEvent wheel(start, start, QPoint(), QPoint(0, 120), Qt::LeftButton,
                    Qt::NoModifier, Qt::NoScrollPhase, false);
  QApplication::sendEvent(&canvas, &wheel);
  send(QEvent::MouseButtonRelease, start);
  if (!clicks.isEmpty())
    return 6;
  send(QEvent::MouseButtonPress, start);
  if (!clicks.isEmpty())
    return 4;
  // The helper may replace a stale frame after the widget resize already ran.
  canvas.setFrame(QPixmap(640, 400));
  send(QEvent::MouseButtonRelease, start);
  if (!clicks.isEmpty())
    return 8;
  canvas.setFrame(QPixmap(800, 500));
  send(QEvent::MouseButtonPress, start);
  canvas.setFrame(QPixmap(800, 500));
  // Small pointer jitter must not retarget a tap to a neighboring link.
  send(QEvent::MouseButtonRelease, start + QPointF(1, 0));
  send(QEvent::MouseButtonRelease, start);
  return clicks == QList<QPoint>{QPoint(240, 160)} ? 0 : 5;
}
