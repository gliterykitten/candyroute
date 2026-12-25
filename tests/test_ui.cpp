// SPDX-License-Identifier: GPL-3.0-or-later
// Drives the real window. Every page and every customization option is shown,
// and each picture is checked: no QML warnings, no text outside the window,
// no text on top of other text, and a visible change for every option.
//   test_ui pages|sizes|looks|clicks|network|servers [folder for pictures]
#include <QFontDatabase>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QProcess>
#include <QQmlPropertyMap>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QtTest>

#include <functional>

#include "app/shell.h"

static int failures = 0;
static QString where;
static QString pictures;

static void fail(const QString& what) {
  static QSet<QString> told;
  const QString line = where + ": " + what;
  if (told.contains(line)) return;
  told.insert(line);
  ++failures;
  printf("FAIL %s\n", qPrintable(line));
}

static void onMessage(QtMsgType type, const QMessageLogContext&, const QString& text) {
  if (type == QtDebugMsg || type == QtInfoMsg || text.contains("propagateSizeHints") || text.contains("XDG_RUNTIME_DIR")) return;
  if (text.contains("minimum bearings for")) return;      // an odd font somewhere on this computer
  fail("message: " + text);
}

static const QStringList kPages = {"dashboard", "games", "profile", "optimization", "servers", "routes", "statistics", "diagnostics", "log",
                                   "typography", "colors", "themes", "backgrounds", "frames", "appearance", "layout", "effects", "presets", "sliders", "privacy", "settings", "about"};

struct Text { QRectF seen, full; QString text; QQuickItem* item; };

// What is visible, cut to every clipping ancestor.
static void texts(QQuickItem* item, QRectF clip, QList<Text>& out) {
  if (!item->isVisible() || item->opacity() < 0.05) return;
  if (item->clip()) clip &= item->mapRectToScene(item->clipRect());
  if (item->inherits("QQuickText") && !item->property("text").toString().isEmpty()) {
    const double w = item->property("contentWidth").toDouble(), h = item->property("contentHeight").toDouble();
    const int align = item->property("effectiveHorizontalAlignment").toInt();
    const double x = align == Qt::AlignHCenter ? (item->width() - w) / 2 : align == Qt::AlignRight ? item->width() - w : item->property("leftPadding").toDouble();
    const QRectF full = item->mapRectToScene(QRectF(x, item->property("topPadding").toDouble(), w, h));
    if (!(full & clip).isEmpty()) out.append({full & clip, full, item->property("text").toString(), item});
  }
  for (auto* child : item->childItems()) texts(child, clip, out);
}

struct Ui {
  Shell shell;
  QQuickWindow* win = shell.open();

  void settle(int ms = 60) { QTest::qWait(ms); }

  QImage look(const QString& name) {
    where = name;
    settle();
    QImage img = win->grabWindow();
    if (!pictures.isEmpty()) img.save(pictures + "/" + QString(name).replace(QRegularExpression("[^A-Za-z0-9]+"), "-") + ".png");
    return img;
  }

  void inspect() {
    QList<Text> all;
    const QRectF screen(0, 0, win->width(), win->height());
    texts(win->contentItem(), screen, all);
    if (all.size() < 5) fail("the page is empty");
    for (const auto& t : all) {
      if (t.full.right() > screen.right() + 1 || t.full.left() < -1) fail(QString("'%1' runs out of the window").arg(t.text.left(40)));
      if (t.seen.width() < t.full.width() - 2) fail(QString("'%1' is cut off sideways").arg(t.text.left(40)));
    }
    // an open list or a message lies over the page, and covers it on purpose
    const auto layer = [](QQuickItem* i) { while (i && i->z() < 900) i = i->parentItem(); return i; };
    for (int i = 0; i < all.size(); ++i)
      for (int k = i + 1; k < all.size(); ++k) {
        if (layer(all[i].item) != layer(all[k].item)) continue;
        const QRectF both = all[i].seen & all[k].seen;
        if (both.width() > 2 && both.height() > 4) fail(QString("'%1' and '%2' overlap").arg(all[i].text.left(30), all[k].text.left(30)));
      }
  }

  void go(const QString& page) { QMetaObject::invokeMethod(win, "go", Q_ARG(QVariant, page)); settle(30); }

  QQuickItem* page() { return win->findChild<QQuickItem*>("page")->property("item").value<QQuickItem*>(); }

  QQuickItem* find(QQuickItem* from, const QString& name) {
    if (!from->isVisible()) return nullptr;
    if ((from->inherits("QQuickMouseArea") || from->property("norm").isValid()) && from->property("name").toString() == name && from->isEnabled()) return from;
    for (auto* child : from->childItems()) if (auto* hit = find(child, name)) return hit;
    return nullptr;
  }

  // A real click, scrolling there first when needed.
  bool click(const QString& name, double at = 0.5, QQuickItem* inside = nullptr) {
    auto* item = find(inside ? inside : win->contentItem(), name);
    if (!item) { fail("no control called " + name); return false; }
    QQuickItem* p = item->parentItem();      // whatever scrolls around it: the page, or the sidebar
    while (p && !p->property("contentY").isValid()) p = p->parentItem();
    if (p) {
      const double y = item->mapToItem(p, QPointF(0, item->height() / 2)).y() + p->property("contentY").toDouble();
      p->setProperty("contentY", qBound(0.0, y - p->height() / 2, qMax(0.0, p->property("contentHeight").toDouble() - p->height())));
      settle(20);
    }
    QTest::mouseClick(win, Qt::LeftButton, {}, item->mapToScene(QPointF(item->width() * at, item->height() / 2)).toPoint());
    settle(40);
    return true;
  }
  void type(const QString& text) { for (const QChar c : text) QTest::sendKeyEvent(QTest::Click, win, Qt::Key(c.toUpper().unicode()), QString(c), c.isUpper() ? Qt::ShiftModifier : Qt::NoModifier); settle(30); }
};

static void expect(bool ok, const QString& what) { if (!ok) fail(what); }

static void sampleData(Ui& ui) {
  const QString key = "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=";
  ui.shell.store.addRelay("Frankfurt with a rather long name", "[Interface]\nPrivateKey = " + key + "\nAddress = 10.0.0.2/32\n[Peer]\nPublicKey = " + key + "\nEndpoint = relay.example:51820\n");
  ui.shell.store.setPref("game", "cs2");
  for (int i = 0; i < 30; ++i) ui.shell.store.note(QString("A line in the log that says what happened, number %1").arg(i));
}

static void pages(Ui& ui) {
  for (const bool dark : {false, true}) {
    ui.shell.look.setDark(dark);
    for (const auto& p : kPages) { ui.go(p); ui.settle(220); ui.look(p + (dark ? " dark" : "")); ui.inspect(); }
  }
}

static void sizes(Ui& ui) {
  struct Case { QSize size; QVariantMap look; const char* name; };
  const Case cases[] = {{{860, 580}, {}, "smallest"}, {{1000, 640}, {{"bodySize", 18}, {"labelSize", 16}, {"buttonSize", 16}, {"headingScale", 140}, {"density", "comfortable"}}, "big text"},
                        {{860, 580}, {{"bodySize", 18}, {"labelSize", 16}, {"buttonSize", 16}, {"headingScale", 140}, {"density", "comfortable"}, {"controlSize", "large"}, {"frame", "lace"}, {"frameWidth", 5}, {"sidebarWidth", 300}}, "smallest, biggest text"},
                        {{1920, 1080}, {{"density", "compact"}, {"sidebar", "icons"}, {"controlSize", "small"}, {"bodySize", 10}, {"labelSize", 10}, {"buttonSize", 10}}, "full screen, compact"}};
  for (const auto& c : cases) {
    ui.shell.look.restoreDefaults();
    ui.shell.look.putAll(c.look);
    ui.win->resize(c.size);
    ui.settle(300);
    for (const auto& p : kPages) { ui.go(p); ui.look(QString(c.name) + " " + p); ui.inspect(); }
    for (const char* d : {"columns", "focus"}) { ui.shell.look.put("dashboard", d); ui.go("dashboard"); ui.look(QString(c.name) + " dashboard " + d); ui.inspect(); }
  }
}

