#ifdef VELA_UI_TESTS
#include <QtTest/QTest>
#endif
#include <QWebEngineDownloadRequest>
#include <QWebEngineExtensionInfo>
#include <QWebEngineExtensionManager>
#include <QWebEngineHistory>
#include <QWebEngineNewWindowRequest>
#include <QWebEngineProfile>
#include <QWebEngineView>
#include <functional>
#include <QtWidgets>
extern "C" void event(int, int, const char *);
extern "C" void load_fonts();
extern "C" void register_font(const unsigned char *data, size_t n) {
  int id = QFontDatabase::addApplicationFontFromData(
      QByteArray(reinterpret_cast<const char *>(data), n));
  if (id < 0)
    qWarning() << "Font load failed";
  else if (qEnvironmentVariableIsSet("VELA_FONT_QA"))
    qInfo() << QFontDatabase::applicationFontFamilies(id);
}
static QMainWindow *win;
static QTabWidget *tabs;
static QLineEdit *bar;
static QWebEngineProfile *profile;
static bool testMode;
static bool touchMode;
#include "engine_tab.hpp"
static engineTab::EngineTab *currentEngineTab() {
  return tabs ? engineTab::asEngineTab(tabs->currentWidget()) : nullptr;
}
static std::function<void()> syncNavTools;
static void closeTabWidget(QWidget *page);
static QWebEngineView *view() {
  return qobject_cast<QWebEngineView *>(tabs->currentWidget());
}
static int id() {
  return tabs->currentWidget() ? tabs->currentWidget()->property("id").toInt()
                               : 0;
}
static void post(int c, int i, QString s = {}) {
  QTimer::singleShot(0, win, [=] { event(c, i, s.toUtf8()); });
}
static void address() {
  if (view())
    bar->setText(view()->url().toString() == "about:blank"
                     ? QString()
                     : view()->url().toDisplayString());
  else if (auto eng = currentEngineTab())
    bar->setText(eng->currentUrl());
  else
    bar->clear();
}
#include "facets.hpp"

#include "controls.hpp"
#include "preferences.hpp"

