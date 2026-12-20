#pragma once
#include <optional>
#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

namespace resources {
struct Sample {
  quint64 start, ticks;
  qint64 pages, timeNs;
};

static std::optional<Sample> sample(qint64 pid, const QElapsedTimer &clock) {
#ifdef Q_OS_LINUX
  QFile file(QString("/proc/%1/stat").arg(pid));
  if (!file.open(QIODevice::ReadOnly))
    return {};
  const auto data = file.readAll();
  // Field 2 (comm) can contain spaces, newlines and closing parentheses.
  const auto end = data.lastIndexOf(") ");
  if (!data.startsWith(QByteArray::number(pid) + " (") || end < 0)
    return {};
  const auto fields = data.mid(end + 2).split(' '); // Starts at field 3.
  if (fields.size() < 22 || fields[0] == "Z" || fields[0] == "X")
    return {};
  bool userOk, systemOk, startOk, rssOk;
  const auto user = fields[11].toULongLong(&userOk);
  const auto system = fields[12].toULongLong(&systemOk);
  const auto start = fields[19].toULongLong(&startOk);
  const auto rss = fields[21].toLongLong(&rssOk);
  if (userOk && systemOk && startOk && rssOk && rss >= 0)
    return Sample{start, user + system, rss, clock.nsecsElapsed()};
#else
  Q_UNUSED(pid)
  Q_UNUSED(clock)
#endif
  return {};
}

static void open(QWidget *parent) {
  if (!tabs)
    return;
  QDialog dialog(parent);
  dialog.setWindowTitle("Tab resources");
  dialog.resize(QSize(780, 460).boundedTo(dialog.screen()->availableSize()));
  QVBoxLayout layout(&dialog);
  QLabel note("Renderer usage updates every second. CPU 100% means one core. "
              "Tabs sharing a PID show the same process usage. "
              "A dash means no reading yet or unavailable.");
  note.setWordWrap(true);
  layout.addWidget(&note);

  enum Column { Title, Renderer, Memory, Cpu, Count };
  QTableWidget table(0, Count);
  table.setAccessibleName("Tab resources");
  table.setHorizontalHeaderLabels(
      {"Tab", "Renderer PID", "RSS (MiB)", "CPU (%)"});
  table.verticalHeader()->hide();
  table.setSelectionBehavior(QAbstractItemView::SelectRows);
  table.setSelectionMode(QAbstractItemView::SingleSelection);
  table.setEditTriggers(QAbstractItemView::NoEditTriggers);
  table.setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
  table.setWordWrap(false);
  auto header = table.horizontalHeader();
  header->setMinimumSectionSize(80);
  header->setSectionResizeMode(QHeaderView::ResizeToContents);
  header->setSectionResizeMode(Title, QHeaderView::Stretch);
  layout.addWidget(&table, 1);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  auto activate =
      buttons.addButton("Switch to tab", QDialogButtonBox::ActionRole);
  auto freeze = new QPushButton("Freeze tab");
  freeze->setAutoDefault(false);
  layout.addWidget(freeze);
  layout.addWidget(&buttons);
  table.setFocus();
  freeze->setToolTip("Pause a hidden tab without discarding its page. Switch "
                     "to it to resume.");

  QList<QPointer<QWidget>> rows;
  auto selected = [&]() -> QWidget * {
    const auto selection = table.selectionModel()->selectedRows(Title);
    if (selection.isEmpty())
      return nullptr;
    auto page = rows.value(selection.first().row());
    return page && tabs->indexOf(page) >= 0 ? page.data() : nullptr;
  };
  using State = QWebEnginePage::LifecycleState;
  auto eligible = [&]() -> QWebEnginePage * {
    auto v = qobject_cast<QWebEngineView *>(selected());
    if (!v || v == tabs->currentWidget() || v->isVisible())
      return nullptr;
    auto pg = v->page();
    if (pg->isLoading() || pg->isVisible() || pg->recentlyAudible() ||
        pg->lifecycleState() != State::Active ||
        pg->recommendedState() == State::Active)
      return nullptr;
    if (daily::items) {
      for (int i = 0; i < daily::items->count(); ++i) {
        auto request = daily::items->item(i)
                           ->data(Qt::UserRole)
                           .value<QPointer<daily::Request>>();
        if (request && !request->isFinished())
          return nullptr;
      }
    }
    return pg;
  };
  auto updateButton = [&] {
    activate->setEnabled(selected() != nullptr);
    freeze->setEnabled(eligible() != nullptr);
  };
  QObject::connect(freeze, &QPushButton::clicked, &dialog, [&] {
    if (auto page = eligible()) {
      page->setProperty("velaManualFreeze", true);
      page->setLifecycleState(State::Frozen);
      updateButton();
      table.setFocus();
    }
  });
  auto switchTab = [&] {
    if (auto page = selected()) {
      tabs->setCurrentWidget(page);
      dialog.accept();
    }
  };
  QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog,
                   &QDialog::reject);
  QObject::connect(activate, &QPushButton::clicked, &dialog, switchTab);
  QObject::connect(&table, &QTableWidget::cellActivated, &dialog, switchTab);
  QObject::connect(&table, &QTableWidget::itemSelectionChanged, &dialog,
                   updateButton);

#ifdef Q_OS_LINUX
  const long hz = sysconf(_SC_CLK_TCK);
  const long pageSize = sysconf(_SC_PAGESIZE);
#else
  const long hz = -1, pageSize = -1;
#endif
  QElapsedTimer clock;
  clock.start();
  QHash<qint64, Sample> previous;
  auto refresh = [&] {
    QPointer<QWidget> chosen =
        rows.isEmpty() ? tabs->currentWidget() : selected();
    QSignalBlocker block(&table);
    table.setRowCount(tabs->count());
    rows.clear();
    QList<qint64> pids;
    QHash<qint64, int> owners;
    QHash<qint64, Sample> current;
    for (int i = 0; i < tabs->count(); ++i) {
      auto widget = tabs->widget(i);
      rows.append(QPointer<QWidget>(widget));
      auto web = qobject_cast<QWebEngineView *>(widget);
      qint64 pid = 0;
      if (web && !widget->property("pendingUrl").isValid() &&
          !engineTab::isEngineTab(widget) &&
          web->page()->lifecycleState() !=
              QWebEnginePage::LifecycleState::Discarded)
        pid = web->page()->renderProcessPid();
      pids.append(pid);
      if (pid > 0 && ++owners[pid] == 1) {
        if (auto reading = sample(pid, clock))
          current.insert(pid, *reading);
      }
    }

    for (int i = 0; i < rows.size(); ++i) {
      auto put = [&](Column column, const QString &text) {
        auto item = table.item(i, column);
        if (!item) {
          item = new QTableWidgetItem;
          if (column == Memory || column == Cpu)
            item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
          table.setItem(i, column, item);
        }
        if (item->text() != text)
          item->setText(text);
      };
      auto title = tabs->tabText(i).replace("&&", "&");
      put(Title, title.isEmpty() ? QString("Tab %1").arg(i + 1) : title);
      const auto pid = pids[i];
      QString label = "Unavailable", memory = "–", cpu = "–";
      if (rows[i]->property("pendingUrl").isValid())
        label = "Unloaded";
      else if (engineTab::isEngineTab(rows[i]))
        label = "Vela Engine";
      else if (pid > 0) {
        label = QString::number(pid);
        if (owners.value(pid) > 1)
          label += " (shared)";
      }
      const auto now = current.constFind(pid);
      if (now != current.cend()) {
        if (pageSize > 0)
          memory =
              QString::number(double(now->pages) * pageSize / 1048576, 'f', 1);
        // A reused PID starts a fresh interval even if its ticks increased.
        const auto old = previous.constFind(pid);
        if (hz > 0 && old != previous.cend() && old->start == now->start &&
            now->ticks >= old->ticks && now->timeNs > old->timeNs) {
          const double seconds = (now->timeNs - old->timeNs) / 1e9;
          cpu = QString::number(
              100.0 * (now->ticks - old->ticks) / hz / seconds, 'f', 1);
        }
      }
      if (auto web = qobject_cast<QWebEngineView *>(rows[i].data());
          web && web->page()->lifecycleState() == State::Frozen)
        label += " (frozen)";
      put(Renderer, label);
      put(Memory, memory);
      put(Cpu, cpu);
    }
    previous.swap(current);
    const int row = chosen ? tabs->indexOf(chosen) : -1;
    if (row < 0)
      table.clearSelection();
    else if (row != table.currentRow() || !table.item(row, Title)->isSelected())
      table.setCurrentCell(row, Title,
                           QItemSelectionModel::ClearAndSelect |
                               QItemSelectionModel::Rows);
    updateButton();
  };
  QTimer timer;
  QObject::connect(&timer, &QTimer::timeout, &dialog, refresh);
  refresh();
  timer.start(1000);
  dialog.exec();
  timer.stop();
  QObject::disconnect(&table, nullptr, &dialog, nullptr);
}
} // namespace resources