static double difference(const QImage& a, const QImage& b) {
  if (a.size() != b.size()) return 1;
  qint64 n = 0;
  for (int y = 0; y < a.height(); y += 2) for (int x = 0; x < a.width(); ++x) n += a.pixel(x, y) != b.pixel(x, y);
  return double(n) / (a.width() * (a.height() / 2));
}
static QString whereDifferent(const QImage& a, const QImage& b, int* worst) {
  QRect r; int& most = *worst;
  for (int y = 0; y < a.height(); ++y) for (int x = 0; x < a.width(); ++x) if (const QRgb p = a.pixel(x, y), q = b.pixel(x, y); p != q) {
    r |= QRect(x, y, 1, 1);
    most = std::max({most, qAbs(qRed(p) - qRed(q)), qAbs(qGreen(p) - qGreen(q)), qAbs(qBlue(p) - qBlue(q))});
  }
  return QString("at %1,%2 %3x%4, by up to %5").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(most);
}

// Every option of the look, in three parts that run side by side.
static void looks(Ui& ui, int share) {
  Look& l = ui.shell.look;
  const QString pic = QDir::tempPath() + "/candyroute-test-" + QString::number(QCoreApplication::applicationPid()) + ".png";
  { QImage i(600, 400, QImage::Format_RGB32); for (int y = 0; y < 400; ++y) for (int x = 0; x < 600; ++x) i.setPixel(x, y, qRgb(x % 256, y % 256, 180)); i.save(pic); }
  const QVariantMap photo = {{"bgMode", "image"}};
  const QHash<QString, QVariantMap> needs = {{"bgColor", {{"bgMode", "solid"}}}, {"bgColor2", {{"bgMode", "gradient"}}}, {"bgDirection", {{"bgMode", "gradient"}}},
      {"pattern", {{"bgMode", "pattern"}}}, {"patternStrength", {{"bgMode", "pattern"}}}, {"panelOpacity", {{"bgMode", "pattern"}}}, {"bgScrim", photo}, {"bgBlur", photo}, {"bgOpacity", photo}, {"bgFill", photo}, {"bgAlign", {{"bgMode", "image"}, {"bgFill", "center"}}}, {"bgMode", {{"bgColor", "#d8a0e8"}}},
      {"frameWidth", {{"frame", "double"}}}, {"frameOn", {{"frame", "lace"}}}, {"frameColor", {{"frame", "double"}}}, {"windowFrame", {{"frame", "pearls"}}}};
  // Where an option shows: the preview on Colors has nearly everything.
  const auto pageFor = [](const QString& key, const QString& group) {
    if (key == "cardMinWidth") return "games";
    if (group == "layout" || group == "frame" || group == "background" || group == "effects" || QStringList{"bg", "bgTop"}.contains(key)) return "dashboard";
    if (key == "sliderFill" || key.startsWith("slider")) return "effects";
    return "colors";
  };
  ui.settle(500);      // the first page has faded in
  const QStringList keys = Look::keys();
  for (int n = 0; n < keys.size(); ++n) {
    const QString key = keys[n];
    if (n % 3 != share || key == "motion" || key == "speed" || key == "bgImage") continue;       // see below
    l.restoreDefaults();
    l.put("motion", "off");
    const auto spec = l.spec(key);
    const QString kind = spec["kind"].toString();
    const bool pictured = key == "bgMode" || needs[key].value("bgMode") == "image";
    if (pictured) l.setBackgroundImage(pic);
    if (key == "bgMode") l.put(key, "theme");
    l.putAll(needs[key]);
    ui.go(pageFor(key, spec["group"].toString()));
    const auto ready = [&] { if (pictured) { expect(QTest::qWaitFor([&] { return !l.backgroundBusy(); }, 4000), "the picture was never ready"); ui.settle(120); } };
    ready();
    QVariantList values;
    if (kind == "e") values = spec["options"].toList();
    else if (kind == "c") values = {"#7a30d0"};
    else if (kind == "b") values = {!l.draft()[key].toBool()};
    else if (kind == "f") { for (const auto& f : l.fonts()) if (f != "Rubik" && !Look::isSymbolFont(f)) { values = {f}; break; } }
    else if (key == "contentMaxWidth") values = {700};      // the test window is narrower than the largest
    else values = {spec["min"], spec["max"]};
    const QVariant start = l.draft()[key];
    const QImage before = ui.look("look " + key + " before");
    int checked = 0;
    for (const auto& v : values) {
      if (v.toString() == start.toString()) continue;
      ++checked;
      expect(l.put(key, v), "refused " + v.toString());
      ready();
      const QImage after = ui.look("look " + key + " " + v.toString());
      const double d = difference(before, after);
      expect(d > 0.00002, QString("no visible change (%1)").arg(d));
      ui.inspect();
    }
    expect(checked > 0, "nothing was checked for " + key);
    // back again leaves nothing behind
    l.put(key, start); ready();
    const QImage again = ui.look("look " + key + " back again");
    const double left = difference(before, again);
    int worst = 0;
    const QString where = whereDifferent(before, again, &worst);
    expect(left < 0.00005 || worst <= 1, QString("%1 of the picture didn't change back, %2").arg(left).arg(where));   // 1 of 255 is the renderer's rounding
  }
  if (share) { QFile::remove(pic); return; }
  l.restoreDefaults();
  for (const auto& t : l.themes()) { l.load(t.toMap()["id"].toString()); ui.go("dashboard"); ui.look("theme " + t.toMap()["name"].toString()); ui.inspect(); }
  // Animations: "off" ends at once, slow ones take longer than fast ones.
  auto* theme = ui.win->findChild<QObject*>("probe");
  if (!theme) { fail("no probe"); return; }
  l.restoreDefaults(); l.put("motion", "off"); expect(theme->property("ms").toInt() == 0, "off still animates");
  l.put("motion", "reduced"); const int gentle = theme->property("ms").toInt(); l.put("motion", "full"); const int full = theme->property("ms").toInt();
  expect(gentle > 0 && gentle < full, "reduced isn't shorter");
  l.put("speed", 50); const int slow = theme->property("ms").toInt(); l.put("speed", 200); expect(slow > full && theme->property("ms").toInt() < full, "speed has no effect");
  // a hundred quick changes in a row
  for (int i = 0; i < 100; ++i) { l.put("frame", QStringList{"lace", "ribbon", "pearls", "none", "glow"}[i % 5]); l.load(l.themes()[i % 10].toMap()["id"].toString()); QCoreApplication::processEvents(); }
  ui.look("after a hundred changes"); ui.inspect();
  QFile::remove(pic);
}