#include "home.hpp"
static QString tabUrl(int j) {
  auto v = qobject_cast<QWebEngineView *>(tabs->widget(j));
  return v                 ? v->url().toString()
         : tabs->widget(j) ? tabs->widget(j)->property("pendingUrl").toString()
                           : QString();
}
#include "bookmarks.hpp"
static void setPinned(QWidget *, bool);
static void orderPins();
namespace player {
static bool leave(bool notify = true);
}
#include "documents.hpp"
#include "daily.hpp"
#include "resources.hpp"
#include "extensions.hpp"
#include "findbar.hpp"
#include "history.hpp"
#include "insight.hpp"
#include "library.hpp"
#include "markdown.hpp"
#include "network_privacy.hpp"
// Keep the real page, zoom and profile. Only the space available to the
// embedded web surface changes, so CSS breakpoints see the new viewport.
static void syncPhoneWidth(QWebEngineView *v) {
  const int extra = v->property("phoneWidth").toBool() &&
                            !v->property("videoFullscreen").toBool()
                        ? qMax(0, v->width() - 390)
                        : 0;
  const QMargins margins(extra / 2, 0, extra - extra / 2, 0);
  if (v->contentsMargins() != margins)
    v->setContentsMargins(margins);
}
class BrowserView final : public QWebEngineView {
public:
  using QWebEngineView::QWebEngineView;
  void resizeEvent(QResizeEvent *event) override {
    QWebEngineView::resizeEvent(event);
    syncPhoneWidth(this);
  }
};
#include "player.hpp"
static void tabName(QWidget *page) {
  int j = tabs->indexOf(page);
  if (j < 0)
    return;
  QString prefix = page->property("pinned").toBool() ? "Pinned: " : "";
  if (auto v = qobject_cast<QWebEngineView *>(page)) {
    if (v->page()->isAudioMuted())
      prefix += "Muted: ";
    else if (v->page()->recentlyAudible())
      prefix += "Playing audio: ";
  }
  tabs->tabBar()->setAccessibleTabName(
      j, prefix.isEmpty() ? QString()
                          : prefix + tabs->tabText(j).replace("&&", "&"));
}
static void syncSound(QWebEngineView *v) {
  int j = tabs->indexOf(v);
  if (j < 0)
    return;
  auto strip = tabs->tabBar();
  auto old = strip->tabButton(j, QTabBar::LeftSide);
  bool muted = v->page()->isAudioMuted();
  Tool *button = nullptr;
  if (muted || v->page()->recentlyAudible()) {
    button = new Tool(muted ? "muted" : "speaker", strip);
    button->setFixedSize(22, 22);
    button->setAccessibleName(muted ? "Unmute tab" : "Mute tab");
    button->setToolTip(button->accessibleName());
    QObject::connect(button, &QPushButton::clicked, v, [v] {
      v->page()->setAudioMuted(!v->page()->isAudioMuted());
    });
  }
  strip->setTabButton(j, QTabBar::LeftSide, button);
  if (old)
    old->deleteLater();
  tabName(v);
  refreshRail();
}
static void closeButton(QWidget *page) {
  tabName(page);
  bool pin = page->property("pinned").toBool();
  auto x = new Tool(pin ? "pin" : "close", tabs->tabBar());
  x->setObjectName(pin ? "pin" : "close");
  x->setAccessibleName(pin ? "Unpin tab" : "Close tab");
  x->setToolTip(x->accessibleName());
  x->setFixedSize(20, 20);
  tabs->tabBar()->setTabButton(tabs->indexOf(page), QTabBar::RightSide, x);
  QObject::connect(x, &QPushButton::clicked, page, [page] {
    if (page->property("pinned").toBool()) {
      setPinned(page, false);
      return;
    }
    closeTabWidget(page);
  });
}
static void closeTabWidget(QWidget *page) {
  if (!page)
    return;
  int j = tabs->indexOf(page);
  if (j < 0)
    return;
  if (auto eng = engineTab::asEngineTab(page)) {
    eng->closeEngine();
    tabs->removeTab(j);
    QTimer::singleShot(0, win, refreshRail);
    eng->deleteLater();
    if (tabs->count() == 0)
      post(1, 0);
    return;
  }
  post(2, page->property("id").toInt(), tabUrl(j));
}
static void openEngineTabFromEnv() {
  const QString raw = qEnvironmentVariable("VELA_ENGINE_TAB").trimmed();
  if (raw.isEmpty())
    return;
  QUrl url;
  if (!engineTab::isLoopbackUrl(raw, &url)) {
    qWarning() << "Vela Engine: rejected non-loopback VELA_ENGINE_TAB:" << raw;
    return;
  }
  auto *eng = new engineTab::EngineTab(tabs);
  const int idx = tabs->addTab(eng, sail(), eng->tabDisplayTitle());
  tabs->setTabToolTip(idx, "Vela Engine (ephemeral live tab) · " +
                               url.toDisplayString());
  closeButton(eng);
  eng->onStateChanged = [eng = QPointer<engineTab::EngineTab>(eng)] {
    if (!eng)
      return;
    const int j = tabs->indexOf(eng);
    if (j >= 0) {
      tabs->setTabText(j, eng->tabDisplayTitle().replace("&", "&&"));
      tabs->setTabToolTip(j, "Vela Engine (ephemeral live tab) · " +
                                 eng->currentUrl());
      tabName(eng);
    }
    if (tabs->currentWidget() == eng) {
      address();
      if (syncNavTools)
        syncNavTools();
    }
    refreshRail();
  };
  eng->onCloseRequested = [eng = QPointer<engineTab::EngineTab>(eng)] {
    if (eng)
      closeTabWidget(eng);
  };
  QObject::connect(qApp, &QCoreApplication::aboutToQuit, eng,
                   [eng = QPointer<engineTab::EngineTab>(eng)] {
                     if (eng)
                       eng->closeEngine();
                   });
  tabs->setCurrentWidget(eng);
  eng->startWithBinary(qEnvironmentVariable("VELA_ENGINE_BIN"), url);
  refreshRail();
  if (syncNavTools)
    syncNavTools();
}
static void orderPins() {
  int pos = 0;
  for (int j = 0; j < tabs->count(); ++j)
    if (tabs->widget(j)->property("pinned").toBool()) {
      if (j != pos)
        tabs->tabBar()->moveTab(j, pos);
      ++pos;
    }
}
static void setPinned(QWidget *page, bool on) {
  if (!page || engineTab::isEngineTab(page) ||
      page->property("pinned").toBool() == on)
    return;
  int j = tabs->indexOf(page);
  if (j < 0)
    return;
  page->setProperty("pinned", on);
  auto old = tabs->tabBar()->tabButton(j, QTabBar::RightSide);
  closeButton(page);
  if (old)
    old->deleteLater();
  orderPins();
  daily::changed();
  refreshRail();
  tabs->setProperty("pinRevision",
                    tabs->property("pinRevision").toULongLong() + 1);
}
static void updateIdlePages(bool reset = false) {
  using State = QWebEnginePage::LifecycleState;
  const int seconds = number("sleep", 60);
  for (int j = 0; j < tabs->count(); ++j) {
    auto v = qobject_cast<QWebEngineView *>(tabs->widget(j));
    if (!v)
      continue;
    auto pg = v->page();
    auto idle = pg->findChild<QTimer *>("velaIdle", Qt::FindDirectChildrenOnly);
    if (!idle) {
      idle = new QTimer(pg);
      idle->setObjectName("velaIdle");
      QObject::connect(pg, &QWebEnginePage::lifecycleStateChanged, pg, [pg](State state) {
        if (state != State::Frozen)
          pg->setProperty("velaManualFreeze", false);
      });
      idle->setSingleShot(true);
      idle->setTimerType(Qt::PreciseTimer);
      auto freeze = [v, pg, idle] {
        if (!idle->isActive() && number("sleep", 60) > 0 &&
            tabs->indexOf(v) >= 0 && v != view() && !v->isVisible() &&
            !pg->isLoading() && pg->lifecycleState() == State::Active &&
            pg->recommendedState() != State::Active)
          pg->setLifecycleState(State::Frozen);
      };
      QObject::connect(idle, &QTimer::timeout, pg, freeze);
      QObject::connect(pg, &QWebEnginePage::recommendedStateChanged, pg,
                       freeze);
      QObject::connect(pg, &QWebEnginePage::loadFinished, pg, freeze);
    }
    if (v == view() || seconds <= 0) {
      idle->stop();
      if (pg->lifecycleState() == State::Frozen &&
          (v == view() || !pg->property("velaManualFreeze").toBool()))
        pg->setLifecycleState(State::Active);
    } else if (pg->lifecycleState() == State::Active &&
               (reset || !idle->isActive()))
      idle->start(qBound(1, seconds, 86400) * 1000);
  }
}
extern "C" void action(int c, int i, const char *text) {
  QString s = QString::fromUtf8(text);
  if (c == 15) {
    if (marksBar)
      marksBar->populate(s.split('\n', Qt::SkipEmptyParts), i);
    return;
  }
  if (c == 14) {
    if (!s.isEmpty())
      engines = s.split('\n');
    selected = i;
    auto name = engines.value(i);
    bar->setPlaceholderText(bar->width() < 320 ? "Search or URL" : "Search or enter an address");
    bar->setAccessibleDescription(bar->placeholderText());
    selector->setToolTip("Search engine: " + name + " (Ctrl+Shift+E)");
    selector->setAccessibleDescription(name);
    for (auto line : tabs->findChildren<QLineEdit *>("quick"))
      line->setPlaceholderText("Search " + name + " or enter a URL");
    return;
  }
  if (c == 16) {
    auto placeholder = new QWidget;
    placeholder->setProperty("pendingUrl", s);
    placeholder->setProperty("id", i);
    placeholder->setAccessibleName("Unloaded tab");
    int index = tabs->addTab(placeholder, QUrl(s).host());
    tabs->setTabToolTip(index, "Loads on selection · " + QUrl(s).host());
    closeButton(placeholder);
    return;
  }
  if (c == 1 && s.isEmpty()) {
    auto blank = home(i);
    tabs->setCurrentIndex(tabs->addTab(blank, sail(), "New tab"));
    closeButton(blank);
    if (auto input = blank->findChild<QLineEdit *>("quick"))
      input->setFocus();
    else
      bar->setFocus();
    if (testMode && qEnvironmentVariableIsSet("VELA_SETTINGS_QA"))
      QTimer::singleShot(100, win, [] {
        preferences(
            qBound(0, qEnvironmentVariableIntValue("VELA_SETTINGS_QA"), 3));
      });
    if (testMode)
      QTimer::singleShot(850, win, [blank] {
        bool good = tabs->count() == 1 && tabs->currentWidget() == blank &&
                    blank->findChildren<QPushButton *>("command").size() >= 2 &&
                    view() == nullptr && bar->accessibleName() == "Address bar";
        qInfo() << "Native tab" << good;
        bool saved = win->grab().save("vela-qa.png");
        qApp->exit(good && saved ? 0 : 4);
      });
    return;
  }
  int replace = -1;
  if (c == 3)
    for (int j = 0; j < tabs->count(); j++)
      if (tabs->widget(j)->property("id").toInt() == i &&
          !qobject_cast<QWebEngineView *>(tabs->widget(j)) &&
          !engineTab::isEngineTab(tabs->widget(j)))
        replace = j;
  if (c == 1 || replace >= 0) {
    auto v = new BrowserView(profile, tabs);
    siteZoom::watch(v);
    for (auto action : {QWebEnginePage::Back, QWebEnginePage::Forward})
      QObject::connect(v->pageAction(action), &QAction::changed, v, [v] {
        if (v == view() && syncNavTools)
          syncNavTools();
      });
    v->setProperty("id", i);
    daily::watch(v);
    player::watch(v);
    v->setAccessibleName("Web content");
    QObject::connect(v, &QWebEngineView::iconChanged, v,
                     [v](const QIcon &icon) {
                       auto j = tabs->indexOf(v);
                       if (j >= 0)
                         tabs->setTabIcon(j, icon);
                       if (marksBar && !icon.isNull())
                         for (auto link : marksBar->links)
                           if (QUrl(link->url) == v->url()) {
                             link->siteIcon = icon;
                             link->update();
                           }
                     });
    QObject::connect(v, &QWebEngineView::loadProgress, v, [v](int percent) {
      v->setProperty("progress", percent);
      if (v == view())
        bar->update();
    });
    QObject::connect(v, &QWebEngineView::titleChanged, v, [v](QString t) {
      tabs->setTabText(tabs->indexOf(v), t.left(28).replace("&", "&&"));
      tabName(v);
      refreshRail();
    });
    QObject::connect(v, &QWebEngineView::urlChanged, v, [v] {
      if (v == view())
        address();
    });
    watchStyles(v);
    QObject::connect(v, &QWebEngineView::loadFinished, v, [v, i](bool ok) {
      if (ok)
        post(4, i, v->url().toString());
    });
    QObject::connect(v->page(), &QWebEnginePage::newWindowRequested, v,
                     [](QWebEngineNewWindowRequest &r) {
                       if (r.isUserInitiated())
                         post(8, 0, r.requestedUrl().toString());
                     });
    if (replace >= 0) {
      auto old = tabs->widget(replace);
      bool active = tabs->currentWidget() == old;
      tabs->removeTab(replace);
      v->setProperty("group", old->property("group"));
      v->setProperty("pinned", old->property("pinned"));
      old->deleteLater();
      tabs->insertTab(replace, v, "Loading…");
      if (active)
        tabs->setCurrentWidget(v);
    } else
      tabs->setCurrentIndex(tabs->addTab(v, "Loading…"));
    if (!tabs->tabBar()->tabButton(tabs->indexOf(v), QTabBar::RightSide))
      closeButton(v);
    QObject::connect(v->page(), &QWebEnginePage::audioMutedChanged, v,
                     [v] { syncSound(v); });
    QObject::connect(v->page(), &QWebEnginePage::recentlyAudibleChanged, v,
                     [v] { syncSound(v); });
    v->load(QUrl(s));
    if (view() == v)
      v->setFocus();
    return;
  }
  if (c == 7) {
    QTimer::singleShot(0, win, [s, i] { showHistory(s, i == 1); });
    return;
  }
  if (c == 6 || c == 13) {
    QTimer::singleShot(0, win, [s, c, i] {
      QDialog d(win);
      const bool overflow = c == 6 && i > 0;
      d.setWindowTitle(c == 13    ? "Jump to"
                       : overflow ? "Hidden bookmarks"
                                  : "Library");
      d.resize(qMin(win->width(), 680), 420);
      QVBoxLayout layout(&d);
      QLineEdit query;
      if (overflow)
        query.setAccessibleName("Search hidden bookmarks");
      query.setPlaceholderText(overflow ? "Search hidden bookmarks"
                               : c == 13
                                   ? "Search open tabs, bookmarks and history"
                                   : "Filter by address");
      QListWidget list;
      layout.addWidget(&query);
      QLabel matches;
      if (overflow)
        layout.addWidget(&matches);
      layout.addWidget(&list);
      list.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
      list.setTextElideMode(Qt::ElideMiddle);
      list.setStyleSheet(
          "QListWidget{border:none} "
          "QListWidget::item{padding:10px;border-radius:6px} "
          "QListWidget::item:selected{background:#44352e;color:#ffae84}");
      if (c == 13)
        for (int j = 0; j < tabs->count(); j++) {
          auto v = tabs->widget(j);
          auto item = new QListWidgetItem(
              "TAB    " + tabs->tabText(j) + "    " + tabUrl(j), &list);
          item->setData(Qt::UserRole, v->property("id"));
        }
      for (const auto &url :
           s.split('\n', Qt::SkipEmptyParts).mid(overflow ? i - 1 : 0))
        new QListWidgetItem(url, &list);
      if (!list.count()) {
        win->statusBar()->showMessage("Nothing here yet", 2500);
        return;
      }
      list.setCurrentRow(0);
      matches.setText(QString("%1 more bookmarks").arg(list.count()));
      QObject::connect(&query, &QLineEdit::textChanged, &d, [&](QString t) {
        list.setCurrentRow(-1);
        int found = 0;
        for (int k = 0; k < list.count(); k++) {
          auto a = list.item(k);
          a->setHidden(!a->text().contains(t, Qt::CaseInsensitive));
          if (!a->isHidden())
            ++found;
          if (!a->isHidden() && list.currentRow() < 0)
            list.setCurrentRow(k);
        }
        if (overflow)
          matches.setText(found == 1
                              ? "1 matching bookmark"
                              : QString("%1 matching bookmarks").arg(found));
      });
      QObject::connect(&query, &QLineEdit::returnPressed, &d, &QDialog::accept);
      QObject::connect(&list, &QListWidget::itemActivated, &d,
                       &QDialog::accept);
      query.setFocus();
      if (d.exec() != QDialog::Accepted)
        return;
      auto sel = list.currentItem();
      if (!sel || sel->isHidden())
        return;
      int n = sel->data(Qt::UserRole).toInt();
      if (!n) {
        post(8, 0, sel->text());
        return;
      }
      for (int k = 0; k < tabs->count(); k++)
        if (tabs->widget(k)->property("id").toInt() == n)
          tabs->setCurrentIndex(k);
    });
    return;
  }
  if (c == 9) {
    win->statusBar()->showMessage(s, 2000);
    return;
  }
  for (int j = 0; j < tabs->count(); j++) {
    auto v = qobject_cast<QWebEngineView *>(tabs->widget(j));
    if (tabs->widget(j)->property("id").toInt() != i)
      continue;
    if (c == 2) {
      auto old = tabs->widget(j);
      tabs->removeTab(j);
      QTimer::singleShot(0, win, refreshRail);
      old->deleteLater();
      daily::changed();
    }
    if (c == 3 && v) {
      v->setFocus();
      v->load(QUrl(s));
    }
    return;
  }
}
class TouchBar final : public QObject {
public:
  QList<QPointer<QPushButton>> secondary;
  QVBoxLayout *column = nullptr;
  QHBoxLayout *tools = nullptr;
  using QObject::QObject;
  void reflow() {
    const bool narrow = win->width() < 480;
    if (narrow && tools->indexOf(bar) >= 0) {
      column->insertWidget(column->indexOf(navBar), bar);
      tools->setStretch(3, 1);
      tools->setStretch(4, 1);
    } else if (!narrow && column->indexOf(bar) >= 0) {
      tools->setStretch(3, 0);
      tools->setStretch(4, 0);
      tools->insertWidget(4, bar, 1);
    }
    for (auto &button : secondary)
      if (button)
        button->setVisible(!narrow);
  }
  bool eventFilter(QObject *, QEvent *e) override {
    if (e->type() == QEvent::Resize)
      QTimer::singleShot(0, this, [this] { reflow(); });
    return false;
  }
};
// Optional workaround for blank Chromium tiles during large wheel jumps.
// Limit the distance per event, not the event rate. Never queue a delayed tail.
class ScrollGuard final : public QObject {
public:
  using QObject::QObject;
  bool eventFilter(QObject *target, QEvent *event) override {
    if (event->type() != QEvent::Wheel)
      return false;
    auto *wheel = static_cast<QWheelEvent *>(event);
    if (wheel->modifiers() || wheel->pixelDelta().x() || wheel->angleDelta().x())
      return false;
    const int pixels = qBound(-36, wheel->pixelDelta().y(), 36);
    const int angle = qBound(-360, wheel->angleDelta().y(), 360);
    if (pixels == wheel->pixelDelta().y() && angle == wheel->angleDelta().y())
      return false;
    auto *widget = qobject_cast<QWidget *>(target);
    while (widget && !qobject_cast<QWebEngineView *>(widget))
      widget = widget->parentWidget();
    if (!widget)
      return false;
    QWheelEvent limited(wheel->position(), wheel->globalPosition(), {0, pixels},
                        {0, angle}, wheel->buttons(), wheel->modifiers(),
                        wheel->phase(), wheel->inverted(), wheel->source(),
                        wheel->pointingDevice());
    limited.setTimestamp(wheel->timestamp());
    QCoreApplication::sendEvent(target, &limited);
    event->accept();
    return true;
  }
};

