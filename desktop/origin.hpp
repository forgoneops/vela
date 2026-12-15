#pragma once
#include <QWebEngineScript>
namespace siteStorage {
static QString origin(QWebEngineView *v) {
  if (!v || v->page()->isLoading() || v->property("pendingUrl").isValid())
    return {};
  QUrl u = v->url();
  if (!daily::webPage(u))
    return {};
  if (u.port() == (u.scheme() == "https" ? 443 : 80))
    u.setPort(-1);
  return QString::fromLatin1(u.toEncoded(QUrl::RemovePath | QUrl::RemoveQuery |
                                         QUrl::RemoveFragment |
                                         QUrl::RemoveUserInfo));
}
} // namespace siteStorage
#include "hostcookies.hpp"
namespace siteStorage {
static void open(const CookieIndex &index) {
  auto v = view();
  const QString site = origin(v);
  if (site.isEmpty()) {
    win->statusBar()->showMessage(
        "Open a website and wait for it to load first.", 4000);
    return;
  }
  QDialog box(win);
  box.setWindowTitle("Clear site storage");
  box.resize(qMin(win->width() - 30, 430), 465);
  QVBoxLayout layout(&box);
  layout.setContentsMargins(20, 18, 20, 18);
  layout.setSpacing(12);
  auto label = [&](QString text) {
    auto l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    layout.addWidget(l);
    return l;
  };
  auto host = label(site);
  host->setStyleSheet("font-weight:600;font-size:16px");
  host->setTextInteractionFlags(Qt::TextSelectableByMouse);
  auto local = new QCheckBox("Local storage");
  auto session = new QCheckBox("Session storage (this tab)");
  auto db = new QCheckBox("IndexedDB");
  auto offline = new QCheckBox("Offline files (Cache Storage)");
  auto workers = new QCheckBox("Service workers");
  offline->setEnabled(false);
  workers->setEnabled(false);
  layout.addWidget(local);
  layout.addWidget(session);
  layout.addWidget(db);
  layout.addWidget(offline);
  layout.addWidget(workers);
  auto note = label("Clearing offline files may prevent offline use. Cookies "
                    "and the HTTP cache stay intact.");
  note->setMinimumHeight(4 * note->fontMetrics().lineSpacing());
  constexpr quint32 storageWorld = 222;
  v->page()->runJavaScript(
      "[isSecureContext && 'caches' in globalThis,isSecureContext && "
      "'serviceWorker' in navigator]",
      storageWorld,
      [guard = QPointer<QDialog>(&box), offline, workers,
       db](const QVariant &result) {
        if (!guard || !db->isEnabled())
          return;
        auto flags = result.toList();
        offline->setEnabled(flags.value(0).toBool());
        workers->setEnabled(flags.value(1).toBool());
      });
  auto manage = new FacetButton("Manage cookies");
  manage->setAutoDefault(false);
  layout.addWidget(manage, 0, Qt::AlignLeft);
  QObject::connect(manage, &QPushButton::clicked, &box, &QDialog::accept);
  auto status = label("This cannot be undone. Sites may recreate data.");
  layout.addStretch();
  auto row = new QHBoxLayout;
  layout.addLayout(row);
  row->addStretch();
  auto cancel = new FacetButton("Cancel");
  cancel->setDefault(true);
  row->addWidget(cancel);
  auto apply = new FacetButton("Clear selected");
  apply->setAutoDefault(false);
  apply->setEnabled(false);
  row->addWidget(apply);
  QObject::connect(cancel, &QPushButton::clicked, &box, &QDialog::reject);
  for (auto c : {local, session, db, offline, workers})
    QObject::connect(c, &QCheckBox::toggled, &box, [=] {
      apply->setEnabled(local->isChecked() || session->isChecked() ||
                        db->isChecked() || offline->isChecked() ||
                        workers->isChecked());
    });
  QObject::connect(v, &QWebEngineView::loadStarted, &box, &QDialog::reject);
  QObject::connect(v, &QObject::destroyed, &box, &QDialog::reject);
  QObject::connect(tabs, &QTabWidget::currentChanged, &box, &QDialog::reject);
  QObject::connect(
      apply, &QPushButton::clicked, &box, [=, guard = QPointer<QDialog>(&box)] {
        if (view() != v || origin(v) != site) {
          guard->reject();
          return;
        }
        manage->hide();
        local->setEnabled(false);
        session->setEnabled(false);
        db->setEnabled(false);
        offline->setEnabled(false);
        workers->setEnabled(false);
        apply->hide();
        cancel->setText("Close");
        cancel->setDefault(false);
        status->setText("Clearing storage…");
        QString js = "(()=>{if(location.origin!==" +
                     QString::fromUtf8(QJsonDocument(QJsonArray{site})
                                           .toJson(QJsonDocument::Compact)) +
                     "[0])return false;try{";
        if (local->isChecked())
          js += "localStorage.clear();";
        if (session->isChecked())
          js += "sessionStorage.clear();";
        // A Promise cannot be returned through runJavaScript. Poll only while
        // this dialog is open, in a dedicated isolated world, never page JS.
        const auto token = QUuid::createUuid().toString(QUuid::Id128);
        if (db->isChecked() || offline->isChecked() || workers->isChecked()) {
          js += "const job=globalThis.velaClear={token:'" + token +
                "',state:'pending'};";
          js += "(async()=>{try{";
          // Unregister first, so future navigations do not refill deleted
          // caches.
          if (workers->isChecked())
            js += R"JS(
            const sw=navigator.serviceWorker;
            const registrations=await sw.getRegistrations();
            await Promise.all(registrations.map(reg=>reg.unregister()));
          )JS";
          if (offline->isChecked())
            js += R"JS(
            const keys=await caches.keys();
            await Promise.all(keys.map(key=>caches.delete(key)));
          )JS";
          if (db->isChecked())
            js += R"JS(
            const names=await indexedDB.databases();
            await Promise.all(names.map(({name})=>new Promise((resolve,reject)=>{
              const req=indexedDB.deleteDatabase(name);
              req.onsuccess=()=>resolve();
              req.onerror=()=>reject();
              req.onblocked=()=>{if(job.state==='pending')job.state='blocked'};
            })));
            if((await indexedDB.databases()).length) throw Error();
          )JS";
          if (offline->isChecked())
            js += "if((await caches.keys()).length)throw Error();";
          if (workers->isChecked())
            js += "if((await sw.getRegistrations()).length)throw Error();";
          js += "job.state='done'}catch{job.state='failed'}})();return "
                "'pending';";
        } else
          js += "return 'done';";
        js += "}catch{return 'failed'}})()";
        auto poll = new QTimer(guard);
        poll->setSingleShot(true);
        auto deadline = new QTimer(guard);
        deadline->setSingleShot(true);
        auto report = [=](const QVariant &result) {
          if (!guard || !guard->isVisible() || !deadline->isActive())
            return;
          auto state = result.toString();
          if (state == "pending" || state == "blocked") {
            if (state == "blocked") {
              status->setText("Waiting for open databases…");
              cancel->setText("Close and continue");
            }
            poll->start(150);
            return;
          }
          deadline->stop();
          status->setText(
              state == "done"
                  ? "Storage cleared"
                  : "Could not confirm all selected data was cleared.");
          if (state == "done" && workers->isChecked())
            note->setText("Service workers unregistered. Reload open tabs to "
                          "stop using them.");
          cancel->setText("Done");
          cancel->setFocus();
        };