static void clicks(Ui& ui) {
  Store& s = ui.shell.store;
  Look& l = ui.shell.look;
  where = "clicks";
  s.setPref("autoRoute", false);      // a click on a game would really set up routes here; tests/net/test_auto.sh does that
  const QHash<QString, QString> names = {{"dashboard", "Dashboard"}, {"games", "Games"}, {"profile", "Game profile"}, {"optimization", "Optimization"}, {"servers", "Servers"}, {"routes", "Routes"}, {"statistics", "Statistics"},
      {"diagnostics", "Diagnostics"}, {"log", "Log"}, {"typography", "Typography"}, {"colors", "Colors"}, {"themes", "Themes"}, {"backgrounds", "Backgrounds"}, {"frames", "Frames"}, {"appearance", "UI Appearance"}, {"layout", "Layout"}, {"effects", "Effects"}, {"presets", "Presets"}, {"sliders", "Sliders"}, {"privacy", "Privacy"}, {"settings", "Settings"}, {"about", "About"}};
  for (const auto& p : kPages) { ui.click(names[p]); expect(ui.win->property("page") == p, "the sidebar didn't open " + p); }

  ui.go("games");
  ui.win->findChild<QQuickItem*>("find")->property("input").value<QQuickItem*>()->forceActiveFocus();
  ui.type("rocket");
  ui.look("clicks search");
  expect(ui.find(ui.page(), "Rocket League") != nullptr && ui.find(ui.page(), "Dota 2") == nullptr, "search doesn't narrow the games");
  if (ui.find(ui.page(), "Rocket League")) { ui.click("Rocket League"); expect(s.prefs()["game"] == "rocket-league" && ui.win->property("page") == "dashboard", "a click didn't choose the game"); }
  ui.click("Profile"); expect(ui.win->property("page") == "profile", "Profile doesn't open");
  ui.click("Always direct"); expect(ui.shell.library.profile("rocket-league")["route"] == "direct", "the profile didn't change");
  ui.click("Reset this profile"); expect(ui.shell.library.profile("rocket-league")["route"] == "auto", "the profile wasn't reset");

  // without a server there is an honest page and the way to relays
  ui.go("servers"); ui.look("clicks servers"); ui.click("Relays"); expect(ui.win->property("page") == "routes", "Relays doesn't open");
  ui.go("privacy");
  for (const auto& [name, key] : QList<QPair<QString, QString>>{{"Keep a history of sessions", "history"}, {"Look for servers when CandyRoute opens", "serverCheck"}}) {
    const auto was = s.prefs()[key]; ui.click(name); expect(s.prefs()[key] != was, name + " doesn't switch"); ui.click(name); expect(s.prefs()[key] == was, name + " doesn't switch back");
  }
  ui.click("Through the route"); expect(s.prefs()["gameDns"] == "route", "the lookups didn't change"); ui.look("clicks privacy"); ui.inspect(); ui.click("Normal DNS"); expect(s.prefs()["gameDns"] == "system", "the lookups didn't change back");
  ui.go("settings");
  for (const QString& name : {QString("Closing the window keeps CandyRoute running"), QString("Open when I log in")}) {
    const auto on = [&] { return name.startsWith("Open") ? ui.shell.background.atLogin() : s.prefs()["closeToTray"].toBool(); };
    const bool was = on(); ui.click(name); expect(on() != was, name + " doesn't switch"); if (name.startsWith("Open")) { ui.look("clicks settings"); ui.inspect(); } ui.click(name); expect(on() == was, name + " doesn't switch back");
  }
  ui.go("optimization");
  for (const auto& [name, key] : QList<QPair<QString, QString>>{{"Compare every internet connection", "useLines"}, {"Keep Wi-Fi awake while optimizing", "wifiPower"}, {"Start when a game starts", "autoStart"}, {"Stop when the game closes", "stopOnExit"}, {"Switch while playing", "autoSwitch"}, {"Prepare the route when I pick a game", "autoRoute"}, {"Never let the game around its relay", "strict"}}) {
    const bool was = s.prefs()[key].toBool();
    ui.click(name); expect(s.prefs()[key].toBool() != was, name + " didn't toggle");
  }
  ui.click("Disconnect"); expect(s.prefs()["afterGame"] == "stop", "what happens when the game closes didn't change"); ui.look("clicks optimization"); ui.inspect();
  s.setPref("autoRoute", false); s.setPref("strict", false); s.setPref("stopOnExit", true); ui.settle();
  for (const auto& [name, key] : QList<QPair<QString, QString>>{{"Length of the comparison", "compareSec"}, {"Measurements while playing", "probeRate"}, {"Better by at least, milliseconds", "minGainMs"}, {"Better by at least, percent", "minGainPct"}, {"Better for this long", "holdSec"}, {"Pause between switches", "cooldownSec"}}) {
    ui.click(name, 0.05); const int low = s.prefs()[key].toInt(); ui.click(name, 0.6);
    expect(s.prefs()[key].toInt() > low, name + " didn't move");
  }

  ui.go("frames");
  for (const char* f : {"Double", "Stitched", "Pearls", "Lace", "Ribbon", "Glow", "None", "Line"}) { ui.click(QString(f) + " frame"); expect(l.draft()["frame"].toString() == QString(f).toLower(), QString(f) + " wasn't chosen"); }
  ui.go("appearance"); ui.click("Corner radius", 0.6); expect(l.draft()["radius"].toInt() > 12, "the corner radius didn't move");
  expect(l.dirty(), "no preview"); ui.click("Apply"); expect(!l.dirty(), "Apply didn't apply");
  ui.go("frames"); ui.click("Lace frame"); ui.click("Undo (Ctrl+Z)"); expect(l.draft()["frame"] == "line", "Undo didn't undo");
  ui.click("Redo (Ctrl+Shift+Z)"); expect(l.draft()["frame"] == "lace", "Redo didn't redo");
  QTest::keyClick(ui.win, Qt::Key_Z, Qt::ControlModifier); expect(l.draft()["frame"] == "line", "Ctrl+Z didn't undo");
  QTest::keyClick(ui.win, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); expect(l.draft()["frame"] == "lace", "Ctrl+Shift+Z didn't redo");
  ui.click("Reset"); expect(l.draft()["frame"] == "line" && !l.dirty(), "Reset didn't reset");
  ui.click("Defaults"); expect(l.draft()["radius"].toInt() == 12, "Defaults didn't restore");

  // themes: choose, save, change, save again, rename, copy, delete
  ui.go("themes"); ui.click("Sakura"); expect(l.theme() == "sakura", "the theme wasn't chosen");
  ui.click("Save as new theme"); expect(l.currentName() == "Sakura 2", "not saved as Sakura 2 but " + l.currentName());
  l.put("radius", 5); ui.settle(); ui.click("Save changes"); expect(!l.edited(), "Save changes didn't save");
  ui.look("clicks own theme"); ui.inspect();
  ui.click("Duplicate"); expect(l.currentName() == "Sakura 2 copy", "no copy but " + l.currentName());
  ui.click("Delete"); expect(l.currentName() == "Sakura 2 copy", "one click was enough to delete a theme"); ui.click("Really delete"); expect(l.theme().isEmpty(), "the theme is still there");
  ui.click("Original theme"); expect(l.theme() == "candy-pink", "not Candy Pink again");
  ui.click("Dark"); expect(l.dark(), "not dark"); ui.click("Light"); expect(!l.dark(), "not light");

  // the colour picker
  ui.go("colors"); ui.click("Primary"); ui.look("clicks color picker"); ui.inspect();
  const auto was = l.draft()["pink"];
  ui.click("Primary hue", 0.6); expect(l.draft()["pink"] != was, "the hue strip changed nothing"); const auto hue = l.draft()["pink"];
  ui.click("Primary shade", 0.9); expect(l.draft()["pink"] != hue, "the square changed nothing");
  ui.click("Default"); expect(l.draft()["pink"] == was, "Default didn't bring the colour back"); ui.click("Done");
  ui.click("Slider and switch fill"); ui.click("Automatic"); ui.click("Slider and switch fill hue", 0.3); expect(l.draft()["sliderFill"] != "", "still automatic");
  ui.click("Automatic"); expect(l.draft()["sliderFill"] == "", "not automatic again"); QTest::keyClick(ui.win, Qt::Key_Escape); ui.settle();
  ui.click("Colours from #d983cf"); expect(l.edited(), "no colours from one");
  l.restoreDefaults();

  // fonts: each role has its own list
  QString font;                                        // whatever this computer has
  for (const QString& f : QFontDatabase::families(QFontDatabase::Latin)) if (f != "Rubik" && QFontDatabase::isSmoothlyScalable(f) && !QFontDatabase::isPrivateFamily(f) && f.size() > 3 && f.front().isLetter()) { font = f; if (f == "DejaVu Sans") break; }
  expect(!font.isEmpty(), "no font to try but Rubik");
  ui.go("typography"); ui.look("clicks typography"); ui.click("headingFamily"); ui.look("clicks font list"); ui.type(font.toLower()); QTest::keyClick(ui.win, Qt::Key_Return); ui.settle();
  expect(l.draft()["headingFamily"].toString().contains(font, Qt::CaseInsensitive), "the heading font is " + l.draft()["headingFamily"].toString() + " instead of " + font); expect(l.draft()["bodyFamily"] == "Rubik", "the body font changed too");
  for (const auto& [name, key] : QList<QPair<QString, QString>>{{"Size", "bodySize"}, {"Heading size", "headingScale"}, {"Button size", "buttonSize"}, {"Label size", "labelSize"}}) {
    const int before = l.draft()[key].toInt(); ui.click(name, 0.7); expect(l.draft()[key].toInt() > before, name + " didn't move"); }

  // presets
  ui.go("presets");
  for (const char* p : {"Compact", "Roomy", "Large text", "Sharp", "Soft and round", "Minimal", "Still", "CandyRoute"}) { const auto before = l.draft(); ui.click(QString(p) + " preset"); expect(l.draft() != before, QString(p) + " changed nothing"); ui.inspect(); }
  expect(l.draft()["buttonStyle"] == "soft" && l.draft()["motion"] == "full", "the CandyRoute preset isn't complete");
  ui.click("Restore defaults"); expect(l.draft() == Look::defaults(), "the defaults aren't back");

  // a picture found in the person's folders, one click
  const QString pics = QDir::homePath() + "/Pictures"; QDir().mkpath(pics);
  { QImage i(300, 200, QImage::Format_RGB32); i.fill(QColor("#e8a0b8")); i.save(pics + "/a # b.png"); }
  for (const auto& [page, picks] : QList<QPair<QString, QList<QPair<QString, QPair<QString, QString>>>>>{
           {"backgrounds", {{"One colour", {"bgMode", "solid"}}, {"Gradient", {"bgMode", "gradient"}}, {"Across", {"bgDirection", "horizontal"}}, {"Corner to corner", {"bgDirection", "diagonal"}}, {"Pattern", {"bgMode", "pattern"}}, {"Gingham", {"pattern", "gingham"}}, {"Picture", {"bgMode", "image"}}, {"Fit", {"bgFill", "fit"}}, {"Tile", {"bgFill", "tile"}}, {"Left", {"bgAlign", "left"}}, {"Theme colours", {"bgMode", "theme"}}}},
           {"appearance", {{"Compact", {"density", "compact"}}, {"Roomy", {"density", "comfortable"}}, {"Small", {"controlSize", "small"}}, {"Large", {"controlSize", "large"}}, {"Filled", {"buttonStyle", "filled"}}, {"Outline", {"buttonStyle", "outline"}}, {"Slim", {"sliderSize", "slim"}}, {"Bold", {"sliderSize", "bold"}}, {"Gradient", {"sliderStyle", "gradient"}}, {"One tone", {"meterStyle", "solid"}}}},
           {"layout", {{"Columns", {"dashboard", "columns"}}, {"Focus", {"dashboard", "focus"}}, {"Spotlight", {"dashboard", "spotlight"}}, {"Only icons", {"sidebar", "icons"}}, {"Names", {"sidebar", "full"}}}},
           {"effects", {{"Reduced", {"motion", "reduced"}}, {"Off", {"motion", "off"}}, {"Full", {"motion", "full"}}}}}) {
    ui.go(page);
    for (const auto& [name, what] : picks) { ui.click(name, 0.5, ui.page()); expect(l.draft()[what.first].toString() == what.second, name + " wasn't chosen"); ui.inspect(); }
  }
  ui.go("backgrounds"); ui.click("Picture", 0.5, ui.page()); ui.settle(200); ui.click("Picture 1"); expect(!l.draft()["bgImage"].toString().isEmpty(), "the picture wasn't used");
  expect(QTest::qWaitFor([&] { return !l.backgroundBusy(); }, 3000) && l.backgroundSource().isValid(), "the picture doesn't show"); ui.settle(200); ui.look("clicks picture"); ui.inspect();
  for (const char* n : {"Opacity", "Blur", "Readability layer"}) { const auto before = l.draft(); ui.click(n, 0.4); expect(l.draft() != before, QString(n) + " didn't move"); }
  ui.go("layout"); ui.click("Ping, jitter, loss and stability"); expect(!l.draft()["dashNumbers"].toBool(), "the switch didn't work");
  for (const auto& [name, key] : QList<QPair<QString, QString>>{{"Sidebar width", "sidebarWidth"}, {"Page width", "contentMaxWidth"}, {"Card width", "cardMinWidth"}}) { const int before = l.draft()[key].toInt(); ui.click(name, 0.65); expect(l.draft()[key].toInt() != before, name + " didn't move"); }
  l.restoreDefaults();

  // how sliders feel
  ui.go("sliders");
  auto* trial = ui.find(ui.page(), "Trial slider");
  if (!trial) { fail("no trial slider"); return; }
  const auto value = [&] { return trial->property("value").toDouble(); };
  const auto middle = [&](double at) { return trial->mapToScene(QPointF((trial->width() - 68) * at, trial->height() / 2)).toPoint(); };
  QTest::mouseClick(ui.win, Qt::LeftButton, {}, middle(0.3)); expect(qAbs(value() - 30) < 2, QString("a press at 30 % gave %1").arg(value()));
  double v0 = value(); QTest::keyClick(ui.win, Qt::Key_Right); expect(qAbs(value() - v0 - 1) < 0.01, "an arrow key isn't 1 %");
  ui.click("Coarse, 2 %"); trial->forceActiveFocus(); v0 = value(); QTest::keyClick(ui.win, Qt::Key_Right); expect(qAbs(value() - v0 - 2) < 0.01, "coarse isn't 2 %");
  v0 = value(); QTest::keyClick(ui.win, Qt::Key_Right, Qt::ShiftModifier); expect(qAbs(value() - v0 - 0.4) < 0.01, "Shift isn't 5 times finer");
  ui.click("10 times finer"); trial->forceActiveFocus(); v0 = value(); QTest::keyClick(ui.win, Qt::Key_Right, Qt::ShiftModifier); expect(qAbs(value() - v0 - 0.2) < 0.01, "Shift isn't 10 times finer");
  v0 = value(); { const QPointF at = middle(0.5); QWheelEvent w(at, ui.win->mapToGlobal(at), {}, QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false); QCoreApplication::sendEvent(ui.win, &w); } expect(qAbs(value() - v0 - 2) < 0.01, "the wheel isn't one step");
  QTest::mouseDClick(ui.win, Qt::LeftButton, {}, middle(0.8)); expect(value() == 50, QString("a double-click gave %1").arg(value()));
  const auto bubble = [&] { return trial->findChild<QQuickItem*>("bubble")->isVisible(); };
  QTest::mousePress(ui.win, Qt::LeftButton, {}, middle(0.6)); ui.look("clicks bubble"); expect(bubble(), "no value bubble"); QTest::mouseRelease(ui.win, Qt::LeftButton, {}, middle(0.6));
  ui.click("Value bubble"); QTest::mousePress(ui.win, Qt::LeftButton, {}, middle(0.6)); expect(!bubble(), "the bubble can't be turned off"); QTest::mouseRelease(ui.win, Qt::LeftButton, {}, middle(0.6));
  ui.click("Double-click to reset"); QTest::mouseDClick(ui.win, Qt::LeftButton, {}, middle(0.8)); expect(value() != 50, "the reset can't be turned off");

  // the sidebar's groups fold, and stay folded
  ui.go("dashboard"); ui.click("Fold Customize"); expect(!ui.find(ui.win->contentItem(), "Typography"), "Customize didn't fold"); expect(s.prefs()["folded"].toString() == "Customize", "it isn't remembered");
  ui.go("colors"); expect(ui.find(ui.win->contentItem(), "Typography") != nullptr, "the group of the open page is folded"); ui.go("dashboard"); ui.click("Unfold Customize");

  // drop-down lists: open, type, choose
  ui.go("optimization");
  const auto region = s.prefs()["region"].toString();
  QString shown; for (const auto& r : ui.shell.library.regions()) if (r.toMap()["id"] == region) shown = r.toMap()["text"].toString();
  ui.click(shown); ui.look("clicks list open"); ui.type("tokyo"); QTest::keyClick(ui.win, Qt::Key_Return); ui.settle();
  expect(s.prefs()["region"].toString() == "ap-northeast-1", "the list didn't choose Tokyo but " + s.prefs()["region"].toString());

  ui.go("routes"); const int relays = s.relays().size();
  ui.click("Add a relay"); ui.look("clicks add relay"); ui.inspect();
  ui.click("Use " + s.relays()[0].toMap()["name"].toString()); expect(!s.relays()[0].toMap()["enabled"].toBool(), "the relay is still on");
  ui.click("Remove"); expect(s.relays().size() == relays, "one click was enough to remove a relay"); ui.click("Really remove"); expect(s.relays().size() == relays - 1, "the relay is still there");
  ui.go("layout"); ui.click("125 %"); expect(s.prefs()["uiSize"].toInt() == 125, "the size didn't change"); ui.look("clicks restart"); ui.inspect(); expect(ui.find(ui.page(), "Restart CandyRoute") != nullptr, "no restart button"); ui.click("100 %");
  ui.go("settings");
  ui.click("Reset", 0.5, ui.page()); expect(s.prefs()["region"].toString() != "ap-northeast-1", "network settings weren't reset");

  // Optimize, the real thing without relays, to a port on this computer.
  s.setPref("compareSec", 5); s.setPref("useLines", false); s.setPref("wifiPower", false); s.setPref("autoRoute", false);
  l.restoreDefaults(); l.apply();
  for (const auto& [k, v] : QList<QPair<QString, QVariant>>{{"server", "127.0.0.1"}, {"method", "tcp"}, {"port", 9}}) ui.shell.library.setProfile("rocket-league", k, v);
  ui.go("dashboard"); ui.click("Optimize");
  expect(ui.shell.optimizer.state() != "idle", "Optimize didn't start");
  ui.settle(1500); ui.look("clicks measuring"); ui.inspect();
  if (!QTest::qWaitFor([&] { return ui.shell.optimizer.state() == "active"; }, 12000)) fail("never became active: " + ui.shell.optimizer.problem());
  ui.settle(3500); ui.look("clicks active"); ui.inspect();
  for (const char* p : {"routes", "statistics"}) { ui.go(p); ui.look(QString("clicks active ") + p); ui.inspect(); }
  ui.win->close(); ui.settle(); ui.look("clicks close question"); expect(ui.win->isVisible(), "the window closed in the middle of a game");
  ui.click("Keep playing"); ui.go("dashboard"); ui.click("Stop"); ui.settle(300);
  expect(ui.shell.optimizer.state() == "idle", "Stop didn't stop");
}