#include <QListWidget>
#include <QScroller>
// A single popup stays within the window, even when two menus cannot fit.
class CompactMenu final : public QListWidget {
  QMenu *root;
  QAction *category = nullptr;
  QList<QAction *> entries;
  void back() {
    if (!category) {
      close();
      return;
    }
    auto previous = category;
    populate(root);
    const int row = entries.indexOf(previous);
    if (row >= 0)
      setCurrentRow(row);
  }
  void activate(QListWidgetItem *row) {
    auto action = entries.value(this->row(row));
    if (!action)
      back();
    else if (action->isEnabled() && action->menu())
      populate(action->menu());
    else if (action->isEnabled()) {
      close();
      QTimer::singleShot(0, action, &QAction::trigger);
    }
  }
  void keyPressEvent(QKeyEvent *event) override {
    if (event->modifiers() == Qt::NoModifier) {
      switch (event->key()) {
      case Qt::Key_Escape:
      case Qt::Key_Left:
        back();
        return;
      case Qt::Key_Right:
        if (auto action = entries.value(currentRow()); action && action->menu())
          activate(currentItem());
        return;
      case Qt::Key_Return:
      case Qt::Key_Space:
        if (currentItem())
          activate(currentItem());
        return;
      }
    }
    QListWidget::keyPressEvent(event);
  }
  void populate(QMenu *section) {
    clear();
    entries.clear();
    category = section == root ? nullptr : section->menuAction();
    section->aboutToShow();
    auto append = [&](const QString &title, QAction *action) {
      auto row = new QListWidgetItem(title, this);
      row->setSizeHint(QSize(0, 46));
      entries.append(action);
      if (action) {
        row->setIcon(action->icon());
        if (!action->isEnabled())
          row->setFlags(Qt::NoItemFlags);
      }
    };
    if (section != root)
      append("‹   " + section->title(), nullptr);
    for (auto action : section->actions()) {
      if (action->isSeparator() || !action->isVisible())
        continue;
      QString label = action->text();
      if (action->menu())
        label += "   ›";
      if (action->isChecked())
        label += "   ✓";
      append(label, action);
    }
    setCurrentRow(0);
    scrollToTop();
  }
  explicit CompactMenu(QMenu *menu) : QListWidget(win), root(menu) {
    setWindowFlags(Qt::Popup);
    setAttribute(Qt::WA_DeleteOnClose);
    setAccessibleName("Browser menu");
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    QScroller::grabGesture(viewport(), QScroller::TouchGesture);
    const auto &palette = tonePalettes[qBound(0, number("tone", 0), 3)];
    setStyleSheet(QString("QListWidget{background:%2;border:1px solid %1;"
                          "padding:5px} QListWidget::item{padding-left:12px;}"
                          "QListWidget::item:selected,QListWidget::item:hover{"
                          "background:%3;color:white}")
                      .arg(win->property("ink").toString(), palette.menu, palette.menuHover));
    populate(root);
    connect(this, &QListWidget::itemClicked, this, &CompactMenu::activate);
  }
public:
  static void open(QMenu *menu) {
    auto panel = new CompactMenu(menu);
    panel->resize(qMin(318, win->width() - 12), qMin(472, win->height() - 16));
    panel->move(win->mapToGlobal(QPoint(win->width() - panel->width() - 6,
        touchMode ? win->height() - panel->height() - 8 : 8)));
    panel->show();
    panel->setFocus();
  }
};