        QObject::connect(poll, &QTimer::timeout, guard.data(), [=] {
          if (view() != v || origin(v) != site) {
            guard->reject();
            return;
          }
          v->page()->runJavaScript("globalThis.velaClear?.token==='" + token +
                                       "'?globalThis.velaClear.state:'failed'",
                                   storageWorld, report);
        });
        QObject::connect(deadline, &QTimer::timeout, guard.data(), [=] {
          poll->stop();
          status->setText("Clearing not confirmed. Close tabs using this site. "
                          "Pending deletions may finish later.");
          cancel->setText("Close");
        });
        deadline->start(20000);
        v->page()->runJavaScript(js, storageWorld, report);
      });
  QPointer<QWebEngineView> source = v;
  if (box.exec() == QDialog::Accepted)
    manageCookies(index, source, site);
}
static void install(QMenu *menu) {
  if (!menu)
    return;
  auto action = new QAction("Clear site storage…", menu);
  action->setShortcut(QKeySequence("Ctrl+Alt+Y"));
  win->addAction(action);
  QAction *before = nullptr;
  for (auto a : menu->actions())
    if (a->shortcut() == QKeySequence("Ctrl+Shift+Delete")) {
      before = a;
      break;
    }
  menu->insertAction(before, action);
  auto index = watchCookies(profile);
  QObject::connect(action, &QAction::triggered, win, [index] { open(*index); });
}
} // namespace siteStorage