// The whole way, from the button to the packets. Run by tests/net/test_app.sh
// inside its test network: a slow direct path and a relay with a short one.
static void network(Ui& ui) {
  where = "network";
  Store& s = ui.shell.store; Library& lib = ui.shell.library; Optimizer& o = ui.shell.optimizer;
  const QString world = qEnvironmentVariable("WORLD"), here = qEnvironmentVariable("HERE");
  const auto sh = [](const QString& c) { QProcess p; p.start("/bin/sh", {"-c", c}); p.waitForFinished(5000); return QString(p.readAllStandardOutput()).trimmed(); };
  const auto until = [&](const QString& what, int ms, const std::function<bool()>& f) { const bool ok = QTest::qWaitFor(f, ms); printf("  %s  %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); fflush(stdout); if (!ok) fail(what + " (" + o.state() + ", " + o.status() + ", " + o.problem() + ")"); return ok; };
  const auto route = [&](int slot) { for (const auto& r : o.routes()) if (r.toMap()["slot"].toInt() == slot) return r.toMap(); return QVariantMap(); };

  s.removeRelay(s.relays()[0].toMap()["id"].toString());
  expect(s.addRelayFile(QUrl::fromLocalFile(world + "/relay.conf")).isEmpty(), "the relay file wasn't accepted");
  for (const auto& [k, v] : QVariantMap{{"compareSec", 6}, {"holdSec", 5}, {"cooldownSec", 10}, {"minGainMs", 5}, {"minGainPct", 10}, {"useLines", true}, {"wifiPower", false}, {"stopOnExit", true}, {"probeRate", 4}, {"autoRoute", false}}.asKeyValueRange()) s.setPref(k, v);
  expect(lib.addGame("Test Arena", "crgame").isEmpty(), "the game wasn't added");
  s.setPref("game", "my-test-arena");

  // The game runs already. Nobody tells CandyRoute the server's address.
  QProcess game;
  QString out;
  QObject::connect(&game, &QProcess::readyReadStandardOutput, [&] { out += game.readAllStandardOutput(); });
  game.start("/bin/bash", {"-c", "exec -a crgame python3 -u " + here + "/game.py client"});
  const auto now = [&] { const auto l = out.trimmed().split('\n'); return l.isEmpty() ? QString() : l.last(); };
  until("the game plays", 4000, [&] { return now().contains("192.0.2.2="); });
  lib.watch(true);
  ui.go("dashboard");
  ui.click("Optimize");
  if (!until("optimizing, measured to the reference city", 20000, [&] { return o.state() == "active" && o.target()["ip"].toString() == "203.0.113.11"; })) return;
  expect(o.slot() == 0, "no route is better to the reference, so it has to stay direct");
  game.write("new\n");      // the match from before Optimize can't be seen, the next one can
  if (!until("the game's own server is found", 15000, [&] { return o.target()["ip"].toString() == "203.0.113.10"; })) return;
  if (!until("the relay is chosen for it", 20000, [&] { return o.slot() == 1; })) return;
  expect(route(0)["ping"].toDouble() > 50, "direct should be slow here"); expect(route(1)["ping"].toDouble() < 20, "the relay should be fast here");
  printf("        direct %.1f ms, relay %.1f ms, to: %s\n", route(0)["ping"].toDouble(), route(1)["ping"].toDouble(), qPrintable(o.target()["text"].toString()));
  ui.settle(1000);
  game.write("new\n");
  until("the next match goes through the relay", 4000, [&] { return now().contains("10.9.0.1="); });
  ui.go("routes"); ui.settle(300); ui.look("network routes"); ui.inspect();
  ui.click("Discover"); until("the way there is traced", 15000, [&] { return !o.tracing() && o.hops()["list"].toList().size() >= 2; });
  ui.settle(100); ui.settle(300); ui.look("network trace"); ui.inspect();
  ui.go("dashboard"); ui.settle(300); ui.look("network dashboard"); ui.inspect();
  // The relay dies in the middle of a match.
  sh("ip -n cr-relay link set crrelay down");
  QElapsedTimer t; t.start();
  until("a dead relay is left", 15000, [&] { return o.slot() == 0; });
  until("and the open match goes on", 4000, [&] { return now().contains("192.0.2.2="); });
  printf("        back on direct after %.1f s\n", t.elapsed() / 1000.0);
  sh("ip -n cr-relay link set crrelay up");
  until("it returns when the relay is steady again", 40000, [&] { return o.slot() == 1; });
  ui.go("statistics"); ui.settle(300); ui.look("network statistics"); ui.inspect();
  until("three route changes are counted", 7000, [&] { return o.sideBySide()["switches"].toInt() == 3; });
  until("the side by side numbers show the difference", 60000, [&] { const auto n = o.sideBySide(); return n["used"].toMap()["ping"].toDouble() + 20 < n["direct"].toMap()["ping"].toDouble(); });
  // Ending the game ends everything, and a report stays.
  game.closeWriteChannel(); game.kill(); game.waitForFinished();
  until("it stops when the game closes", 30000, [&] { return o.state() == "idle"; });
  expect(s.sessions().size() == 1, "no report was saved");
  ui.settle(100); ui.settle(300); ui.look("network report"); ui.inspect();
  const QUrl csv = QUrl::fromLocalFile(world + "/report.csv");
  expect(s.exportSessions(csv).isEmpty(), "the report wasn't exported");
  QFile f(csv.toLocalFile()); expect(f.open(QIODevice::ReadOnly) && f.readAll().contains("Test Arena"), "the report is empty");
}

// Automatic routing, inside tests/net/test_auto.sh: a game is picked and nothing
// else is pressed. Its launcher starts it, like Steam would, outside CandyRoute.
static void automatic(Ui& ui) {
  where = "auto";
  Store& s = ui.shell.store; Library& lib = ui.shell.library; Optimizer& o = ui.shell.optimizer;
  const QString world = qEnvironmentVariable("WORLD"), here = qEnvironmentVariable("HERE"), steam = QDir::homePath() + "/.local/share/Steam/steamapps";
  const auto sh = [](const QString& c) { QProcess p; p.start("/bin/sh", {"-c", c}); p.waitForFinished(5000); return QString(p.readAllStandardOutput()).trimmed(); };
  QStringList seen;
  const auto look = [&] { if (seen.isEmpty() || seen.last() != o.phase()) seen << o.phase(); };
  QObject::connect(&o, &Optimizer::stateChanged, ui.win, look);
  const auto until = [&](const QString& what, int ms, const std::function<bool()>& f) { const bool ok = QTest::qWaitFor(f, ms); printf("  %s  %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); fflush(stdout); if (!ok) fail(what + " (" + o.phase() + ", " + o.phaseText() + ", " + o.status() + ", " + o.problem() + "; " + seen.join(" ") + ")"); return ok; };
  const auto check = [&](const QString& what, bool ok) { return until(what, 0, [ok] { return ok; }); };
  const auto last = [](const QString& file) { QFile f(file); if (!f.open(QIODevice::ReadOnly)) return QString(); const auto l = QString::fromUtf8(f.readAll()).trimmed().split('\n'); return l.last(); };
  const auto ready = [&] { return o.phase() == "ready" || o.phase() == "waiting"; };
  const auto inside = [&](const QString& pattern) {       // how many of those processes are in the game's group, and how many there are
    int in = 0, all = 0;
    for (const auto& pid : sh("pgrep -f '" + pattern + "'").split('\n', Qt::SkipEmptyParts)) {
      QFile f("/proc/" + pid + "/cgroup"), c("/proc/" + pid + "/cmdline");
      if (!f.open(QIODevice::ReadOnly) || !c.open(QIODevice::ReadOnly) || c.readAll().startsWith("/bin/sh")) continue;
      ++all; if (f.readAll().contains("candyroute")) ++in;
    }
    return std::pair(in, all);
  };
  const auto play = [&](const QStringList& args) { auto* p = new QProcess(ui.win); p->start("python3", QStringList{here + "/launch.py"} + args); p->waitForStarted(); return p; };
  const auto quit = [&](QProcess* p) { sh("pkill -f '" + here + "/[l]aunch.py'; pkill -f 'argv.*[g]ame.py'; [ -n \"$WINEPREFIX\" ] && timeout 4 wineserver -k"); p->waitForFinished(4000); };

  // two games Steam has installed, with their real manifests
  QDir().mkpath(steam + "/common/Test Arena"); QDir().mkpath(steam + "/common/Windows Arena");
  for (const auto& [id, name] : {std::pair{"4242", "Test Arena"}, {"4343", "Windows Arena"}}) { QFile f(steam + "/appmanifest_" + id + ".acf"); if (f.open(QIODevice::WriteOnly)) f.write(QString("\"AppState\"\n{\n\t\"appid\"\t\t\"%1\"\n\t\"name\"\t\t\"%2\"\n\t\"installdir\"\t\t\"%2\"\n}\n").arg(id, name).toUtf8()); }
  lib.rescan();
  s.removeRelay(s.relays()[0].toMap()["id"].toString());
  for (const auto& [k, v] : QVariantMap{{"compareSec", 5}, {"holdSec", 5}, {"cooldownSec", 10}, {"minGainMs", 5}, {"minGainPct", 10}, {"useLines", false}, {"wifiPower", false}, {"probeRate", 4}, {"autoRoute", true}, {"game", ""}}.asKeyValueRange()) s.setPref(k, v);
  for (const char* id : {"steam-4242", "steam-4343"}) lib.setProfile(id, "server", "203.0.113.10");
  QProcess other;                                        // plays the whole time and must never leave the normal connection
  QString others;
  QObject::connect(&other, &QProcess::readyReadStandardOutput, [&] { others += other.readAllStandardOutput(); });
  other.start("python3", {"-u", here + "/game.py", "client"});
  ui.go("dashboard"); ui.settle(200); check("Selecting Game", o.phaseName() == "Selecting Game"); ui.look("auto selecting"); ui.inspect();

  printf("== without a relay\n");
  ui.go("games"); ui.settle(200); ui.click("Test Arena");
  check("a click on the game is enough", o.state() != "idle" && ui.win->property("page") == "dashboard");
  if (!until("nothing to prepare, and it says so", 20000, [&] { return o.phase() == "none"; })) return;
  ui.settle(4000); check("never called ready", !seen.contains("ready") && !seen.contains("waiting") && !seen.contains("preparing")); ui.look("auto none"); ui.inspect();

  printf("== a relay\n");
  seen.clear();
  expect(s.addRelayFile(QUrl::fromLocalFile(world + "/relay.conf")).isEmpty(), "the relay file wasn't accepted");
  if (!until("the relay is prepared by itself", 40000, ready)) return;
  look();
  check("in this order: " + seen.join(", "), seen.indexOf("choosing") >= 0 && seen.indexOf("preparing") > seen.indexOf("choosing") && seen.indexOf("ready") > seen.indexOf("preparing"));
  check("before any game runs", !o.gameSeen() && o.slot() == 1 && o.relay()["verified"].toBool());
  ui.settle(300); ui.look("auto ready"); ui.inspect();
  const QString helper = sh("pgrep -x candyroute-help");
  until("Waiting for Game Launch", 8000, [&] { return o.phaseName() == "Waiting for Game Launch"; }); ui.look("auto waiting"); ui.inspect();
  for (const QSize z : {QSize(860, 580), QSize(1700, 1000)}) { ui.win->resize(z); ui.settle(200); ui.look(QString("auto waiting %1").arg(z.width())); ui.inspect(); }
  ui.win->resize(1240, 800);

  printf("== started by Steam\n");
  seen.clear();
  auto* p = play({"steam", "4242", steam + "/common/Test Arena", world + "/a"});
  until("Game Detected", 8000, [&] { return seen.contains("detected"); });
  until("its first match goes through the relay", 8000, [&] { return last(world + "/a").startsWith("10.9.0.1="); });
  until("so does its second process, which Steam didn't mark", 5000, [&] { return last(world + "/a.child").startsWith("10.9.0.1="); });
  { QFile f(world + "/a"), c(world + "/a.child"); check("from its first packet, though it plays 0.3 s after its start", f.open(QIODevice::ReadOnly) && c.open(QIODevice::ReadOnly) && !f.readAll().contains("192.0.2.2=") && !c.readAll().contains("192.0.2.2=")); }
  until("Game Traffic Optimized", 12000, [&] { return o.phaseName() == "Game Traffic Optimized"; });
  { const auto g = inside("argv.*game.py"), st = inside("steam-client"); check(QString("%1 of %2 game processes are routed, Steam itself is not").arg(g.first).arg(g.second), g.first == 2 && g.second == 2 && st.first == 0 && st.second > 0); }
  check("another program stays direct", !others.contains("10.9.0.1=") && others.contains("192.0.2.2="));
  ui.settle(300); ui.look("auto optimized"); ui.inspect();
  expect(!o.select("steam-4343") && o.game() == "steam-4242" && s.prefs()["game"] == "steam-4242", "another game took over in the middle of this one");

  printf("== interruptions\n");
  seen.clear();
  sh("ip link set eth0 down"); until("no internet: Reconnecting", 12000, [&] { return o.phase() == "reconnecting"; }); ui.look("auto reconnecting"); ui.inspect();
  ui.settle(3000); sh("ip link set eth0 up; ip route add default via 192.0.2.1");
  until("back by itself", 40000, [&] { return o.phase() == "optimized" && last(world + "/a").startsWith("10.9.0.1="); });
  sh("ip -n cr-relay link set crrelay down");
  until("a dead relay: the match goes on directly", 15000, [&] { return last(world + "/a").startsWith("192.0.2.2=") && o.phase() == "reconnecting"; });
  sh("ip -n cr-relay link set crrelay up");
  until("and the relay is used again", 45000, [&] { return o.slot() == 1; });
  sh("pkill -9 -x candyroute-help");
  until("a crashed helper is replaced", 30000, [&] { const QString h = sh("pgrep -x candyroute-help"); return !h.isEmpty() && h != helper && o.relay()["verified"].toBool(); });
  const QString second = sh("pgrep -x candyroute-help");

  printf("== the game closes\n");
  seen.clear(); quit(p);
  until("its route stays ready", 25000, [&] { return !o.gameSeen() && ready() && o.state() == "active"; });
  expect(s.sessions().size() == 1, QString("%1 reports instead of one").arg(s.sessions().size()));
  until("on the relay", 30000, [&] { return o.slot() == 1; });
  p = play({"heroic", "whatever", steam + "/common/Test Arena", world + "/b"});       // another launcher, with the same folder? then it is another game
  ui.settle(4500); check("a game of another launcher isn't taken for it", !o.gameSeen() && last(world + "/b").startsWith("192.0.2.2=")); quit(p);
  qputenv("LOAD", "0");                       // plays before anyone could notice it
  p = play({"lutris", "Test Arena", world, world + "/c"}); qunsetenv("LOAD");
  until("started again, by Lutris this time, it is ready at once", 9000, [&] { return last(world + "/c").startsWith("10.9.0.1="); });
  until("and shown to be", 8000, [&] { return o.phaseName() == "Game Traffic Optimized"; }); quit(p);
  until("ready again", 25000, [&] { return !o.gameSeen() && ready(); });

  if (qEnvironmentVariableIsSet("WINE_GAME")) {
    printf("== a Windows game, as Proton starts it\n");
    ui.go("games"); ui.settle(200); ui.click("Windows Arena");
    until("changing games prepares the route again", 40000, [&] { return o.game() == "steam-4343" && ready() && o.slot() == 1; });
    check("without asking for the password again", sh("pgrep -x candyroute-help") == second);
    p = play({"proton", "4343", qEnvironmentVariable("WINE_GAME"), world + "/w"});
    until("it is detected", 12000, [&] { return o.gameSeen(); });
    until("and plays through the relay", 12000, [&] { return last(world + "/w").startsWith("10.9.0.1="); });
    until("Game Traffic Optimized", 12000, [&] { return o.phase() == "optimized"; });
    { const auto g = inside("wineserver"); check("Wine's own server, which holds the connections, is routed too", g.first >= 1); }
    quit(p); until("closed", 25000, [&] { return !o.gameSeen(); });
  }

  printf("== never around the relay\n");
  s.setPref("strict", true);
  if (o.game() != "steam-4242") o.select("steam-4242");
  ui.settle(2500); until("prepared again", 40000, [&] { return o.game() == "steam-4242" && ready() && o.slot() == 1; });
  p = play({"steam", "4242", steam + "/common/Test Arena", world + "/d"});
  until("through the relay", 9000, [&] { return last(world + "/d").startsWith("10.9.0.1="); });
  sh("ip -n cr-relay link set crrelay down"); ui.settle(9000);
  check("a dead relay means silence, not the normal connection", last(world + "/d") == "silence" && o.phase() == "reconnecting" && o.slot() == 1);
  sh("ip -n cr-relay link set crrelay up"); until("and it goes on", 30000, [&] { return last(world + "/d").startsWith("10.9.0.1="); });
  { QFile f(world + "/d"); check("not one packet went around it", f.open(QIODevice::ReadOnly) && !f.readAll().contains("192.0.2.2=")); }

  printf("== disconnect\n");
  s.setPref("afterGame", "stop"); quit(p);
  until("when the game closes, if wanted", 30000, [&] { return o.phaseName() == "Disconnected"; });
  check("no helper is left", sh("pgrep -x candyroute-help").isEmpty());
  ui.go("dashboard"); ui.settle(200); ui.look("auto disconnected"); ui.inspect();
  ui.click("Connect"); until("Connect prepares it again", 40000, ready); ui.click("Disconnect");
  until("and Disconnect ends it", 8000, [&] { return o.state() == "idle"; });
  check("the other program was direct all the time", !others.contains("10.9.0.1="));
  other.kill(); other.waitForFinished();
}

// CandyRoute's servers, inside tests/net/test_servers.sh: two real ones and an impostor.
static void servers(Ui& ui) {
  where = "servers";
  Store& s = ui.shell.store; Library& lib = ui.shell.library; Optimizer& o = ui.shell.optimizer; Servers& v = ui.shell.servers;
  const QString world = qEnvironmentVariable("WORLD"), here = qEnvironmentVariable("HERE");
  const auto outside = [&](const QString& c) {
    QFile::remove(world + "/done");
    { QFile f(world + "/do"); if (f.open(QIODevice::WriteOnly)) f.write((c + "\n").toUtf8()); }
    expect(QTest::qWaitFor([&] { return QFile::exists(world + "/done"); }, 8000), "nothing happened outside: " + c);
    QFile f(world + "/done"); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
  };
  const auto until = [&](const QString& what, int ms, const std::function<bool()>& f) { const bool ok = QTest::qWaitFor(f, ms); printf("  %s  %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); fflush(stdout); if (!ok) fail(what + " (" + o.state() + ", " + o.status() + ", " + o.problem() + ", " + v.problem() + ")"); return ok; };
  const auto row = [&](const QString& id) { for (const auto& x : v.list()) if (x.toMap()["id"] == id) return x.toMap(); return QVariantMap(); };
  const auto on = [&] { for (const auto& x : o.routes()) if (x.toMap()["used"].toBool()) return x.toMap()["server"].toString(); return QString(); };

  s.removeRelay(s.relays()[0].toMap()["id"].toString());
  for (const auto& [k, x] : QVariantMap{{"compareSec", 5}, {"holdSec", 5}, {"cooldownSec", 10}, {"minGainMs", 5}, {"minGainPct", 10}, {"useLines", false}, {"wifiPower", false}, {"stopOnExit", true}, {"probeRate", 4}, {"autoRoute", false}}.asKeyValueRange()) s.setPref(k, x);
  ui.go("servers");
  if (!until("the signed list and its servers are found", 9000, [&] { return row("n1")["state"] == "online" && row("n2")["state"] == "online" && v.hidden() == 1; })) return;
  expect(s.log().join(' ').contains("Warsaw (n3): It couldn't prove"), "the impostor wasn't recognised");
  expect(v.list().size() == 2 && v.countries().size() == 2, "a region without a proven server is shown");
  until("their distance is measured", 5000, [&] { return row("n1")["ping"].toDouble() > 0 && row("n2")["ping"].toDouble() > row("n1")["ping"].toDouble() + 4; });
  expect(v.best() == "n1", "n1 should be recommended, not " + v.best());
  ui.settle(200); ui.look("servers no pass"); ui.inspect();
  for (const QSize z : {QSize(860, 580), QSize(1700, 1000)}) { ui.win->resize(z); ui.settle(150); ui.look(QString("servers %1").arg(z.width())); ui.inspect(); }
  ui.win->resize(1240, 800); ui.settle(100);

  // lists that must not be believed
  const auto swap = [&](const QString& how, const QString& says) {
    outside(how); v.refresh();
    until("refused: " + says, 6000, [&] { return v.problem().contains(says); });
    expect(v.list().size() == 2, "a refused list changed the servers");
  };
  const QString sign = "\"$KIT\" list \"$WORLD\" %1 %2 < \"$WORLD/servers.jsonl\" > \"$WORLD/web/servers.json\"";
  outside("cp \"$WORLD/web/servers.json\" \"$WORLD/good.json\"");
  swap(sign.arg("99").arg("30"), "older");
  swap(sign.arg("101").arg("-1"), "expired");
  swap("sed '/payload/s/A/B/' \"$WORLD/good.json\" > \"$WORLD/web/servers.json\"", "isn't signed");
  swap("mkdir -p \"$WORLD/thief\"; \"$KIT\" keys \"$WORLD/thief\"; \"$KIT\" list \"$WORLD/thief\" 200 30 < \"$WORLD/servers.jsonl\" > \"$WORLD/web/servers.json\"", "isn't signed");
  outside("cp \"$WORLD/good.json\" \"$WORLD/web/servers.json\""); v.refresh();
  until("the good list is accepted again", 6000, [&] { return v.problem().isEmpty() && v.state() == "ready"; });

  // no pass, no server
  expect(lib.addGame("Test Arena", "crgame").isEmpty(), "the game wasn't added");
  s.setPref("game", "my-test-arena"); lib.setProfile("my-test-arena", "server", "203.0.113.10");
  o.compare();
  until("without a pass no server is used", 25000, [&] { return o.state() == "idle"; });
  expect(o.routes().size() == 1, "a server was compared without a pass");
  expect(!v.setPass("hello").isEmpty() && !v.setPass(outside("\"$KIT\" pass \"$WORLD\" yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk= aa 5")).isEmpty(), "a wrong pass was taken");
  const QString pass = outside("\"$KIT\" pass \"$WORLD\" " + v.deviceKey() + " goodpass 5");
  ui.go("servers"); ui.settle(100);
  if (auto* f = ui.win->findChild<QQuickItem*>("pass")) { f->property("input").value<QQuickItem*>()->forceActiveFocus(); f->setProperty("text", pass); ui.settle(50); } else fail("no field for the pass");
  ui.click("Use pass");
  expect(v.pass()["good"].toBool(), "the pass wasn't taken");
  const auto mode = QFile::permissions(Store::configDir() + "/device.json");
  expect(!(mode & (QFile::ReadGroup | QFile::ReadOther)), "others can read this device's key");
  ui.look("servers with pass"); ui.inspect();

  QProcess game;
  QString out;
  QObject::connect(&game, &QProcess::readyReadStandardOutput, [&] { out += game.readAllStandardOutput(); });
  game.start("/bin/bash", {"-c", "exec -a crgame python3 -u " + here + "/game.py client"});
  const auto now = [&] { const auto l = out.trimmed().split('\n'); return l.isEmpty() ? QString() : l.last(); };
  lib.watch(true);
  ui.go("dashboard"); ui.click("Optimize");
  if (!until("the quickest server is chosen", 30000, [&] { return o.state() == "active" && on() == "n1"; })) return;
  for (const auto& r : o.routes()) printf("        %-10s %6.1f ms  %s\n", qPrintable(r.toMap()["name"].toString()), r.toMap()["ping"].toDouble(), qPrintable(r.toMap()["error"].toString()));
  expect(o.routes().size() == 3, "the impostor was compared too");
  ui.settle(1000); game.write("new\n");
  until("the match goes through it", 5000, [&] { return now().contains("198.51.101.2="); });
  ui.settle(300); ui.look("servers dashboard"); ui.inspect();
  ui.go("servers"); ui.settle(1500); ui.look("servers in use"); ui.inspect();
  ui.go("privacy"); ui.settle(200); ui.look("servers privacy"); ui.inspect();

  // by hand
  ui.go("servers"); ui.settle(200); ui.click("Use now");
  until("another one, picked by hand", 3000, [&] { return on() == "n2"; });
  o.stop(); until("stopped", 6000, [&] { return o.state() == "idle"; });
  ui.click("Choose"); expect(s.prefs()["servers"].toString().startsWith("server:"), "a server can't be chosen");
  s.setPref("servers", "country:NL"); ui.go("dashboard"); ui.click("Optimize");
  until("only the chosen country is used", 30000, [&] { return o.state() == "active" && o.routes().size() == 2 && on() == "n2"; });
  o.stop(); until("stopped", 6000, [&] { return o.state() == "idle"; });
  s.setPref("servers", "auto");

  // a server dies in the middle of a match
  ui.click("Optimize");
  if (!until("optimizing again", 30000, [&] { return o.state() == "active" && on() == "n1"; })) return;
  ui.settle(1000); game.write("new\n");
  until("in a match", 5000, [&] { return now().contains("198.51.101.2="); });
  outside("node_stop n1"); QElapsedTimer t; t.start();
  until("its place is taken by the next server", 12000, [&] { return on() == "n2"; });
  until("and the open match goes on there", 5000, [&] { return now().contains("198.51.102.2="); });
  printf("        after %.1f s\n", t.elapsed() / 1000.0);
  outside("node_start n1");
  until("it comes back when it runs again", 60000, [&] { return on() == "n1"; });
  // the pass is taken back on that server
  outside("echo goodpass > \"$WORLD/n1/revoked\"");
  until("a pass that was taken back stops working", 40000, [&] { return on() == "n2"; });
  ui.go("routes");
  until("and the page says so", 25000, [&] { for (const auto& r : o.routes()) if (r.toMap()["server"] == "n1" && r.toMap()["error"].toString().contains("taken back")) return true; return false; });
  ui.look("servers taken back"); ui.inspect();
  game.closeWriteChannel(); game.kill(); game.waitForFinished();
  until("it stops when the game closes", 20000, [&] { return o.state() == "idle"; });

  // picked, scanned in the chosen region, prepared: without any button
  outside("rm \"$WORLD/n1/revoked\"");
  QStringList phases;
  QObject::connect(&o, &Optimizer::stateChanged, ui.win, [&] { if (phases.isEmpty() || phases.last() != o.phaseName()) phases << o.phaseName(); });
  s.setPref("autoRoute", true);
  expect(o.area() == "EU", "Europe isn't the usual region");
  ui.go("games"); ui.settle(100); ui.click("Test Arena");
  if (!until("a European server is ready before the game", 60000, [&] { return (o.phase() == "ready" || o.phase() == "waiting") && !on().isEmpty(); })) return;
  expect(phases.contains("Scanning European Servers") && phases.contains("Selecting Best Relay") && phases.contains("Preparing Route"), "steps: " + phases.join(", "));
  ui.settle(300); ui.look("servers prepared"); ui.inspect();
  o.setArea("NA"); until("none in North America, and it says so", 30000, [&] { return o.phase() == "none" && o.phaseText().contains("in that region"); });
  ui.look("servers region"); ui.inspect();
  ui.click("Auto");
  until("anywhere finds them again", 40000, [&] { return (o.phase() == "ready" || o.phase() == "waiting") && o.area() == "auto"; });
  o.stop(); until("stopped", 6000, [&] { return o.state() == "idle"; });
  QStringList hosts; for (const auto& c : s.contacts()) hosts << c.toMap()["host"].toString();
  expect(hosts.contains("lists.candyroute.test") && hosts.contains("198.51.101.2") && hosts.contains("203.0.113.10"), "the list of contacts is incomplete: " + hosts.join(' '));
}

int main(int argc, char** argv) {
  QTemporaryDir home;
  qputenv("HOME", home.path().toUtf8());
  qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
  qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
  if (!qEnvironmentVariableIsSet("CANDYROUTE_NETWORK")) qputenv("CANDYROUTE_NETWORK", "/nonexistent");   // the tests never reach for the real servers
  qputenv("QT_QUICK_BACKEND", "software");
  qInstallMessageHandler(onMessage);
  QGuiApplication app(argc, argv);
  const QString part = app.arguments().value(1);
  pictures = app.arguments().value(2);
  if (!pictures.isEmpty()) QDir().mkpath(pictures);
  where = "start";
  Ui ui;
  if (!ui.win) { printf("the window didn't open\n"); return 1; }
  sampleData(ui);
  ui.settle(200);
  if (part == "pages") pages(ui); else if (part == "sizes") sizes(ui); else if (part.startsWith("looks")) looks(ui, part.right(1).toInt() - 1); else if (part == "clicks") clicks(ui); else if (part == "network") network(ui); else if (part == "auto") automatic(ui); else if (part == "servers") servers(ui); else return 2;
  printf("%s: %s\n", qPrintable(part), failures ? qPrintable(QString("%1 failed").arg(failures)) : "all passed");
  return failures ? 1 : 0;
}
