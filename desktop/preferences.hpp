#pragma once
#include <QPixmap>
static void refreshLanding(QWidget *);
#include <QWebEngineSettings>
extern "C" void migration(int, int, const char *, char *, size_t);
static QJsonObject transfer(int op, int flags = 0, const QString &path = {}) {
  char data[2048] = {};
  migration(op, flags, path.toUtf8(), data, sizeof data);
  return QJsonDocument::fromJson(data).object();
}
static QString baseStyle;
static QVariantMap prefs;
static const QStringList tones = {"Ember", "Jade", "Iris", "Ice", "Cyan",
                                  "Coral"};
static const QStringList inks = {"#ff9260", "#72daba", "#c0abfa", "#8ccfff",
                                 "#45e3f5", "#ff5f63"};
struct TonePalette {
  QString name;
  QString surface;
  QString chrome;
  QString input;
  QString border;
  QString handle;
  QString menu;
  QString menuHover;
  QString tabSelected;
  QString tabHover;
  QString buttonHover;
  QString providerActive;
  QString selection;
};
static const TonePalette tonePalettes[] = {
    {"Graphite", "#161617", "#101822", "#222223", "#41464e", "#263441",
     "#1b2027", "#323a45", "#2b3038", "#252930", "#313131", "#30251f",
     "#755443"},
    {"Midnight", "#0c1322", "#08101e", "#142035", "#263b57", "#1a2e47",
     "#0f192b", "#1b314d", "#172a44", "#122136", "#192c46", "#13293d",
     "#1f4d63"},
    {"Black", "#0b0b0c", "#070708", "#151517", "#2f2f34", "#232327", "#111113",
     "#26262b", "#1f1f24", "#16161a", "#232328", "#26181a", "#592a2d"},
    {"Plum", "#191124", "#140d1e", "#231833", "#42315a", "#302246", "#1d132a",
     "#332349", "#2c1f40", "#221733", "#2e2044", "#2c1e3f", "#4d366d"},
};
struct ThemePreset {
  const char *name;
  int tone;
  int accent;
};
static const ThemePreset themePresets[] = {
    {"Miami Afterglow", 0, 0},
    {"Neon Current", 1, 4},
    {"Orchid Night", 3, 2},
    {"Signal Red", 2, 5},
};
static QString prefFile() {
  return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
         "/appearance.ini";
}
static int number(QString key, int fallback) {
  return prefs.value(key, fallback).toInt();
}
#include "zoom.hpp"
static std::function<void()> recoverySetting, sleepSetting;
static void syncMarks();
static void syncLook(bool write = false, bool resetZoom = false) {
  if (write && !profile->isOffTheRecord()) {
    QSettings file(prefFile(), QSettings::IniFormat);
    file.setValue("look", prefs);
    file.sync();
    if (file.status() != QSettings::NoError)
      win->statusBar()->showMessage("Could not save appearance", 5000);
  }
  if (resetZoom)
    siteZoom::refresh();
  syncMarks();
  auto style = baseStyle;
  auto ink = inks.value(number("accent", 0), inks.first());
  for (auto s :
       {"#f18655", "#d88a65", "#b87b5b", "#ff8955", "#ffad7c", "#ffae84"})
    style.replace(s, ink);
  const int tone = number("tone", 0);
  if (tone > 0 && tone < 4) {
    const auto &t = tonePalettes[tone];
    style.replace("QWidget{background:#161617",
                  QString("QWidget{background:%1").arg(t.surface));
    style +=
        QString("\nQWidget#mainPane,QWidget#navBar,QWidget#splitNav,"
                "QWidget#sidebar,QSplitter,QWidget#shell{background:%1}"
                "QSplitter::handle{background:%2}"
                "QLineEdit{border:1px solid %3;background:%4;"
                "selection-background-color:%5}"
                "QLineEdit:focus{border-color:%6}"
                "QFrame#engines{border:1px solid %3;background:%7}")
            .arg(t.chrome, t.handle, t.border, t.input, t.selection, ink,
                 t.surface);
    style +=
        QString("\nQPushButton:hover{background:%1;color:#ffffff}"
                "QPushButton#provider[active=\"true\"]{background:%2}"
                "QPushButton#provider:focus{background:%1}"
                "QTabBar::tab{color:#b6b6be}"
                "QTabBar::tab:selected{background:%3;color:#f5f4f8}"
                "QTabBar::tab:!selected:hover{background:%4}"
                "QMenu{background:%5;border:1px solid %6}"
                "QMenu::item:selected{background:%7;color:#ffffff}")
            .arg(t.buttonHover, t.providerActive, t.tabSelected, t.tabHover,
                 t.menu, t.border, t.menuHover);
  }
  style +=
      QString("\nQMenu::icon:checked{border:1px solid %1;border-radius:4px}"
              "QMenu{border-top:2px solid %1}"
              "QTabBar::tab:selected{border-bottom:2px solid %1}")
          .arg(ink);
  style.replace("14px 'Schibsted Grotesk'",
                QString::number(number("size", 14)) + "px 'Schibsted Grotesk'");
  if (number("face", 0) == 0)
    style.replace("Schibsted Grotesk", "Adwaita Sans");
  int density = number("density", 1);
  if (density != 1)
    style
        .replace("padding:7px 12px",
                 density ? "padding:11px 14px" : "padding:4px 10px")
        .replace("padding:6px 10px",
                 density ? "padding:10px 12px" : "padding:3px 8px");
  win->setProperty("ink", ink);
  win->setStyleSheet(style);
  tabs->tabBar()->update();
  win->update();
  tabs->setTabPosition(number("bottom", 0) ? QTabWidget::South
                                           : QTabWidget::North);
  tabs->tabBar()->setAutoHide(!number("vertical", 0) && number("single", 1));
  if (number("vertical", 0))
    tabs->tabBar()->hide();
  for (auto t : win->findChildren<QPushButton *>())
    if (t->property("option").isValid())
      t->setVisible(number(t->property("option").toString(), 1));
  for (auto art : tabs->findChildren<QWidget *>("coast")) {
    refreshLanding(art);
    art->update();
  }
  profile->settings()->setAttribute(QWebEngineSettings::ForceDarkMode,
                                    number("nightPages", 0));
  profile->settings()->setFontSize(QWebEngineSettings::DefaultFontSize,
                                   number("font", 16));
  for (int j = 0; j < tabs->count(); j++)
    if (auto v = qobject_cast<QWebEngineView *>(tabs->widget(j))) {

      if (number("sleep", 60) == 0 &&
          !v->page()->property("velaManualFreeze").toBool())
        v->page()->setLifecycleState(QWebEnginePage::LifecycleState::Active);
    }
}
static QIcon themeSwatch(const QString &bg, const QString &accent) {
  QPixmap tile(14, 14);
  tile.fill(Qt::transparent);
  QPainter p(&tile);
  p.setRenderHint(QPainter::Antialiasing);
  auto shape = facet(QRectF(1, 1, 12, 12), 3);
  p.save();
  p.setClipPath(shape);
  p.fillRect(tile.rect(), QColor(bg));
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(accent));
  p.drawPolygon(QPolygon{{13, 1}, {13, 13}, {1, 13}});
  p.restore();
  p.setPen(QPen(QColor(255, 255, 255, 76), 1));
  p.setBrush(Qt::NoBrush);
  p.drawPath(shape);
  return QIcon(tile);
}
static void setupThemes(QMenu *themes) {
  if (!themes)
    return;
  QList<QAction *> items;
  for (const auto &preset : themePresets) {
    const auto &pal = tonePalettes[preset.tone];
    const auto &ink = inks.value(preset.accent, inks.first());
    auto *act = themes->addAction(themeSwatch(pal.chrome, ink), preset.name);
    act->setCheckable(true);
    act->setProperty("themeTone", preset.tone);
    act->setProperty("themeAccent", preset.accent);
    items << act;
  }
  auto syncChecked = [items] {
    const int tone = number("tone", 0);
    const int accent = number("accent", 0);
    for (auto *act : items)
      act->setChecked(act->property("themeTone").toInt() == tone &&
                      act->property("themeAccent").toInt() == accent);
  };
  for (auto *act : items) {
    QObject::connect(act, &QAction::triggered, themes, [act, syncChecked] {
      prefs["tone"] = act->property("themeTone").toInt();
      prefs["accent"] = act->property("themeAccent").toInt();
      syncLook(true);
      syncChecked();
    });
  }
  QObject::connect(themes, &QMenu::aboutToShow, themes, syncChecked);
  syncChecked();
}
static void setupLook() {
  baseStyle = win->styleSheet();
  if (!testMode)
    prefs = QSettings(prefFile(), QSettings::IniFormat).value("look").toMap();
  syncLook();
}
class OptionBox final : public QComboBox {
public:
  using QComboBox::QComboBox;
  void wheelEvent(QWheelEvent *e) override { e->ignore(); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    auto box = rect().adjusted(0, 0, -1, -1);
    glass(p, rect(), underMouse(), hasFocus(), false, 7);
    auto icon = currentData(Qt::DecorationRole).value<QIcon>();
    int x = 12;
    if (!icon.isNull()) {
      icon.paint(&p, QRect(x, height() / 2 - 7, 14, 14));
      x += 23;
    }
    p.setPen(QColor("#eae8df"));
    p.drawText(box.adjusted(x, 0, -27, 0), Qt::AlignVCenter | Qt::AlignLeft,
               fontMetrics().elidedText(currentText(), Qt::ElideRight,
                                        width() - x - 28));
    p.setPen(QPen(QColor("#cac6bc"), 1.4));
    int y = height() / 2;
    p.drawPolyline(QPolygon{
        {width() - 21, y - 2}, {width() - 17, y + 2}, {width() - 13, y - 2}});
  }
};
class Toggle final : public QCheckBox {
public:
  Toggle() {
    setFixedSize(44, 30);
    setCursor(Qt::PointingHandCursor);
  }
  bool hitButton(const QPoint &p) const override { return rect().contains(p); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    auto ink = QColor(win->property("ink").toString());
    p.setPen(hasFocus() || underMouse() ? QColor("#e9e7de")
                                        : QColor("#525251"));
    p.setBrush(isChecked() ? ink : QColor("#28282a"));
    p.drawPath(facet(QRectF(2, 5, 39, 19), 5));
    p.fillRect(isChecked() ? 24 : 6, 9, 13, 12,
               isChecked() ? QColor("#19191a") : QColor("#a19f98"));
  }
};
static void preferences(int start = 0) {
  QDialog d(win);
  d.setWindowTitle("Vela Settings");
  d.resize(qMin(win->width(), 840), qMin(win->height(), 656));
  d.setMinimumSize(340, 380);
  auto layout = new QVBoxLayout(&d);
  layout->setContentsMargins(18, 16, 18, 16);
  layout->setSpacing(12);
  auto top = new QHBoxLayout;
  layout->addLayout(top);
  auto heading = new QLabel("Settings");
  heading->setStyleSheet("font:27px 'Gloock';color:#f3efe3");
  top->addWidget(heading);
  top->addStretch();
  auto make = [&](QString label) {
    auto btn = new FacetButton(label);
    btn->setAutoDefault(false);
    btn->setAccessibleName(label);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
  };
  auto done = make("Done");
  done->setObjectName("primary");
  top->addWidget(done);
  QObject::connect(done, &QPushButton::clicked, &d, &QDialog::accept);
  auto nav = new QHBoxLayout;
  layout->addLayout(nav);
  auto stack = new QStackedWidget;
  layout->addWidget(stack, 1);
  auto group = new QButtonGroup(&d);
  int idx = 0;
  auto page = [&](QString label) {
    int index = idx++;
    auto button = make(label);
    button->setMinimumWidth(0);
    button->setObjectName("section");
    button->setProperty("current", false);
    group->addButton(button, index);
    nav->addWidget(button);
    auto scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto body = new QWidget;
    scroll->setWidget(body);
    stack->addWidget(scroll);
    auto col = new QVBoxLayout(body);
    col->setContentsMargins(2, 8, 8, 8);
    col->setSpacing(5);
    QObject::connect(button, &QPushButton::clicked, &d, [=] {
      stack->setCurrentIndex(index);
      for (auto b : group->buttons()) {
        b->setProperty("current", b == button);
        b->style()->unpolish(b);
        b->style()->polish(b);
        b->update();
      }
    });
    return col;
  };
  auto appearance = page("Appearance"), toolbar = page("Toolbar"),
       browser = page("Browsing"), import = page("Import");
  nav->addStretch();
  auto note = [](QVBoxLayout *col, QString text) {
    auto l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    l->setStyleSheet("color:#bbb9b2;font:13px 'Adwaita Sans';padding:4px 0");
    col->addWidget(l);
    return l;
  };
  auto line = [&](QVBoxLayout *col, QString label, QWidget *control) {
    auto row = new QWidget;
    auto box = new QHBoxLayout(row);
    box->setContentsMargins(0, 4, 0, 4);
    auto key = new QLabel(label);
    key->setWordWrap(true);
    key->setBuddy(control);
    box->addWidget(key, 1);
    control->setAccessibleName(label);
    box->addWidget(control);
    col->addWidget(row);
  };
  QMap<QString, QComboBox *> values;
  auto choose = [&](QVBoxLayout *col, QString label, QString key,
                    QStringList names, QList<int> ids, int def) {
    auto combo = new OptionBox;
    combo->setMinimumWidth(128);
    combo->setObjectName(key);
    values[key] = combo;
    combo->setProperty("default", def);
    for (int j = 0; j < names.size(); j++)
      combo->addItem(names[j], ids.isEmpty() ? j : ids[j]);
    auto ix = combo->findData(number(key, def));
    if (ix < 0) {
      combo->addItem(QString::number(number(key, def)) +
                         (key == "zoom" ? "%" : " px"),
                     number(key, def));
      ix = combo->count() - 1;
    }
    combo->setCurrentIndex(ix);
    line(col, label, combo);
    QObject::connect(combo, &QComboBox::currentIndexChanged, &d, [=](int) {
      prefs[key] = combo->currentData();
      syncLook(true, key == "zoom");
      if (key == "sleep" && sleepSetting)
        sleepSetting();
    });
    return combo;
  };
  note(appearance, profile->isOffTheRecord()
                       ? "Changes last until this private window closes."
                       : "Changes are saved automatically.");
  choose(appearance, "Background", "tone",
         {"Graphite", "Midnight", "Black", "Plum"}, {}, 0);
  auto colors = choose(appearance, "Accent", "accent", tones, {}, 0);
  for (int j = 0; j < inks.size(); j++) {
    QPixmap tile(14, 14);
    tile.fill(Qt::transparent);
    QPainter p(&tile);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(inks[j]));
    p.drawPolygon(QPolygon{{1, 1}, {10, 1}, {13, 4}, {13, 13}, {1, 13}});
    p.end();
    colors->setItemIcon(j, QIcon(tile));
  }
  choose(appearance, "Interface density", "density",
         {"Compact", "Default", "Spacious"}, {}, 1);
  choose(appearance, "Interface typeface", "face",
         {"Adwaita Sans", "Schibsted Grotesk"}, {}, 0);
  choose(appearance, "Interface text", "size",
         {"12 px", "14 px", "16 px", "18 px"}, {12, 14, 16, 18}, 14);
  QMap<QString, Toggle *> switches;
  auto toggle = [&](QVBoxLayout *col, QString label, QString key, int def) {
    auto t = new Toggle;
    switches[key] = t;
    t->setProperty("default", def);
    t->setChecked(number(key, def));
    line(col, label, t);
    QObject::connect(t, &QCheckBox::toggled, &d, [key](bool checked) {
      prefs[key] = checked ? 1 : 0;
      if (key == "recovery" && recoverySetting)
        recoverySetting();
      syncLook(true);
    });
  };
  note(toolbar, "Tabs");
  choose(toolbar, "Tab strip position", "bottom", {"Top", "Bottom"}, {}, 0);
  if (!profile->isOffTheRecord())
    toggle(toolbar, "Show bookmarks bar", "marksBar", 1);
  toggle(toolbar, "Hide the strip when only one tab is open", "single", 1);
  note(toolbar, "Navigation buttons");
  for (auto key : QStringList{"Forward", "Reload", "Go to address"})
    toggle(toolbar, key, key, 1);
  toolbar->addStretch();
  auto reset = make("Reset appearance");
  appearance->addSpacing(12);
  appearance->addWidget(reset, 0, Qt::AlignLeft);
  appearance->addStretch();
  QObject::connect(reset, &QPushButton::clicked, &d, [values, switches] {
    for (auto key : QStringList{"tone", "accent", "size", "density", "face"}) {
      auto combo = values[key];
      combo->setCurrentIndex(combo->findData(combo->property("default")));
    }
  });
  note(browser, "Search and reading");
  toggle(browser, "Darken light websites", "nightPages", 0);
  auto engine = new OptionBox;
  engine->addItems(engines);
  engine->setCurrentIndex(selected);
  line(browser, "Search engine", engine);
  QObject::connect(engine, &QComboBox::activated, &d,
                   [](int i) { post(14, i); });
  choose(browser, "Default page zoom", "zoom",
         {"75%", "90%", "100%", "110%", "125%", "150%", "175%", "200%"},
         {75, 90, 100, 110, 125, 150, 175, 200}, 100);
  auto clearZoom = make("Reset all site zoom levels");
  browser->addWidget(clearZoom, 0, Qt::AlignLeft);
  QObject::connect(clearZoom, &QPushButton::clicked, &d, [&d] {
    if (QMessageBox::question(
            &d, "Reset site zoom",
            "Use the default zoom for all sites in this profile?",
            QMessageBox::Yes | QMessageBox::Cancel,
            QMessageBox::Cancel) == QMessageBox::Yes)
      siteZoom::clear();
  });
  choose(browser, "Default web font size", "font",
         {"12 px", "14 px", "16 px", "18 px", "20 px", "24 px"},
         {12, 14, 16, 18, 20, 24}, 16);
  choose(browser, "Freeze eligible background tabs after", "sleep",
         {"Never", "30 seconds", "1 minute", "5 minutes", "15 minutes"},
         {0, 30, 60, 300, 900}, 60);
  note(browser, "The timer starts when you switch tabs. Pages that need to "
                "stay active are left alone.");
  if (!profile->isOffTheRecord())
    toggle(browser, "Keep open URLs for session recovery", "recovery", 1);
  if (!profile->isOffTheRecord())
    toggle(browser, "Load restored tabs only when selected", "lazyRestore", 1);
  browser->addStretch();
  note(import, "Choose a profile folder. Vela merges unique web addresses and "
               "keeps a local backup. Your source browser stays unchanged.");
  auto source = new OptionBox;
  source->setMinimumWidth(80);
  source->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  source->setMinimumContentsLength(12);
  source->setAccessibleName("Browser profile");
  auto browse = make("Browse…");
  auto pathRow = new QHBoxLayout;
  pathRow->addWidget(source, 1);
  pathRow->addWidget(browse);
  import->addLayout(pathRow);
  auto addProfile = [source](QString name, QString path) {
    QDir dir(path);
    if (!dir.exists())
      return;
    for (auto entry : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot |
                                        QDir::NoSymLinks)) {
      QDir p(entry.absoluteFilePath());
      if (p.exists("Bookmarks") || p.exists("History") ||
          p.exists("places.sqlite") || p.exists("Preferences"))
        source->addItem(name + " / " + entry.fileName(), p.absolutePath());
    }
  };
  auto config =
      QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
  addProfile("Brave", config + "/BraveSoftware/Brave-Browser");
  addProfile("Chrome", config + "/google-chrome");
  addProfile("Chromium", config + "/chromium");
  addProfile("Edge", config + "/microsoft-edge");
  addProfile("Vivaldi", config + "/vivaldi");
  addProfile("Firefox", QDir::homePath() + "/.mozilla/firefox");
  addProfile("Firefox", config + "/mozilla/firefox");
  source->setPlaceholderText("Choose a profile folder");
  auto marks = new QCheckBox("Bookmarks"),
       hist = new QCheckBox("Browsing history"),
       settings = new QCheckBox("Supported preferences");
  marks->setChecked(true);
  for (auto c : {marks, hist, settings})
    import->addWidget(c);
  note(import,
       "Up to 50,000 recent history URLs. No passwords, cookies, folder "
       "structure or visit timestamps. Preferences: recognized search engine, "
       "web font size and page zoom from Chromium profiles.");
  auto result = note(import, "Preview the changes before importing.");
  result->setObjectName("result");
  result->setMinimumHeight(60);
  auto actions = new QHBoxLayout;
  import->addLayout(actions);
  auto preview = make("Preview"), apply = make("Import selected");
  apply->setObjectName("primary");
  actions->addWidget(preview);
  actions->addWidget(apply);
  actions->addStretch();
  import->addStretch();
  auto invalidate = [=] {
    apply->setEnabled(false);
    bool fx =
        QFileInfo::exists(source->currentData().toString() + "/places.sqlite");
    settings->setEnabled(!fx);
    if (fx)
      settings->setChecked(false);
    preview->setEnabled(
        source->currentIndex() >= 0 &&
        (marks->isChecked() || hist->isChecked() || settings->isChecked()));
    result->setText(source->currentIndex() < 0
                        ? "Select a profile to begin."
                        : "Preview the changes before importing.");
  };
  QObject::connect(source, &QComboBox::currentIndexChanged, &d, invalidate);
  for (auto c : {marks, hist, settings})
    QObject::connect(c, &QCheckBox::toggled, &d, invalidate);
  invalidate();
  QObject::connect(browse, &QPushButton::clicked, &d, [&] {
    auto dir = QFileDialog::getExistingDirectory(&d, "Select browser profile");
    if (dir.isEmpty())
      return;
    source->addItem(QDir(dir).dirName(), dir);
    source->setCurrentIndex(source->count() - 1);
  });
  QObject::connect(preview, &QPushButton::clicked, &d, [=] {
    auto r = transfer(1,
                      marks->isChecked() + 2 * hist->isChecked() +
                          4 * settings->isChecked(),
                      source->currentData().toString());
    apply->setEnabled(false);
    if (r.contains("error")) {
      result->setText(r["error"].toString());
      return;
    }
    QStringList changes;
    if (r["marks"].toInt())
      changes << QString("%1 new bookmarks").arg(r["marks"].toInt());
    if (r["history"].toInt())
      changes << QString("%1 new history URLs").arg(r["history"].toInt());
    if (r["engine"].isDouble())
      changes << "Search: " + engines.value(r["engine"].toInt());
    if (r["font"].isDouble())
      changes << QString("Web font: %1 px").arg(r["font"].toInt());
    if (r["zoom"].isDouble())
      changes << QString("Zoom: %1%").arg(r["zoom"].toInt());
    result->setText(changes.isEmpty() ? "Nothing new to import."
                                      : changes.join("   ·   "));
    apply->setEnabled(!changes.isEmpty());
  });
  QObject::connect(apply, &QPushButton::clicked, &d, [=] {
    apply->setEnabled(false);
    auto r = transfer(2);
    if (r.contains("error")) {
      result->setText(r["error"].toString());
      return;
    }
    if (r["engine"].isDouble()) {
      int ix = r["engine"].toInt();
      engine->setCurrentIndex(ix);
      post(14, ix);
    }
    for (QString key : {"font", "zoom"})
      if (r[key].isDouble()) {
        auto cb = values[key];
        int v = r[key].toInt();
        if (cb->findData(v) < 0)
          cb->addItem(QString::number(v) + (key == "zoom" ? "%" : " px"), v);
        cb->setCurrentIndex(cb->findData(v));
      }
    if (r["marks"].toInt())
      post(15, 0);
    result->setText(QString("Imported %1 bookmarks and %2 history URLs. "
                            "Import complete.")
                        .arg(r["marks"].toInt())
                        .arg(r["history"].toInt()));
  });
  d.setStyleSheet(
      R"css(QScrollBar:vertical{background:#171718;width:6px;margin:0}QScrollBar::handle:vertical{background:#5b5855;min-height:24px}QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0}QPushButton{font:14px 'Adwaita Sans';padding:3px 10px;background:#283442;border:1px solid transparent;border-radius:0}QPushButton#section{background:transparent;border:0;border-bottom:2px solid #353535;color:#b8b8b3;padding:3px 4px}QPushButton#section[current="true"]{border-color:#ff9260;color:#ffad7c}QPushButton#primary{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #ffc388,stop:1 #ff8955);color:#161617;border:none;padding:3px 16px}QPushButton:disabled,QPushButton#primary:disabled,QPushButton#section:disabled{background:#292929;color:#92928f}QPushButton:focus,QComboBox:focus{border:1px solid #ff9260}QComboBox{background:transparent;padding:6px 10px;border:1px solid transparent;min-width:118px}QComboBox QAbstractItemView{selection-background-color:#44352e;selection-color:white}QCheckBox{spacing:12px;padding:5px 0}QCheckBox::indicator{width:14px;height:14px;border:1px solid #868686}QCheckBox::indicator:checked{background:#ff986a;border:3px double #272727;width:10px;height:10px}QLabel#result{color:#f4d0b1;border-left:2px solid #ff9260;padding:8px 12px})css");
  if (d.width() < 490)
    d.setStyleSheet(d.styleSheet() +
                    "QPushButton#section{font-size:12px;padding:2px 2px}");
  group->button(start)->setProperty("current", true);
  stack->setCurrentIndex(start);
  if (profile->isOffTheRecord())
    group->button(3)->setDisabled(true);
  if (testMode)
    QTimer::singleShot(300, &d, [&] {
      d.grab().save("settings-qa.png");
      d.accept();
    });
  d.exec();
  transfer(0);
}