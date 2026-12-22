// SPDX-License-Identifier: GPL-3.0-or-later
// Drives the real window. Every page and every customization option is shown,
// and each picture is checked: no QML warnings, no text outside the window,
// no text on top of other text, and a visible change for every option.
//   test_ui pages|sizes|looks|clicks|network [folder for pictures]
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
  fail("message: " + text);
}

static const QStringList kPages = {"dashboard", "games", "profile", "optimization", "routes", "statistics", "diagnostics", "log",
                                   "themes", "colors", "frames", "backgrounds", "layout", "effects", "settings", "about"};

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
    for (int i = 0; i < all.size(); ++i)
      for (int k = i + 1; k < all.size(); ++k) {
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
    if (auto* p = page(); p && p->property("contentY").isValid() && p->isAncestorOf(item)) {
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
  const Case cases[] = {{{860, 580}, {}, "smallest"}, {{1000, 640}, {{"textSize", 18}, {"headingScale", 140}, {"density", "roomy"}}, "big text"},
                        {{860, 580}, {{"textSize", 18}, {"headingScale", 140}, {"density", "roomy"}, {"frame", "lace"}, {"frameWidth", 5}, {"sidebarWidth", 280}}, "smallest, biggest text"},
                        {{1920, 1080}, {{"density", "compact"}, {"sidebar", "icons"}, {"textSize", 11}}, "full screen, compact"}};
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

static void looks(Ui& ui) {
  Look& l = ui.shell.look;
  const QString pic = QDir::tempPath() + "/candyroute-test.png";
  { QImage i(600, 400, QImage::Format_RGB32); for (int y = 0; y < 400; ++y) for (int x = 0; x < 600; ++x) i.setPixel(x, y, qRgb(x % 256, y % 256, 180)); i.save(pic); }
  const QHash<QString, QVariantMap> needs = {{"backA", {{"back", "solid"}}}, {"backB", {{"back", "gradient"}}}, {"backAngle", {{"back", "gradient"}}},
      {"pattern", {{"back", "pattern"}}}, {"patternStrength", {{"back", "pattern"}}}, {"pictureVeil", {{"back", "picture"}}}, {"cardOpacity", {{"back", "pattern"}}},
      {"frameWidth", {{"frame", "double"}}}, {"frameOn", {{"frame", "lace"}}}, {"frameColor", {{"frame", "double"}}}, {"windowFrame", {{"frame", "pearls"}}}};
  // where an option shows, when that isn't the dashboard
  const QHash<QString, QString> on = {{"well", "profile"}, {"track", "optimization"}, {"alert", "colors"}, {"hover", "colors"}, {"press", "colors"}, {"second", "colors"}, {"soft", "optimization"}};
  ui.settle(500);      // the first page has faded in
  const auto draft = Look::defaults();
  for (auto it = draft.begin(); it != draft.end(); ++it) {
    const QString key = it.key();
    if (key == "motion" || key == "speed" || key == "backPicture") continue;       // see below
    l.restoreDefaults();
    l.put("motion", "off");
    const auto spec = l.spec(key);
    if (needs[key].value("back") == "picture") l.setPicture(QUrl::fromLocalFile(pic));
    l.putAll(needs[key]);
    ui.go(on.value(key, "dashboard"));
    QVariantList values;
    if (!spec["options"].toList().isEmpty()) values = spec["options"].toList();
    else if (spec["group"] == "colors" || key == "backA" || key == "backB" || key == "frameColor") values = {"#7a30d0"};
    else if (it.value().typeId() == QMetaType::Bool) values = {!l.draft()[key].toBool()};
    else if (key == "font") { for (const auto& f : l.fonts()) if (f != "Rubik") { values = {f}; break; } }
    else values = {spec["min"], spec["max"]};
    if (key == "back") l.setPicture(QUrl::fromLocalFile(pic)), l.put("back", "theme");
    const QVariant start = l.draft()[key];
    const QImage before = ui.look("look " + key + " before");
    int checked = 0;
    for (const auto& v : values) {
      if (v == start) continue;
      ++checked;
      expect(l.put(key, v), "refused " + v.toString());
      const QImage after = ui.look("look " + key + " " + v.toString());
      if (key == "pictureVeil" || key == "back") ui.settle(150);
      const double d = difference(before, after);
      expect(d > 0.00005, QString("no visible change (%1)").arg(d));
      ui.inspect();
    }
    expect(checked > 0, "nothing was checked for " + key);
    // back again leaves nothing behind
    l.put(key, start);
    const double left = difference(before, ui.look("look " + key + " back again"));
    expect(left < 0.00005, QString("%1 of the picture didn't change back").arg(left));
  }
  l.restoreDefaults();
  for (const auto& t : l.themes()) { l.load(t.toMap()["id"].toString()); ui.go("dashboard"); ui.look("theme " + t.toMap()["name"].toString()); ui.inspect(); }
  // Animations: "off" ends at once, slow ones take longer than fast ones.
  auto* theme = ui.win->findChild<QObject*>("probe");
  if (!theme) { fail("no probe"); return; }
  l.restoreDefaults(); l.put("motion", "off"); expect(theme->property("ms").toInt() == 0, "off still animates");
  l.put("motion", "gentle"); const int gentle = theme->property("ms").toInt(); l.put("motion", "full"); const int full = theme->property("ms").toInt();
  expect(gentle > 0 && gentle < full, "gentle isn't gentler");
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
  const QHash<QString, QString> names = {{"dashboard", "Dashboard"}, {"games", "Games"}, {"profile", "Game profile"}, {"optimization", "Optimization"}, {"routes", "Routes"}, {"statistics", "Statistics"},
      {"diagnostics", "Diagnostics"}, {"log", "Log"}, {"themes", "Themes"}, {"colors", "Colors"}, {"frames", "Frames"}, {"backgrounds", "Backgrounds"}, {"layout", "Layout"}, {"effects", "Effects"}, {"settings", "Settings"}, {"about", "About"}};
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

  ui.go("optimization");
  for (const auto& [name, key] : QList<QPair<QString, QString>>{{"Compare every internet connection", "useLines"}, {"Keep Wi-Fi awake while optimizing", "wifiPower"}, {"Start when a game starts", "autoStart"}, {"Stop when the game closes", "stopOnExit"}, {"Switch while playing", "autoSwitch"}}) {
    const bool was = s.prefs()[key].toBool();
    ui.click(name); expect(s.prefs()[key].toBool() != was, name + " didn't toggle");
  }
  for (const auto& [name, key] : QList<QPair<QString, QString>>{{"Length of the comparison", "compareSec"}, {"Measurements while playing", "probeRate"}, {"Better by at least, milliseconds", "minGainMs"}, {"Better by at least, percent", "minGainPct"}, {"Better for this long", "holdSec"}, {"Pause between switches", "cooldownSec"}}) {
    ui.click(name, 0.05); const int low = s.prefs()[key].toInt(); ui.click(name, 0.6);
    expect(s.prefs()[key].toInt() > low, name + " didn't move");
  }

  ui.go("frames");
  for (const char* f : {"Double", "Stitched", "Pearls", "Lace", "Ribbon", "Glow", "None", "Line"}) { ui.click(QString(f) + " frame"); expect(l.draft()["frame"].toString() == QString(f).toLower(), QString(f) + " wasn't chosen"); }
  ui.click("Roundedness", 0.6); expect(l.draft()["radius"].toInt() > 12, "roundedness didn't move");
  expect(l.dirty(), "no preview"); ui.click("Apply"); expect(!l.dirty(), "Apply didn't apply");
  ui.click("Lace frame"); ui.click("Undo (Ctrl+Z)"); expect(l.draft()["frame"] == "line", "Undo didn't undo");
  ui.click("Redo (Ctrl+Shift+Z)"); expect(l.draft()["frame"] == "lace", "Redo didn't redo");
  ui.click("Reset"); expect(l.draft()["frame"] == "line" && !l.dirty(), "Reset didn't reset");
  ui.click("Defaults"); expect(l.draft()["radius"].toInt() == 12, "Defaults didn't restore");
  ui.go("themes"); ui.click("Sakura"); expect(l.theme() == "sakura", "the theme wasn't chosen");
  ui.click("Theme from #d983cf"); expect(l.edited(), "no theme from a colour");
  ui.click("Dark"); expect(l.dark(), "not dark"); ui.click("Light"); expect(!l.dark(), "not light");
  ui.go("colors"); ui.click("Primary"); ui.look("clicks color picker"); ui.inspect();
  const auto was = l.draft()["pink"]; ui.win->findChild<QQuickItem*>("page");
  for (const auto& [page, picks] : QList<QPair<QString, QList<QPair<QString, QPair<QString, QString>>>>>{
           {"backgrounds", {{"One colour", {"back", "solid"}}, {"Gradient", {"back", "gradient"}}, {"Across", {"backAngle", "across"}}, {"Pattern", {"back", "pattern"}}, {"Gingham", {"pattern", "gingham"}}, {"Picture", {"back", "picture"}}, {"Theme", {"back", "theme"}}}},
           {"layout", {{"Columns", {"dashboard", "columns"}}, {"Focus", {"dashboard", "focus"}}, {"Spotlight", {"dashboard", "spotlight"}}, {"Only icons", {"sidebar", "icons"}}, {"Names", {"sidebar", "full"}}, {"Roomy", {"density", "roomy"}}, {"Compact", {"density", "compact"}}, {"Outline", {"buttons", "outline"}}}},
           {"effects", {{"Gentle", {"motion", "gentle"}}, {"Off", {"motion", "off"}}, {"Lively", {"motion", "full"}}}}}) {
    ui.go(page);
    for (const auto& [name, what] : picks) { ui.click(name, 0.5, ui.page()); expect(l.draft()[what.first].toString() == what.second, name + " wasn't chosen"); ui.inspect(); }
  }
  ui.go("layout"); ui.click("Ping, jitter, loss and stability"); expect(!l.draft()["dashNumbers"].toBool(), "the switch didn't work");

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
  ui.go("settings"); ui.click("125 %"); expect(s.prefs()["uiSize"].toInt() == 125, "the size didn't change");
  ui.click("Reset", 0.5, ui.page()); expect(s.prefs()["region"].toString() != "ap-northeast-1", "network settings weren't reset");

  // Optimize, the real thing without relays, to a port on this computer.
  s.setPref("compareSec", 5); s.setPref("useLines", false); s.setPref("wifiPower", false);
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
  for (const auto& [k, v] : QVariantMap{{"compareSec", 6}, {"holdSec", 5}, {"cooldownSec", 10}, {"minGainMs", 5}, {"minGainPct", 10}, {"useLines", true}, {"wifiPower", false}, {"stopOnExit", true}, {"probeRate", 4}}.asKeyValueRange()) s.setPref(k, v);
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
  until("the side by side numbers show the difference", 30000, [&] { const auto n = o.sideBySide(); return n["used"].toMap()["ping"].toDouble() + 20 < n["direct"].toMap()["ping"].toDouble(); });
  // Ending the game ends everything, and a report stays.
  game.closeWriteChannel(); game.kill(); game.waitForFinished();
  until("it stops when the game closes", 30000, [&] { return o.state() == "idle"; });
  expect(s.sessions().size() == 1, "no report was saved");
  ui.settle(100); ui.settle(300); ui.look("network report"); ui.inspect();
  const QUrl csv = QUrl::fromLocalFile(world + "/report.csv");
  expect(s.exportSessions(csv).isEmpty(), "the report wasn't exported");
  QFile f(csv.toLocalFile()); expect(f.open(QIODevice::ReadOnly) && f.readAll().contains("Test Arena"), "the report is empty");
}

int main(int argc, char** argv) {
  QTemporaryDir home;
  qputenv("HOME", home.path().toUtf8());
  qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
  qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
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
  if (part == "pages") pages(ui); else if (part == "sizes") sizes(ui); else if (part == "looks") looks(ui); else if (part == "clicks") clicks(ui); else if (part == "network") network(ui); else return 2;
  printf("%s: %s\n", qPrintable(part), failures ? qPrintable(QString("%1 failed").arg(failures)) : "all passed");
  return failures ? 1 : 0;
}
