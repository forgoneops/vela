#pragma once
static void refreshRail();
#include <QWebEnginePermission>
namespace daily {
static bool webPage(QUrl u) {
  return u.isValid() && (u.scheme() == "https" || u.scheme() == "http") &&
         !u.host().isEmpty() && u.userInfo().isEmpty();
}
}
#include "origin.hpp"
#include "tab_search.hpp"
namespace daily {
static QString sessionFile() {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
         "/last-session.json";
}
static QTimer *timer = nullptr;
static bool waiting = false;
static QJsonObject previous;
static std::unique_ptr<QLockFile> lock;
static void save(bool clean = false) {
  if (!timer || waiting || profile->isOffTheRecord() || !lock ||
      !lock->isLocked())
    return;
  QJsonArray rows;
  int active = 0;
  if (number("recovery", 1))
    for (int j = 0; j < tabs->count(); ++j) {
      if (engineTab::isEngineTab(tabs->widget(j)))
        continue;
      QUrl u(tabUrl(j));
      if (!webPage(u) || u.toEncoded().size() > 8192)
        continue;
      if (j == tabs->currentIndex())
        active = rows.size();
      rows.append(QJsonObject{
          {"url", u.toString(QUrl::FullyEncoded)},
          {"pinned", tabs->widget(j)->property("pinned").toBool()},
          {"group", tabs->widget(j)->property("group").toString().left(64)}});
    }
  QSaveFile f(sessionFile());
  QByteArray bytes =
      QJsonDocument(
          QJsonObject{{"clean", clean}, {"active", active}, {"pages", rows}})
          .toJson(QJsonDocument::Compact);
  if (!f.open(QIODevice::WriteOnly) ||
      !f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
      f.write(bytes) != bytes.size() || !f.commit())
    win->statusBar()->showMessage("Could not save your session", 4500);
}
static void changed() {
  if (timer && !waiting && !timer->isActive())
    timer->start(350);
}
static void restore() {
  auto pages = previous["pages"].toArray();
  if (pages.isEmpty())
    return;
  if (pages.size() > 12 &&
      QMessageBox::question(win, "Previous session",
                            QString("Open %1 pages now?").arg(pages.size()),
                            QMessageBox::Yes | QMessageBox::No,
                            QMessageBox::No) != QMessageBox::Yes)
    return;
  QPointer<QWidget> chosen, first;
  int index = 0;
  for (auto page : pages) {
    auto obj = page.toObject();
    QUrl u(obj["url"].toString(), QUrl::StrictMode);
    if (!webPage(u) || u.toEncoded().size() > 8192)
      continue;
    int before = tabs->count();
    event(number("lazyRestore", 1) ? 16 : 8, 0, u.toEncoded().constData());
    if (tabs->count() > before) {
      tabs->widget(before)->setProperty("group",
                                        obj["group"].toString().left(64));
      auto pageWidget = tabs->widget(before);
      if (!first)
        first = pageWidget;
      if (index == previous["active"].toInt())
        chosen = pageWidget;
      if (obj["pinned"].toBool())
        setPinned(pageWidget, true);
    }
    ++index;
  }
  if (chosen || first)
    tabs->setCurrentWidget(chosen ? chosen.data() : first.data());
  refreshRail();
  previous = {};
  waiting = false;
  changed();
}
static void setupSession(QVBoxLayout *layout, QAction *reopen, QMenu *privacyMenu) {
  if (profile->isOffTheRecord())
    return;
  siteStorage::install(privacyMenu);
  if(auto menu=qobject_cast<QMenu*>(reopen->parent()))
    if(auto search=win->findChild<QAction*>("searchTabsAction")) menu->insertAction(reopen,search);
  reopen->setEnabled(false);
  QDir().mkpath(QFileInfo(sessionFile()).absolutePath());
  lock = std::make_unique<QLockFile>(sessionFile() + ".lock");
  lock->setStaleLockTime(0);
  if (!lock->tryLock())
    return;
  QFile file(sessionFile());
  if (number("recovery", 1) && file.size() <= 16 * 1024 * 1024 &&
      file.open(QIODevice::ReadOnly))
    previous = QJsonDocument::fromJson(file.readAll()).object();
  timer = new QTimer(win);
  timer->setSingleShot(true);
  QObject::connect(timer, &QTimer::timeout, win, [] { save(); });
  QObject::connect(tabs, &QTabWidget::currentChanged, win, changed);
  QObject::connect(tabs->tabBar(), &QTabBar::tabMoved, win, changed);
  QObject::connect(qApp, &QCoreApplication::aboutToQuit, win, [] {
    timer->stop();
    save(true);
  });
  bool available = !previous["pages"].toArray().isEmpty();
  reopen->setEnabled(available);
  waiting = available && !previous["clean"].toBool();
  auto banner = new QWidget;
  auto row = new QHBoxLayout(banner);
  row->setContentsMargins(12, 4, 12, 4);
  auto note = new QLabel(QString("Vela closed unexpectedly. Restore %1 tabs?")
                             .arg(previous["pages"].toArray().size()));
  note->setWordWrap(true);
  row->addWidget(note, 1);
  auto yes = new FacetButton("Restore tabs");
  auto no = new FacetButton("Dismiss");
  row->addWidget(yes);
  row->addWidget(no);
  layout->insertWidget(0, banner);
  banner->setVisible(waiting);
  auto apply = [=] {
    restore();
    if (!waiting) {
      banner->hide();
      reopen->setEnabled(false);
    }
  };
  QObject::connect(yes, &QPushButton::clicked, win, apply);
  QObject::connect(reopen, &QAction::triggered, win, apply);
  QObject::connect(no, &QPushButton::clicked, win, [=] {
    banner->hide();
    waiting = false;
    changed();
  });
  auto disable = [=] {
    if (!number("recovery", 1)) {
      waiting = false;
      previous = {};
      banner->hide();
      reopen->setEnabled(false);
      save();
    }
  };
  recoverySetting = [disable] {
    disable();
    changed();
  };
  disable();
}
static void exportPdf() {
  QPointer<QWebEngineView> page = view();
  if (!page)
    return;
  auto url = page->url();
  QFileDialog dialog(win, "Save page as PDF");
  dialog.setAcceptMode(QFileDialog::AcceptSave);
  dialog.setNameFilter("PDF documents (*.pdf)");
  dialog.setDefaultSuffix("pdf");
  dialog.selectFile("Page.pdf");
  if (!dialog.exec() || !page || page->url() != url ||
      dialog.selectedFiles().isEmpty())
    return;
  auto path = dialog.selectedFiles().first();
  QPointer<QMainWindow> owner = win;
  page->page()->printToPdf([path, owner](const QByteArray &data) {
    if (!owner)
      return;
    QSaveFile file(path);
    bool ok = data.startsWith("%PDF-") && file.open(QIODevice::WriteOnly) &&
              file.write(data) == data.size() && file.commit();
    owner->statusBar()->showMessage(
        ok ? "PDF saved" : "Could not save this PDF", 4000);
  });
}
static void shortcuts() {
  tabSearch::install();
  auto add = [](QString key, auto fn) {
    auto shortcut = new QShortcut(QKeySequence(key), win);
    QObject::connect(shortcut, &QShortcut::activated, win, fn);
  };
  for (int i = 1; i <= 9; ++i)
    add(QString("Ctrl+%1").arg(i), [i] {
      if (i == 9)
        tabs->setCurrentIndex(tabs->count() - 1);
      else if (i <= tabs->count())
        tabs->setCurrentIndex(i - 1);
    });
  add("Alt+Left", [] {
    if (view())
      view()->back();
    else if (auto eng = currentEngineTab())
      eng->goBack();
  });
  add("Alt+Right", [] {
    if (view())
      view()->forward();
    else if (auto eng = currentEngineTab())
      eng->goForward();
  });
  add("F5", [] {
    if (view())
      view()->reload();
    else if (auto eng = currentEngineTab())
      eng->reload();
  });
  add("Ctrl+Shift+R", [] {
    if (view())
      view()->page()->triggerAction(QWebEnginePage::ReloadAndBypassCache);
  });
  add("F11", [] {
    if (player::leave())
      return;
    if (win->isFullScreen())
      win->showNormal();
    else
      win->showFullScreen();
  });
}
static bool sameOrigin(const QUrl &a, const QUrl &b) {
  return webPage(a) && webPage(b) && a.scheme() == b.scheme() &&
         a.host() == b.host() && a.port(443) == b.port(443) &&
         (a.scheme() == "https" || a.host() == "127.0.0.1" ||
          a.host() == "localhost");
}
static QString permissionName(QWebEnginePermission::PermissionType t) {
  using P = QWebEnginePermission::PermissionType;
  switch (t) {
  case P::Geolocation:
    return "your location";
  case P::MediaAudioCapture:
    return "your microphone";
  case P::MediaVideoCapture:
    return "your camera";
  case P::MediaAudioVideoCapture:
    return "your camera and microphone";
  default:
    return {};
  }
}
static void watch(QWebEngineView *v) {
  QObject::connect(v, &QWebEngineView::urlChanged, v, changed);
  QObject::connect(
      v->page(), &QWebEnginePage::permissionRequested, v,
      [v](QWebEnginePermission request) {
        auto label = permissionName(request.permissionType());
        auto origin = request.origin();
        if (label.isEmpty() || !sameOrigin(origin, v->url()) || v != view() ||
            !v->isVisible() || !win->isActiveWindow() ||
            QApplication::activeModalWidget()) {
          request.deny();
          return;
        }
        auto box = new QMessageBox(win);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setTextFormat(Qt::PlainText);
        box->setWindowTitle("Site permission");
        box->setText(
            QString("Allow %1 to access %2?")
                .arg(origin.toString(QUrl::RemovePath | QUrl::RemoveQuery |
                                     QUrl::RemoveFragment | QUrl::FullyEncoded),
                     label));
        auto allow = box->addButton("Allow once", QMessageBox::AcceptRole);
        auto deny = box->addButton("Block", QMessageBox::RejectRole);
        box->setDefaultButton(deny);
        box->setEscapeButton(deny);
        QObject::connect(v, &QWebEngineView::urlChanged, box, &QDialog::reject);
        QObject::connect(v, &QObject::destroyed, box, &QDialog::reject);
        QObject::connect(tabs, &QTabWidget::currentChanged, box,
                         &QDialog::reject);
        QObject::connect(
            box, &QDialog::finished, box,
            [request, box, allow, page = QPointer<QWebEngineView>(v), origin] {
              if (!request.isValid())
                return;
              if (box->clickedButton() == allow && page && page == view() &&
                  sameOrigin(origin, page->url()))
                request.grant();
              else
                request.deny();
            });
        box->open();
      });
}
using Request = QWebEngineDownloadRequest;
static QDialog *downloads;
static QListWidget *items;
static void setupDownloads() {
  downloads = new QDialog(win);
  downloads->setWindowTitle("Downloads");
  downloads->resize(580, 375);
  auto col = new QVBoxLayout(downloads);
  auto label = new QLabel("Downloads · This session");
  label->setStyleSheet("font:22px Gloock;padding:10px");
  col->addWidget(label);
  items = new QListWidget;
  items->setAccessibleName("Downloads");
  items->setStyleSheet(
      "QListWidget{background:#121c27;border:0}QListWidget::item{padding:9px}"
      "QListWidget::item:selected{background:#243647}");
  col->addWidget(items);
  auto actions = new QHBoxLayout;
  col->addLayout(actions);
  auto pause = new FacetButton("Pause"), cancel = new FacetButton("Cancel"),
       folder = new FacetButton("Show folder"),
       clear = new FacetButton("Clear finished");
  for (auto b : {pause, cancel, folder, clear})
    actions->addWidget(b);
  auto preview = new FacetButton("Preview PDF");
  preview->setToolTip("Read the local file at the saved path, not a verified server copy");
  col->addWidget(preview);
  auto drop = new documents::DropButton;
  col->addWidget(drop);
  QObject::connect(drop, &QPushButton::clicked, downloads, [] { documents::pick(downloads); });
  auto current = []() -> Request * {
    auto row = items->currentItem();
    return row ? row->data(Qt::UserRole).value<QPointer<Request>>().data()
               : nullptr;
  };
  auto sync = [=] {
    auto d = current();
    bool active = d && d->state() == Request::DownloadInProgress;
    pause->setEnabled(active);
    pause->setText(active && d->isPaused() ? "Resume" : "Pause");
    cancel->setEnabled(active);
    folder->setEnabled(d && d->state() == Request::DownloadCompleted);
    preview->setEnabled(d && d->state() == Request::DownloadCompleted &&
                        (d->mimeType() == "application/pdf" ||
                         d->downloadFileName().endsWith(".pdf", Qt::CaseInsensitive)));
  };
  QObject::connect(preview, &QPushButton::clicked, downloads, [=] {
    auto d = current();
    if (d && d->state() == Request::DownloadCompleted) {
      auto stamp = d->property("pdfStamp").toByteArray();
      if (stamp.isEmpty())
        return documents::detail::warn(downloads, "File unavailable. Choose it again with Open PDF.");
      documents::open(downloads, QDir(d->downloadDirectory()).filePath(d->downloadFileName()), stamp);
    }
  });
  sync();
  QObject::connect(items, &QListWidget::currentRowChanged, downloads, sync);
  QObject::connect(pause, &QPushButton::clicked, downloads, [=] {
    if (auto d = current()) {
      if (d->isPaused())
        d->resume();
      else
        d->pause();
    }
  });
  QObject::connect(cancel, &QPushButton::clicked, downloads, [=] {
    if (auto d = current())
      d->cancel();
  });
  QObject::connect(folder, &QPushButton::clicked, downloads, [=] {
    if (auto d = current())
      QDesktopServices::openUrl(QUrl::fromLocalFile(d->downloadDirectory()));
  });
  QObject::connect(clear, &QPushButton::clicked, downloads, [] {
    for (int i = items->count() - 1; i >= 0; --i) {
      auto d = items->item(i)->data(Qt::UserRole).value<QPointer<Request>>();
      if (!d || d->isFinished()) {
        if (d)
          QObject::disconnect(d, nullptr, items, nullptr);
        delete items->takeItem(i);
      }
    }
  });
  QObject::connect(
      profile, &QWebEngineProfile::downloadRequested, win, [=](Request *d) {
        auto path = QFileDialog::getSaveFileName(
            win, "Save as", QFileInfo(d->downloadFileName()).fileName());
        if (path.isEmpty()) {
          d->cancel();
          return;
        }
        d->setDownloadDirectory(QFileInfo(path).absolutePath());
        d->setDownloadFileName(QFileInfo(path).fileName());
        auto row = new QListWidgetItem;
        row->setData(Qt::UserRole, QVariant::fromValue(QPointer<Request>(d)));
        items->insertItem(0, row);
        items->setCurrentItem(row);
        auto update = [=] {
          QString status;
          switch (d->state()) {
          case Request::DownloadCompleted:
            if (!d->property("pdfStamp").isValid())
              d->setProperty("pdfStamp", documents::identity(path));
            status = "Complete";
            break;
          case Request::DownloadCancelled:
            status = "Cancelled";
            break;
          case Request::DownloadInterrupted:
            status = d->interruptReasonString();
            break;
          default:
            status = d->isPaused() ? "Paused" : "Downloading";
          }
          auto bytes = QLocale().formattedDataSize(d->receivedBytes());
          if (d->totalBytes() > 0)
            bytes += " / " + QLocale().formattedDataSize(d->totalBytes());
          row->setText(QFileInfo(path).fileName() + "\n" + status + " · " +
                       bytes);
          sync();
        };
        QObject::connect(d, &Request::receivedBytesChanged, items, update);
        QObject::connect(d, &Request::stateChanged, items, update);
        QObject::connect(d, &Request::isPausedChanged, items, update);
        d->accept();
        update();
        downloads->show();
      });
}
} // namespace daily