extern "C" int ui(bool priv, bool smoke) {
  testMode = smoke;
  touchMode = qEnvironmentVariableIntValue("VELA_OMARCHY_A") == 1;
  int argc = 1;
  char name[] = "vela";
  char *argv[] = {name, nullptr};
  QApplication app(argc, argv);
  if (qEnvironmentVariableIntValue("VELA_SCROLL_GUARD") == 1)
    app.installEventFilter(new ScrollGuard(&app));
  app.setApplicationName("Vela");
  load_fonts();
  app.setDesktopFileName("vela");
  app.setWindowIcon(sail());
  if (!privacy::start()) {
    QMessageBox::critical(nullptr, "Network privacy",
                          "Invalid secure DNS settings. Choose another "
                          "provider before browsing.");
    privacy::panel();
    return 1;
  }
  QWebEngineProfile *p =
      priv ? new QWebEngineProfile(&app) : new QWebEngineProfile("Vela", &app);
  profile = p;
  privacy::install(p);
  p->setPersistentPermissionsPolicy(
      QWebEngineProfile::PersistentPermissionsPolicy::AskEveryTime);
  QMainWindow w;
  QTimer pdfErrors;
  QObject::connect(&pdfErrors, &QTimer::timeout, &w, [&w] {
    if (documents::pdf_failed())
      w.statusBar()->showMessage("PDF reader stopped unexpectedly", 6000);
  });
  pdfErrors.start(1000);
  win = &w;
  pendingCacheClear();
  w.setWindowIcon(sail());
  w.setWindowTitle(priv ? "Vela · Private browsing" : "Vela");
  w.resize(smoke && qEnvironmentVariableIsSet("VELA_NARROW") ? 420 : 1120, 760);
  auto box = new QWidget;
  box->setObjectName("shell");
  w.setCentralWidget(box);
  auto l = new QVBoxLayout(box);
  l->setContentsMargins(0, 0, 0, 0);
  l->setSpacing(0);
  mainPane = new QWidget;
  mainPane->setObjectName("mainPane");
  auto primary = new QVBoxLayout(mainPane);
  primary->setContentsMargins(0, 0, 0, 0);
  primary->setSpacing(0);
  navBar = new QWidget;
  navBar->setObjectName("navBar");
  if (!touchMode)
    primary->addWidget(navBar);
  if (!priv) {
    marksBar = new BookmarksBar;
    primary->addWidget(marksBar);
  }
  auto row = new QHBoxLayout(navBar);
  row->setContentsMargins(6, 7, 6, 7);
  row->setSpacing(1);

  tabs = new Deck;
  primary->addWidget(tabs, 1);
  if (touchMode)
    primary->addWidget(navBar);
  tabs->setTabsClosable(false);
  tabs->setMovable(true);
  tabs->setDocumentMode(true);
  tabs->setElideMode(Qt::ElideRight);
  splitter = new QSplitter(Qt::Horizontal);
  l->addWidget(splitter);
  initLibrary();
  tabs->setAccessibleName("Browser tabs");
  tabs->tabBar()->setAccessibleName("Tab strip");
  class Address final : public Field {
  public:
    void paintEvent(QPaintEvent *e) override {
      Field::paintEvent(e);
      if (!view())
        return;
      int progress = view()->property("progress").toInt();
      if (progress <= 0 || progress >= 100)
        return;
      QPainter p(this);
      p.fillRect(8, height() - 2, (width() - 16) * progress / 100, 2,
                 QColor(win->property("ink").toString()));
    }
  };
  bar = new Address;
  bar->setAccessibleName("Address bar");
  bar->setAccessibleDescription("Enter a web address or search DuckDuckGo");
  bar->setObjectName("address-bar");
  bar->setPlaceholderText("Search DuckDuckGo or enter a web address");
  bar->setClearButtonEnabled(false);
  bar->setMinimumWidth(54);
  w.setStyleSheet(R"css(
 QWidget{background:#161617;color:#deddd8;font:14px 'Schibsted Grotesk'}
 QPushButton{border:none;background:transparent;font-size:18px;min-width:30px;min-height:30px;border-radius:4px}
 QPushButton:hover,QMenu::item:selected{background:#313131;color:white}
 QPushButton:focus{border:1px solid #d88a65}
 QPushButton#command{border:0;border-top:1px solid #353536;border-radius:0;text-align:left}
 QPushButton#command:focus{background:#383432}
 QLineEdit{border:1px solid #39393a;background:#222223;border-radius:5px;padding:7px 12px;selection-background-color:#755443}
 QLineEdit:focus{border-color:#b87b5b}
 QMenu::item{padding:7px 14px}QTabWidget::pane{border:0} QTabBar::tab{min-width:136px;text-align:left;padding:6px 10px;color:#a6a6a3;margin:0px 0px 3px 6px;border-radius:6px}
 QTabBar::tab:selected{background:#2b3038;color:#f2eee7}
 QPushButton#close{min-width:0;min-height:0}
 QFrame#engines{border:1px solid #44413e;background:#161617}
 QPushButton#provider{font:14px 'Schibsted Grotesk';min-width:188px;text-align:left;padding:3px 12px;border-radius:0;border-left:2px solid transparent}
 QPushButton#provider[active="true"]{border-left:2px solid #ff8955;color:#ffad7c;background:#30251f}
 QPushButton#provider:focus{background:#393736}
 QTabBar::tab:!selected:hover{background:#252930}
 QLineEdit#quick{background:transparent;color:#f2f6ff;placeholder-text-color:#e0e8ef;font:15px 'Schibsted Grotesk';border:1px solid transparent;padding:6px 10px;border-radius:0}
 QLineEdit#quick:focus{border-color:transparent}
 QLineEdit#address-bar{border-radius:0;placeholder-text-color:#aab1bb;background:transparent;border:1px solid transparent}
 QLineEdit#address-bar:focus{border-color:transparent}
 QMenu{background:#1b2027;padding:6px;border:1px solid #41464e}QMenu::item{padding:7px 22px 7px 12px;border-radius:5px}QMenu::item:selected{background:#323a45}
 QWidget#mainPane,QWidget#navBar,QWidget#splitNav,QWidget#sidebar,QSplitter{background:#101822}QSplitter::handle{background:#263441}QSplitter::handle:hover{background:#ffad7c} QWidget#shell{background:#101822}QTabWidget,QTabBar{background:transparent}QScrollArea{border:0}
 )css");
  if (touchMode)
    w.setStyleSheet(w.styleSheet() + R"css(
 QWidget#navBar QPushButton{min-width:44px;min-height:44px}
 QTabBar::tab{min-height:44px}
 QMenu::item{padding:12px 20px}
 )css");
  tabs->tabBar()->setDrawBase(false);
  TouchBar *touchBar = nullptr;
  if (touchMode) {
    touchBar = new TouchBar(&w);
    touchBar->column = primary;
    touchBar->tools = row;
    w.installEventFilter(touchBar);
  }
  auto btn = [&](QString t, QString hint, auto fn) {
    auto b = new Tool(t);
    if (touchMode)
      b->setFixedSize(44, 44);
    if (t == "next" || t == "go" || t == "reload")
      b->setProperty("option", hint);
    b->setToolTip(hint);
    b->setAccessibleName(hint);
    row->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, &w, fn);
    return b;
  };
  auto backTool = btn("back", "Back", [] {
    if (view())
      view()->back();
    else if (auto eng = currentEngineTab())
      eng->goBack();
  });
  auto forwardTool = btn("next", "Forward", [] {
    if (view())
      view()->forward();
    else if (auto eng = currentEngineTab())
      eng->goForward();
  });
  if (touchBar)
    touchBar->secondary << forwardTool;
  auto reloadTool = btn("reload", "Reload", [] {
    if (view())
      view()->reload();
    else if (auto eng = currentEngineTab())
      eng->reload();
  });
  selector = new Tool("search", bar);
  if (touchMode)
    selector->setFixedSize(44, 44);
  selector->setAccessibleName("Search engine");
  selector->setToolTip("Search engine    Ctrl+Shift+E");
  QObject::connect(selector, &QPushButton::clicked, &w, selectEngine);
  row->addSpacing(6);
  row->addWidget(bar, 1);
  row->addSpacing(6);
  auto engineKey = new QShortcut(QKeySequence("Ctrl+Shift+E"), &w);
  QObject::connect(engineKey, &QShortcut::activated, &w, selectEngine);
  auto go = new Tool("go", bar);
  if (touchMode)
    go->setFixedSize(44, 44);
  go->setProperty("option", "Go to address");
  go->setAccessibleName("Go to address");
  go->setToolTip("Go to address    Enter");
  QObject::connect(go, &QPushButton::clicked, &w, [] {
    if (auto eng = currentEngineTab())
      eng->navigate(bar->text());
    else
      post(3, id(), bar->text());
  });
  auto inside = new QHBoxLayout(bar);
  inside->setContentsMargins(2, 0, 2, 0);
  inside->addWidget(selector);
  inside->addStretch();
  inside->addWidget(go);
  bar->setTextMargins(touchMode ? 44 : 26, 0, touchMode ? 44 : 26, 0);
  bar->setMinimumHeight(touchMode ? 48 : 36);
  btn("add", "New tab", [] { post(1, 0); });
  auto menu = new QMenu(&w);
  auto mb = btn("menu", "Menu", [menu] {
    player::leave();
    if (touchMode || win->width() < 720) {
      CompactMenu::open(menu);
      return;
    }
    auto anchor = win->findChild<QPushButton *>("menuButton");
    const QSize size = menu->sizeHint();
    menu->popup(anchor->mapToGlobal(
        QPoint(anchor->width() - size.width(), anchor->height() + 4)));
  });
  mb->setObjectName("menuButton");
  auto openMenu = new QAction(&w);
  openMenu->setShortcuts({QKeySequence("Alt+M"), QKeySequence("F10")});
  w.addAction(openMenu);
  QObject::connect(openMenu, &QAction::triggered, mb, &QPushButton::click);
  auto tabMenu = new QMenu("Tabs", menu);
  auto viewMenu = new QMenu("View", menu);
  auto pageMenu = new QMenu("Page tools", menu);
  auto libraryMenu = new QMenu("Library", menu);
  auto privacyMenu = new QMenu("Privacy and security", menu);
  auto themes = new QMenu("Themes", menu);
  setupThemes(themes);
  auto item = [&](QMenu *group, QString t, QString k, auto f) {
    auto a = group->addAction(t);
    a->setShortcut(QKeySequence(k));
    w.addAction(a);
    QObject::connect(a, &QAction::triggered, &w, f);
    return a;
  };
  daily::setupDownloads();
  player::setup();
  daily::shortcuts();
  item(pageMenu, "Save page as Markdown…", "Ctrl+Shift+M", markdown::save);
  item(pageMenu, "Open PDF…", "Ctrl+O", [] { documents::pick(win); });
  item(pageMenu, "Save page as PDF…", "Ctrl+P", daily::exportPdf);
  item(tabMenu, "Duplicate tab", "Ctrl+Shift+K", [] {
    if (currentEngineTab())
      return;
    auto u = tabUrl(tabs->currentIndex());
    if (u.isEmpty())
      post(1, 0);
    else if (daily::webPage(QUrl(u)))
      post(8, 0, u);
  });
  item(tabMenu, "Mute or unmute tab", "Ctrl+M", [] {
    if (auto v = view())
      v->page()->setAudioMuted(!v->page()->isAudioMuted());
  });
  item(tabMenu, "Tab resources", "Shift+Esc", [] { resources::open(win); });
  auto downloadAction = item(menu, "Downloads", "Ctrl+J", [] {
    daily::downloads->show();
    daily::downloads->raise();
    daily::downloads->activateWindow();
  });
  QAction *previousSession = nullptr;
  if (!priv) {
    previousSession = tabMenu->addAction("Restore previous session");
  }
  auto pin = tabMenu->addAction("Pin tab");
  pin->setCheckable(true);
  pin->setShortcut(QKeySequence("Ctrl+Shift+Y"));
  w.addAction(pin);
  QObject::connect(tabMenu, &QMenu::aboutToShow, &w, [pin] {
    auto current = tabs->currentWidget();
    pin->setEnabled(current && !engineTab::isEngineTab(current));
    pin->setChecked(current && current->property("pinned").toBool());
  });
  QObject::connect(pin, &QAction::triggered, &w, [] {
    auto page = tabs->currentWidget();
    if (page)
      setPinned(page, !page->property("pinned").toBool());
  });
  auto barTabs = tabs->tabBar();
  barTabs->setContextMenuPolicy(Qt::CustomContextMenu);
  QObject::connect(
      barTabs, &QWidget::customContextMenuRequested, &w, [barTabs](QPoint pos) {
        auto j = barTabs->tabAt(pos);
        if (j < 0)
          return;
        QPointer<QWidget> page = tabs->widget(j);
        bool on = page->property("pinned").toBool();
        QMenu m(win);
        auto toggle = engineTab::isEngineTab(page.data())
                          ? nullptr
                          : m.addAction(on ? "Unpin tab" : "Pin tab");
        auto web = qobject_cast<QWebEngineView *>(page.data());
        auto sound =
            web ? m.addAction(web->page()->isAudioMuted() ? "Unmute tab"
                                                          : "Mute tab")
                : nullptr;
        auto close = m.addAction("Close tab");
        auto choice = m.exec(barTabs->mapToGlobal(pos));
        if (!page || tabs->indexOf(page) < 0)
          return;
        if (sound && choice == sound)
          web->page()->setAudioMuted(!web->page()->isAudioMuted());
        else if (toggle && choice == toggle)
          setPinned(page, !on);
        else if (choice == close)
          closeTabWidget(page);
      });
  QObject::connect(barTabs, &QTabBar::tabMoved, &w, [] {
    QTimer::singleShot(0, win, [] {
      orderPins();
      refreshRail();
    });
  });
  item(viewMenu, "Vertical tabs", "Ctrl+Alt+V", toggleRail);
  item(tabMenu, "Group current tab…", "Ctrl+Alt+G", groupCurrent);
  item(pageMenu, "Independent reader…", "Ctrl+Alt+R", [] { insight::open(true); });
  if (!priv)
    item(pageMenu, "Share tab with local AI…", "Ctrl+Alt+A",
         [] { insight::open(false); });
  item(viewMenu, "Split view", "Ctrl+Alt+S", toggleSplit);
  auto phoneWidth = item(viewMenu, "Phone width preview", "Ctrl+Alt+M", [](bool on) {
    player::leave();
    if (auto v = view()) {
      v->setProperty("phoneWidth", on);
      syncPhoneWidth(v);
    }
  });
  phoneWidth->setCheckable(true);
  if (!priv)
    item(libraryMenu, "Workspaces…", "Ctrl+Alt+W", manageSpaces);
  auto protection = privacyMenu->addAction("Block ads and trackers");
  protection->setCheckable(true);
  auto cookies = privacyMenu->addAction("Block third-party cookies");
  cookies->setCheckable(true);
  if (!priv)
    item(privacyMenu, "Network privacy…", "Ctrl+Alt+D", privacy::panel);
  item(privacyMenu, "Site protection…", "Ctrl+Alt+I", protectionPanel);
  QAction *privateAction = nullptr;
  auto settingsAction = item(menu, "Settings", "Ctrl+,", [] { preferences(); });
  if (!priv)
    item(libraryMenu, "Import browser data…", "", [] { preferences(3); });
  item(tabMenu, "Jump to…", "Ctrl+K", [] { post(13, 0); });
  item(tabMenu, "Reopen closed tab", "Ctrl+Shift+T", [] { post(10, 0); });
  item(tabMenu, "Next tab", "Ctrl+Tab", [] {
    player::leave();
    if (tabs->count())
      tabs->setCurrentIndex((tabs->currentIndex() + 1) % tabs->count());
  });
  item(tabMenu, "Previous tab", "Ctrl+Shift+Tab", [] {
    if (tabs->count())
      tabs->setCurrentIndex((tabs->currentIndex() + tabs->count() - 1) %
                            tabs->count());
  });
  item(viewMenu, "Zoom in", "Ctrl+=", [] { siteZoom::change(1); });
  auto zoomPlus = new QShortcut(QKeySequence("Ctrl++"), &w);
  QObject::connect(zoomPlus, &QShortcut::activated, &w,
                   [] { siteZoom::change(1); });
  item(viewMenu, "Zoom out", "Ctrl+-", [] { siteZoom::change(-1); });
  item(viewMenu, "Reset zoom", "Ctrl+0", [] { siteZoom::change(0); });
  auto newTabAction = item(menu, "New tab", "Ctrl+T", [] {
    player::leave();
    post(1, 0);
  });
  item(tabMenu, "Close tab", "Ctrl+W", [] {
    player::leave();
    if (auto current = tabs->currentWidget())
      closeTabWidget(current);
  });
  item(pageMenu, "Focus address bar", "Ctrl+L", [] {
    player::leave();
    bar->setFocus();
    bar->selectAll();
  });
  item(pageMenu, "Reload", "Ctrl+R", [] {
    if (view())
      view()->reload();
    else if (auto eng = currentEngineTab())
      eng->reload();
  });
  auto findBar = new FindBar(box);
  l->addWidget(findBar);
  item(pageMenu, "Find in page", "Ctrl+F", [findBar] { findBar->open(); });
  if (!priv) {
#ifdef VELA_KEYRING
    item(privacyMenu, "Passwords…", "Ctrl+Alt+P", [] {
      extern void managePassword(QWidget *, QWebEngineView *);
      managePassword(win, view());
    });
#endif
    item(libraryMenu, "Save workspace", "Ctrl+Shift+S", [] {
      QStringList pages;
      for (int j = 0; j < tabs->count(); j++)
        pages << tabUrl(j);
      post(11, 0, pages.join('\n'));
    });
    item(libraryMenu, "Open saved workspace", "Ctrl+Shift+U", [] { post(12, 0); });
    showMarks = libraryMenu->addAction("Show bookmarks bar");
    showMarks->setCheckable(true);
    showMarks->setShortcuts(
        {QKeySequence("Ctrl+B"), QKeySequence("Ctrl+Shift+B")});
    w.addAction(showMarks);
    QObject::connect(showMarks, &QAction::toggled, &w, [](bool on) {
      prefs["marksBar"] = int(on);
      syncLook(true);
    });
    item(libraryMenu, "Add or remove bookmark", "Ctrl+D", [] {
      if (view())
        post(5, id(), view()->url().toString());
    });
    item(libraryMenu, "Bookmarks", "Ctrl+Shift+O", [] { post(6, 0); });
    item(libraryMenu, "History", "Ctrl+H", [] { post(7, 0); });
    item(privacyMenu, "Clear browsing data…", "Ctrl+Shift+Delete", [] { post(7, 1); });
    privateAction = item(menu, "New private window", "Ctrl+Shift+N", [] {
      QProcess::startDetached(QCoreApplication::applicationFilePath(),
                              {"--private"});
    });
    addons::init(p->extensionManager());
    item(pageMenu, "Manage extensions…", "Ctrl+Shift+X", addons::show);
    item(pageMenu, "Load unpacked extension…", "", addons::session);
    auto extButton = new Tool("extensions");
    extButton->setToolTip("Extensions    Ctrl+Shift+X");
    extButton->setAccessibleName("Extensions");
    if (touchMode)
      extButton->setFixedSize(44, 44);
    if (touchBar)
      touchBar->secondary << extButton;
    row->insertWidget(row->indexOf(mb), extButton);
    QObject::connect(extButton, &QPushButton::clicked, &w, addons::show);
  }
  menu->insertAction(downloadAction, newTabAction);
  if (privateAction)
    menu->insertAction(downloadAction, privateAction);
  menu->insertSeparator(downloadAction);
  if (!priv)
    menu->insertMenu(downloadAction, libraryMenu);
  for (auto *section : {tabMenu, viewMenu, pageMenu, privacyMenu})
    menu->insertMenu(settingsAction, section);
  menu->insertSeparator(settingsAction);
  menu->insertMenu(settingsAction, themes);
  QObject::connect(bar, &QLineEdit::returnPressed, &w, [] {
    if (auto eng = currentEngineTab())
      eng->navigate(bar->text());
    else
      post(3, id(), bar->text());
  });
  QObject::connect(tabs, &QTabWidget::tabCloseRequested, &w,
                   [](int j) { closeTabWidget(tabs->widget(j)); });
  QObject::connect(tabs, &QTabWidget::currentChanged, &w, [] {
    address();
    auto current = tabs->currentWidget();
    if (current && current->property("pendingUrl").isValid()) {
      bar->setText(current->property("pendingUrl").toString());
      QTimer::singleShot(0, current, [current] {
        if (current == tabs->currentWidget() &&
            current->property("pendingUrl").isValid())
          event(3, id(), current->property("pendingUrl").toString().toUtf8());
      });
    }
    updateIdlePages();
  });
  sleepSetting = [] { updateIdlePages(true); };
  setupLook();
  siteZoom::load();
  if (!priv)
    daily::setupSession(l, previousSession, privacyMenu);
  guard = new Protection(p);
  p->setUrlRequestInterceptor(guard);
  guard->enabled = number("filter", 1);
  protection->setChecked(guard->enabled);
  cookies->setChecked(number("cookies", 1));
  auto setCookies = [p](bool on) {
    p->cookieStore()->setCookieFilter(
        [on](const QWebEngineCookieStore::FilterRequest &r) {
          return !on || !r.thirdParty;
        });
  };
  setCookies(cookies->isChecked());
  QObject::connect(protection, &QAction::toggled, &w, [](bool on) {
    guard->enabled = on;
    prefs["filter"] = on;
    syncLook(true);
  });
  QObject::connect(cookies, &QAction::toggled, &w, [setCookies](bool on) {
    setCookies(on);
    prefs["cookies"] = on;
    syncLook(true);
  });
  w.show();
  if (touchBar)
    touchBar->reflow();
  showRail(number("vertical", 0));
  auto updateTools = [=] {
    auto v = view();
    auto eng = currentEngineTab();
    phoneWidth->setEnabled(v != nullptr);
    phoneWidth->setChecked(v && v->property("phoneWidth").toBool());
    backTool->setEnabled((v && v->history()->canGoBack()) ||
                         (eng && eng->isRunning()));
    forwardTool->setEnabled((v && v->history()->canGoForward()) ||
                            (eng && eng->isRunning()));
    reloadTool->setEnabled(v != nullptr || (eng && eng->isRunning()));
  };
  syncNavTools = updateTools;
  QObject::connect(tabs, &QTabWidget::currentChanged, &w, updateTools);
  QObject::connect(&app, &QCoreApplication::aboutToQuit, &w,
                   [] { syncNavTools = {}; });
  QObject::connect(bar, &QLineEdit::textChanged, &w, updateTools);
  post(0, 0);
  QTimer::singleShot(0, &w, [] { openEngineTabFromEnv(); });
  updateTools();
#ifdef VELA_UI_TESTS
#include "tests/browser.hpp"
#include "tests/daily.hpp"
#include "tests/extensions.hpp"
#include "tests/shields.hpp"
#endif
  if (smoke)
    QTimer::singleShot(12000, &w, [] { qApp->exit(3); });
  return app.exec();
}
