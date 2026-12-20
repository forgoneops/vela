#pragma once
namespace daily {
static void changed();
}
namespace tabSearch {
struct GroupChange {
  QPointer<QWidget> page;
  QString before, after;
};
static bool canGroup(QWidget *page) {
  return page && tabs->indexOf(page) >= 0 && !engineTab::isEngineTab(page);
}
class SearchField final : public QLineEdit {
public:
  QListWidget *results = nullptr;

protected:
  void keyPressEvent(QKeyEvent *event) override {
    const int key = event->key();
    if ((key == Qt::Key_Up || key == Qt::Key_Down) &&
        event->modifiers() == Qt::NoModifier) {
      int n = results->count();
      if (n)
        results->setCurrentRow(
            (results->currentRow() + (key == Qt::Key_Down ? 1 : -1) + n) % n);
      event->accept();
      return;
    }
    QLineEdit::keyPressEvent(event);
  }
};
static void open() {
  QDialog box(win);
  box.setWindowTitle("Search tabs");
  box.resize(qMin(win->width() - 24, 600), qMin(win->height() - 24, 440));
  QVBoxLayout layout(&box);
  layout.setContentsMargins(16, 16, 16, 16);
  layout.setSpacing(10);
  SearchField input;
  input.setAccessibleName("Search open tabs");
  input.setPlaceholderText("Search by title, address or group");
  input.setClearButtonEnabled(true);
  QLabel count;
  QListWidget list;
  input.results = &list;
  list.setAccessibleName("Matching tabs");
  list.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  list.setTextElideMode(Qt::ElideMiddle);
  list.setUniformItemSizes(true);
  list.setStyleSheet(
      "QListWidget{border:none} "
      "QListWidget::item{padding:8px;border-radius:6px} "
      "QListWidget::item:selected{background:#44352e;color:#ffae84}");
  layout.addWidget(&input);
  layout.addWidget(&count);
  layout.addWidget(&list, 1);
  QHBoxLayout tools;
  QPushButton filter("Filter"), pin("Pin"), mute("Mute");
  QMenu filters;
  filter.setMenu(&filters);
  for (auto button : {&filter, &pin, &mute}) {
    button->setAutoDefault(false);
    tools.addWidget(button);
  }
  layout.addLayout(&tools);
  QHBoxLayout groups;
  QPushButton groupOne("Group…"), groupAll("Group all…"), undo("Undo");
  groupAll.setToolTip("Change the group of all matching browser tabs");
  undo.setToolTip("Undo the last group change in this search");
  undo.setEnabled(false);
  for (auto button : {&groupOne, &groupAll, &undo}) {
    button->setAutoDefault(false);
    groups.addWidget(button);
  }
  layout.addLayout(&groups);
  for (QString name : {"Pinned", "Unloaded", "Grouped", "Ungrouped", "Muted", "Audio"}) {
    auto token = "is:" + name.toLower();
    filters.addAction(name, &box, [&, token] {
      auto terms = input.text().simplified().split(' ', Qt::SkipEmptyParts);
      if (!terms.contains(token, Qt::CaseInsensitive))
        terms << token;
      input.setText(terms.join(' '));
      input.setFocus();
    });
  }
  QList<QPointer<QWidget>> pages;
  auto selected = [&]() -> QWidget * {
    auto page = pages.value(list.currentRow());
    return page && tabs->indexOf(page) >= 0 ? page.data() : nullptr;
  };
  auto buttons = [&] {
    auto page = selected();
    auto web = qobject_cast<QWebEngineView *>(page);
    groupOne.setEnabled(canGroup(page));
    pin.setEnabled(page && !engineTab::isEngineTab(page));
    pin.setText(page && page->property("pinned").toBool() ? "Unpin" : "Pin");
    mute.setEnabled(web != nullptr);
    mute.setText(web && web->page()->isAudioMuted() ? "Unmute" : "Mute");
  };
  auto update = [&] {
    const auto terms = input.text().simplified().split(' ', Qt::SkipEmptyParts);
    QPointer<QWidget> previous = selected();
    list.clear();
    pages.clear();
    for (int i = 0; i < tabs->count(); ++i) {
      auto w = tabs->widget(i);
      auto v = qobject_cast<QWebEngineView *>(w);
      const QUrl u(tabUrl(i));
      const auto address = daily::webPage(u)
                               ? u.toDisplayString(QUrl::RemoveUserInfo)
                               : QString();
      auto title = v ? v->title().simplified() : QString();
      if (title.isEmpty())
        title = tabs->tabText(i).replace("&&", "&").simplified();
      QStringList meta;
      auto group = w->property("group").toString().simplified();
      if (!group.isEmpty())
        meta << group;
      if (i == tabs->currentIndex())
        meta << "Current";
      if (w->property("pinned").toBool())
        meta << "Pinned";
      if (w->property("pendingUrl").isValid())
        meta << "Not loaded";
      if (v && v->page()->isAudioMuted())
        meta << "Muted";
      else if (v && v->page()->recentlyAudible())
        meta << "Playing audio";
      if (!address.isEmpty())
        meta << address;
      auto text = title + "\n" + meta.join("  ·  ");
      if (!std::all_of(terms.cbegin(), terms.cend(), [&](const QString &s) {
            const auto term = s.toLower();
            if (term == "is:pinned") return w->property("pinned").toBool();
            if (term == "is:unloaded") return w->property("pendingUrl").isValid();
            if (term == "is:grouped") return !group.isEmpty();
            if (term == "is:ungrouped") return group.isEmpty();
            if (term == "is:muted") return v && v->page()->isAudioMuted();
            if (term == "is:audio")
              return v && !v->page()->isAudioMuted() && v->page()->recentlyAudible();
            return text.contains(s, Qt::CaseInsensitive);
          }))
        continue;
      pages.append(w);
      new QListWidgetItem(tabs->tabIcon(i), text, &list);
    }
    groupAll.setEnabled(std::any_of(pages.cbegin(), pages.cend(), canGroup));
    int n = list.count();
    if (n)
      list.setCurrentRow(qMax(0, int(pages.indexOf(previous))));
    buttons();
    count.setText(!n       ? "No matching tabs"
                  : n == 1 ? "1 matching tab"
                           : QString("%1 matching tabs").arg(n));
  };
  QObject::connect(&list, &QListWidget::currentRowChanged, &box, buttons);
  QObject::connect(&pin, &QPushButton::clicked, &box, [&] {
    if (auto page = selected())
      setPinned(page, !page->property("pinned").toBool());
    update();
    input.setFocus();
  });
  QObject::connect(&mute, &QPushButton::clicked, &box, [&] {
    if (auto web = qobject_cast<QWebEngineView *>(selected()))
      web->page()->setAudioMuted(!web->page()->isAudioMuted());
    update();
    input.setFocus();
  });
  QList<GroupChange> history;
  auto finishGrouping = [&] {
    undo.setEnabled(!history.isEmpty());
    daily::changed();
    refreshRail();
    update();
    input.setFocus();
  };
  auto assign = [&](bool all) {
    QList<GroupChange> targets;
    for (auto page : pages) {
      if (canGroup(page) && (all || page == selected()))
        targets.append({page, page->property("group").toString(), {}});
    }
    if (targets.isEmpty())
      return;
    const auto initial = targets.first().before;
    const bool mixed = std::any_of(targets.cbegin(), targets.cend(),
        [&](const GroupChange &item) { return item.before != initial; });
    QDialog dialog(&box);
    dialog.setWindowTitle(targets.size() == 1 ? "Group tab" :
                          QString("Group %1 tabs").arg(targets.size()));
    QVBoxLayout form(&dialog);
    QLabel prompt("Group name");
    QLineEdit field;
    field.setAccessibleName(prompt.text());
    if (mixed)
      field.setPlaceholderText("Multiple groups");
    else
      field.setText(initial);
    field.selectAll();
    QDialogButtonBox actions(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto apply = actions.button(QDialogButtonBox::Ok);
    apply->setText("Apply");
    apply->setDefault(true);
    auto remove = actions.addButton("Ungroup", QDialogButtonBox::DestructiveRole);
    remove->setAutoDefault(false);
    remove->setEnabled(mixed || !initial.isEmpty());
    form.addWidget(&prompt);
    form.addWidget(&field);
    form.addWidget(&actions);
    auto validate = [&] {
      const auto name = field.text().trimmed();
      prompt.setText(name.size() > 64 ? "Group name too long (limit: 64)" : "Group name");
      apply->setEnabled(!name.isEmpty() && name.size() <= 64);
    };
    QObject::connect(&field, &QLineEdit::textChanged, &dialog, validate);
    validate();
    QObject::connect(&actions, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(&actions, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
      field.clear();
      dialog.accept();
    });
    const bool accepted = dialog.exec() == QDialog::Accepted;
    input.setFocus();
    if (!accepted)
      return;
    const auto name = field.text().trimmed();
    QList<GroupChange> changed;
    for (auto item : targets) {
      if (!canGroup(item.page) || item.before == name ||
          item.page->property("group").toString() != item.before)
        continue;
      item.after = name;
      item.page->setProperty("group", name);
      changed.append(item);
    }
    if (!changed.isEmpty())
      history = changed;
    finishGrouping();
  };
  QObject::connect(&groupOne, &QPushButton::clicked, &box, [&] { assign(false); });
  QObject::connect(&groupAll, &QPushButton::clicked, &box, [&] { assign(true); });
  QObject::connect(&undo, &QPushButton::clicked, &box, [&] {
    for (const auto &item : history)
      if (canGroup(item.page) && item.page->property("group").toString() == item.after)
        item.page->setProperty("group", item.before);
    history.clear();
    finishGrouping();
  });
  auto choose = [&] {
    if (list.currentItem())
      box.accept();
  };
  QObject::connect(&input, &QLineEdit::textChanged, &box, update);
  QObject::connect(&input, &QLineEdit::returnPressed, &box, choose);
  QObject::connect(&list, &QListWidget::itemClicked, &box, choose);
  QObject::connect(&list, &QListWidget::itemActivated, &box, choose);
  update();
  input.setFocus();
  if (box.exec() != QDialog::Accepted || !list.currentItem())
    return;
  if (auto page = selected()) {
    tabs->setCurrentWidget(page);
    if (view())
      view()->setFocus();
  }
}
static void install() {
  auto a = new QAction("Search tabs…", win);
  a->setObjectName("searchTabsAction");
  a->setShortcut(QKeySequence("Ctrl+Shift+A"));
  win->addAction(a);
  QObject::connect(a, &QAction::triggered, win, open);
}
} // namespace tabSearch
