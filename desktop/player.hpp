#pragma once
#include <QWebEngineFullScreenRequest>
namespace player {
static QPointer<QWebEngineView> owner;
static QList<QPointer<QWidget>> hidden;
static QPointer<QLabel> notice;
static Qt::WindowStates previous;
static bool active = false;
static void conceal(QWidget *w) {
  if (w && !w->isHidden()) {
    hidden.append(w);
    w->hide();
  }
}
static bool leave(bool notify) {
  if (!active)
    return false;
  active = false;
  auto v = owner;
  owner.clear();
  if (v) {
    v->setProperty("videoFullscreen", false);
    syncPhoneWidth(v);
  }
  if (notice) {
    notice->hide();
    notice->deleteLater();
    notice.clear();
  }
  if (notify && v)
    v->page()->triggerAction(QWebEnginePage::ExitFullScreen);
  if (!previous.testFlag(Qt::WindowFullScreen))
    win->setWindowState(previous);
  for (auto widget : hidden)
    if (widget)
      widget->show();
  hidden.clear();
  if (tabs->tabBarAutoHide() && tabs->count() < 2)
    tabs->tabBar()->hide();
  if (v && view() == v)
    v->setFocus();
  return true;
}
static void request(QWebEngineView *v, QWebEngineFullScreenRequest r) {
  if (!r.toggleOn()) {
    r.accept();
    if (v == owner)
      leave(false);
    return;
  }
  if (active || v != view() || !v->isVisible() || !win->isActiveWindow() ||
      QApplication::activeModalWidget() ||
      !daily::sameOrigin(r.origin(), v->url()) ||
      r.origin().port(r.origin().scheme() == "https" ? 443 : 80) !=
          v->url().port(v->url().scheme() == "https" ? 443 : 80)) {
    r.reject();
    return;
  }
  active = true;
  owner = v;
  v->setProperty("videoFullscreen", true);
  syncPhoneWidth(v);
  previous = win->windowState();
  conceal(navBar);
  conceal(marksBar);
  conceal(tabs->tabBar());
  conceal(sidebar);
  conceal(sidePage);
  conceal(win->findChild<QStatusBar *>());
  if (!win->isFullScreen())
    win->showFullScreen();
  r.accept();
  v->setFocus();
  notice = new QLabel(win);
  notice->setTextFormat(Qt::PlainText);
  notice->setAttribute(Qt::WA_TransparentForMouseEvents);
  notice->setStyleSheet(
      "background:#162433;color:#ffffff;padding:10px 16px;border:1px solid "
      "#718398;font:14px 'Adwaita Sans'");
  const auto origin = Protection::origin(v->url());
  notice->setText(
      QString("%1   ·   Press Esc to exit full screen").arg(origin));
  notice->adjustSize();
  notice->move(qMax(0, (win->width() - notice->width()) / 2), 18);
  notice->show();
  notice->raise();
  QTimer::singleShot(3600, notice, &QWidget::hide);
}
static void watch(QWebEngineView *v) {
  v->settings()->setAttribute(QWebEngineSettings::FullScreenSupportEnabled,
                              true);
  QObject::connect(v->page(), &QWebEnginePage::fullScreenRequested, v,
                   [v](QWebEngineFullScreenRequest r) { request(v, r); });
  QObject::connect(v, &QWebEngineView::loadStarted, v, [v] {
    if (v == owner)
      leave();
  });
  QObject::connect(v->page(), &QWebEnginePage::renderProcessTerminated, v, [v] {
    if (v == owner)
      leave(false);
  });
}
class ExitKeys final : public QObject {
public:
  using QObject::QObject;
  bool eventFilter(QObject *, QEvent *ev) override {
    if (active && ev->type() == QEvent::KeyPress && win->isActiveWindow()) {
      auto key = static_cast<QKeyEvent *>(ev);
      if (key->key() == Qt::Key_Escape) {
        leave();
        return true;
      }
    }
    return false;
  }
};
static void setup() {
  qApp->installEventFilter(new ExitKeys(win));
  QObject::connect(tabs, &QTabWidget::currentChanged, win, [] {
    if (active && view() != owner)
      leave();
  });
  QObject::connect(qApp, &QCoreApplication::aboutToQuit, win, [] {
    active = false;
    owner.clear();
    hidden.clear();
  });
}
} // namespace player