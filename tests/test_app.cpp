// SPDX-License-Identifier: GPL-3.0-or-later
// The app's own logic: what is saved, the look, the games.
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <openssl/evp.h>
#include <QQmlPropertyMap>

#include "app/background.h"
#include "app/library.h"
#include "app/look.h"
#include "app/optimizer.h"
#include "app/painters.h"
#include "app/store.h"

static const char* const kKey = "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=";
static QString conf(const QString& host) {
  return QString("[Interface]\nPrivateKey = %1\nAddress = 10.0.0.2/32\n[Peer]\nPublicKey = %1\nEndpoint = %2:51820\n").arg(kKey, host);
}

class TestApp : public QObject {
  Q_OBJECT
  QTemporaryDir home_;
 private slots:
  void initTestCase() {
    qputenv("HOME", home_.path().toUtf8());
    qputenv("CANDYROUTE_NETWORK", "/nonexistent");      // the tests never reach for the real servers
    qputenv("XDG_CONFIG_HOME", (home_.path() + "/config").toUtf8());
    qputenv("XDG_DATA_HOME", (home_.path() + "/data").toUtf8());
  }

  void settingsSurviveAndRefuseNonsense() {
    { Store s; s.setPref("minGainMs", 12); s.setPref("minGainPct", 9999); s.setPref("autoSwitch", "yes"); s.setPref("nonsense", 1); s.setPref("game", "cs2"); }
    Store s;
    QCOMPARE(s.prefs()["minGainMs"].toInt(), 12);
    QCOMPARE(s.prefs()["minGainPct"].toInt(), 80);
    QCOMPARE(s.prefs()["autoSwitch"].toBool(), true);
    QVERIFY(!s.prefs().contains("nonsense"));
    s.resetPrefs();
    QCOMPARE(s.prefs()["minGainMs"].toInt(), 5);
    QCOMPARE(s.prefs()["game"].toString(), QString("cs2"));
  }

  void relays() {
    Store s;
    QVERIFY(!s.addRelay("x", "not a config").isEmpty());
    QCOMPARE(s.addRelay("Frankfurt", conf("a.example")), QString());
    QVERIFY(!s.addRelay("again", conf("a.example")).isEmpty());
    QCOMPARE(s.addRelay("", conf("b.example")), QString());
    QCOMPARE(s.relays().size(), 2);
    QCOMPARE(s.relays()[1].toMap()["name"].toString(), QString("b.example"));
    QVERIFY(!s.relays()[0].toMap().contains("conf"));   // keys never reach the interface
    QCOMPARE(QFile::permissions(Store::configDir() + "/relays.json") & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
    s.editRelay(s.relays()[0].toMap()["id"].toString(), {{"enabled", false}});
    Store again;
    QCOMPARE(again.enabledRelays().size(), 1);
    again.removeRelay(again.relays()[0].toMap()["id"].toString());
    QCOMPARE(again.relays().size(), 1);
  }

  void lookUndoApplyAndRestart() {
    Look l; l.init();
    QVERIFY(!l.dirty() && !l.canUndo());
    QVERIFY(l.set("radius", 20)); l.set("radius", 24); l.settle();   // one drag, one step
    QVERIFY(l.dirty());
    l.undo();
    QCOMPARE(l.draft()["radius"].toInt(), 12);
    QVERIFY(!l.dirty());
    l.redo();
    QCOMPARE(l.draft()["radius"].toInt(), 24);
    QVERIFY(!l.set("radius", "wide") && !l.set("frame", "barbed") && !l.set("hot", "pinkish"));
    l.set("radius", 900); QCOMPARE(l.draft()["radius"].toInt(), 24);
    l.load("sakura");
    QCOMPARE(l.draft()["frame"].toString(), QString("lace"));
    QCOMPARE(l.draft()["radius"].toInt(), 12);          // a theme is a whole look
    l.put("radius", 20);
    l.put("meterClip", "#80123456"); QCOMPARE(l.draft()["meterClip"].toString(), QString("#80123456"));   // see-through colours
    QVERIFY(l.apply());
    Look again; again.init();
    QCOMPARE(again.draft(), l.draft());
    QCOMPARE(again.theme(), QString("sakura"));
    again.setDark(true); QVERIFY(again.dark());
    again.setDark(false); QCOMPARE(again.theme(), QString("sakura"));
    again.reset(); QVERIFY(!again.dirty());
  }

  void savedThemesTravel() {
    Look l; l.init();
    l.restoreDefaults();
    // a picture is copied, and goes inside the theme's file
    QImage pic(64, 40, QImage::Format_RGB32); pic.fill(QColor("#c06080"));
    const QString picture = home_.path() + "/pic.png"; QVERIFY(pic.save(picture));
    QVERIFY(l.setBackgroundImage(picture)["ok"].toBool());
    QVERIFY(!l.setBackgroundImage(home_.path() + "/none.png")["ok"].toBool());
    l.putAll({{"frame", "pearls"}, {"density", "comfortable"}, {"hot", "#123456"}});
    const QString kept = l.draft()["bgImage"].toString();
    const QString id = l.saveTheme("My Théme!");
    QVERIFY(!id.isEmpty() && !l.edited());
    // change, save, rename, copy
    l.put("radius", 3); QVERIFY(l.edited()); QVERIFY(l.saveToCurrent() && !l.edited());
    QVERIFY(l.renameTheme(id, "Better name")); QCOMPARE(l.currentName(), QString("Better name"));
    const QString copy = l.duplicateTheme(id); QVERIFY(!copy.isEmpty() && copy != id);
    QVERIFY(!l.renameTheme("candy-pink", "Mine") && !l.deleteTheme("candy-pink"));
    const QString file = home_.path() + "/t.json";
    QVERIFY(l.exportTheme("", file)["ok"].toBool());
    QVERIFY(l.deleteTheme(id)); QVERIFY(l.deleteTheme(copy));
    QCOMPARE(l.theme(), QString());                        // the look stays, unsaved
    QCOMPARE(l.draft()["radius"].toInt(), 3);
    l.restoreDefaults(); l.apply(); l.prunePictures();
    QVERIFY(!QFile::exists(Look::dataDir() + "/backgrounds/" + kept));
    const auto r = l.importTheme(file); QVERIFY2(r["ok"].toBool(), qPrintable(r["message"].toString()));
    l.load(r["id"].toString());
    QCOMPARE(l.draft()["density"].toString(), QString("comfortable")); QCOMPARE(l.draft()["hot"].toString(), QString("#123456"));
    QCOMPARE(l.draft()["bgImage"].toString(), kept); QVERIFY(QFile::exists(Look::dataDir() + "/backgrounds/" + kept));
    QFile bad(home_.path() + "/bad.json"); QVERIFY(bad.open(QIODevice::WriteOnly)); bad.write("{\"a\":1}"); bad.close();
    QVERIFY(!l.importTheme(bad.fileName())["ok"].toBool());
    l.restoreDefaults(); l.apply();
  }

  void ownFonts() {
    Look l; l.init();
    const QString file = home_.path() + "/Mine.ttf";
    QFile::copy(QFINDTESTDATA("../assets/fonts/Rubik-Bold.ttf"), file);
    QVERIFY(l.importFont(file)["ok"].toBool()); QCOMPARE(l.importedFonts().size(), 1);
    QVERIFY(!l.importFont(file)["ok"].toBool());          // only once
    QFile no(home_.path() + "/no.ttf"); QVERIFY(no.open(QIODevice::WriteOnly)); no.write("not a font"); no.close();
    QVERIFY(!l.importFont(no.fileName())["ok"].toBool());
    { Look again; again.init(); QCOMPARE(again.importedFonts().size(), 1); }
    QVERIFY(l.removeFont("Mine.ttf")); QCOMPARE(l.importedFonts().size(), 0);
    l.put("bodyFamily", "No Such Font"); QCOMPARE(l.tokens()->property("bodyFamily").toString(), QString("Rubik")); QVERIFY(!l.issues().isEmpty());
  }

  // Every option, changed, applied, and still there in the next start.
  void everyOptionStays() {
    Look l; l.init();
    QVariantMap want;
    for (const QString& k : Look::keys()) {
      const auto s = l.spec(k); const auto kind = s["kind"].toString();
      if (kind == "c") want[k] = "#7a30d0"; else if (kind == "i") want[k] = s["min"].toInt() == s["def"].toInt() ? s["max"].toInt() : s["min"].toInt();
      else if (kind == "b") want[k] = !s["def"].toBool(); else if (kind == "f") want[k] = "DejaVu Sans"; else if (kind == "p") want[k] = QString(40, 'a') + ".png";
      else { for (const auto& o : s["options"].toStringList()) if (o != s["def"].toString()) want[k] = o; }
      QVERIFY2(l.put(k, want[k]), qPrintable(k));
    }
    QVERIFY(l.apply());
    Look again; again.init();
    for (auto it = want.begin(); it != want.end(); ++it) QVERIFY2(again.draft()[it.key()].toString() == it.value().toString(), qPrintable(it.key()));
    QCOMPARE(want.size(), Look::keys().size());
    again.restoreDefaults(); QVERIFY(again.apply()); QCOMPARE(again.draft(), Look::defaults());
  }

  void everyPaletteIsReadable() {
    Look l; l.init();
    const auto check = [&](const QString& what) {
      const auto c = [&](const char* k) { return l.tokens()->property(k).value<QColor>(); };
      const auto need = [&](const char* text, const char* on, double ratio) {
        QVERIFY2(Look::contrast(c(text), c(on)) >= ratio, qPrintable(QString("%1: %2 on %3 is %4").arg(what, text, on).arg(Look::contrast(c(text), c(on)))));
      };
      need("text", "panel", 7); need("plum", "bg", 7); need("textDim", "panel", 4.5); need("textSoft", "bg", 4.5);
      need("textDim", "well", 4.3); need("roseText", "panel", 4.5); need("roseText", "baby", 4.2); need("onAccent", "pink", 4.5); need("rose", "panel", 4.5); need("textFaint", "panel", 3); need("lilacText", "panel", 4.5); need("onStrong", "rose", 4);
    };
    for (const auto& t : l.themes()) { l.load(t.toMap()["id"].toString()); check(t.toMap()["name"].toString()); }
    for (const char* accent : {"#ff9ec4", "#ffe100", "#101010", "#ffffff", "#3050ff", "#a83a65"})
      for (const bool dark : {false, true}) { l.fromColor(QColor(accent), dark); check(QString(accent) + (dark ? " dark" : " light")); QCOMPARE(l.dark(), dark); }
  }

  void framesDrawInsideAnySize() {
    for (const char* kind : {"none", "line", "double", "stitched", "pearls", "lace", "ribbon", "glow"})
      for (const QSize size : {QSize(3, 3), QSize(30, 20), QSize(400, 120)}) {
        FrameItem f;
        f.setProperty("kind", kind); f.setProperty("color", QColor("#f27fab")); f.setProperty("fill", QColor(Qt::white)); f.setProperty("thickness", 3); f.setProperty("radius", 28);
        f.setSize(size);
        QImage img(size, QImage::Format_ARGB32_Premultiplied); img.fill(Qt::transparent);
        QPainter p(&img); f.paint(&p); p.end();
        bool any = false;
        for (int y = 0; y < img.height() && !any; ++y) for (int x = 0; x < img.width(); ++x) if (qAlpha(img.pixel(x, y))) { any = true; break; }
        QCOMPARE(any, size.width() > 8 && qstrcmp(kind, "none") != 0);
        if (size.width() == 400) QCOMPARE(qAlpha(img.pixel(200, 60)), 0);   // the middle stays free for the content
      }
  }

  void games() {
    // a Steam library with one known game, one unknown, and a tool
    const QString apps = home_.path() + "/.local/share/Steam/steamapps";
    QDir().mkpath(apps);
    const auto write = [&](const QString& name, const QByteArray& text) { QFile f(apps + "/" + name); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(text); };
    write("appmanifest_730.acf", "\"AppState\"\n{\n\t\"appid\"\t\t\"730\"\n\t\"name\"\t\t\"Counter-Strike 2\"\n}\n");
    write("appmanifest_99.acf", "\"AppState\"\n{\n\t\"appid\"\t\t\"99\"\n\t\"name\"\t\t\"Obscure Arena\"\n}\n");
    write("appmanifest_1493710.acf", "\"AppState\"\n{\n\t\"appid\"\t\t\"1493710\"\n\t\"name\"\t\t\"Proton Experimental\"\n}\n");
    Library l;
    QVERIFY(l.game("cs2")["installed"].toBool());
    QCOMPARE(l.game("steam-99")["name"].toString(), QString("Obscure Arena"));
    QVERIFY(l.game("steam-1493710").isEmpty());
    QVERIFY(!l.game("dota2")["installed"].toBool());
    QCOMPARE(l.addGame("My Game", "Z:\\games\\MyGame.EXE"), QString());
    QVERIFY(!l.addGame("", "x").isEmpty());
    QCOMPARE(l.game("my-my-game")["exe"].toString(), QString("mygame.exe"));
    l.setProfile("my-my-game", "favorite", true);
    QCOMPARE(l.games()[0].toMap()["id"].toString(), QString("my-my-game"));
    l.setProfile("cs2", "server", "1.2.3.4");
    Library again;
    QCOMPARE(again.profile("cs2")["server"].toString(), QString("1.2.3.4"));
    again.resetProfile("cs2");
    QCOMPARE(again.profile("cs2")["server"].toString(), QString());

    QSignalSpy started(&again, &Library::started);
    QProcess p;
    p.setProgram("/bin/bash"); p.setArguments({"-c", "exec -a MyGame.exe sleep 20"});
    p.start(); QVERIFY(p.waitForStarted()); QTest::qWait(200);
    again.watch(true);
    QCOMPARE(started.count(), 1);
    QCOMPARE(again.pids("my-my-game").size(), size_t(1));
    p.kill(); p.waitForFinished();
  }

  // Direct only, against a port on this computer: the whole run without root.
  void optimizeWithoutRelays() {
    Store s; Library l;
    for (const auto& r : s.relays()) s.removeRelay(r.toMap()["id"].toString());
    s.setPref("compareSec", 5); s.setPref("useLines", false); s.setPref("wifiPower", false);
    l.setProfile("cs2", "server", "127.0.0.1"); l.setProfile("cs2", "method", "tcp"); l.setProfile("cs2", "port", 9);
    Servers v(&s); Optimizer o(&s, &l, &v);
    QCOMPARE(o.sideBySide(), QVariantMap());
    o.start("cs2");
    QTRY_COMPARE_WITH_TIMEOUT(o.state(), QString("active"), 12000);
    QCOMPARE(o.slot(), 0);
    const auto direct = o.routes()[0].toMap();
    QVERIFY(direct["ping"].toDouble() > 0 && direct["ping"].toDouble() < 20);
    QCOMPARE(direct["loss"].toDouble(), 0.0);
    QTRY_VERIFY_WITH_TIMEOUT(o.series(0).size() >= 3, 6000);
    o.stop();
    QCOMPARE(o.state(), QString("idle"));
    QVERIFY(s.sessions().isEmpty());     // a few seconds are not a result
  }

  // What isn't signed with the right key, or isn't current, is nobody's list.
  void serverListsAreChecked() {
    EVP_PKEY* k = EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519");
    unsigned char raw[32]; size_t n = 32;
    QCOMPARE(EVP_PKEY_get_raw_public_key(k, raw, &n), 1);
    const QByteArray key = QByteArray(reinterpret_cast<char*>(raw), 32).toBase64();
    const auto sign = [k](const QByteArray& payload, const QByteArray& context = "candyroute-servers-v1\n") {
      const QByteArray m = context + payload;
      unsigned char sig[64]; size_t len = 64;
      EVP_MD_CTX* c = EVP_MD_CTX_new();
      EVP_DigestSignInit(c, nullptr, nullptr, nullptr, k);
      EVP_DigestSign(c, sig, &len, reinterpret_cast<const unsigned char*>(m.data()), size_t(m.size()));
      EVP_MD_CTX_free(c);
      return QJsonDocument(QJsonObject{{"payload", QString(payload.toBase64())}, {"sig", QString(QByteArray(reinterpret_cast<char*>(sig), 64).toBase64())}}).toJson();
    };
    const auto now = QDateTime::currentDateTimeUtc();
    const auto list = [&](int v, int serial, int days) { return QJsonDocument(QJsonObject{{"v", v}, {"serial", serial}, {"expires", now.addDays(days).toString(Qt::ISODate)}, {"servers", QJsonArray()}}).toJson(QJsonDocument::Compact); };
    QJsonObject out;
    QCOMPARE(Servers::openList(sign(list(1, 5, 1)), key, 5, now, &out), QString());
    QCOMPARE(out["serial"].toInt(), 5);
    QVERIFY(Servers::openList(sign(list(1, 5, 1)), key, 6, now, &out).contains("older"));
    QVERIFY(Servers::openList(sign(list(1, 5, -1)), key, 0, now, &out).contains("expired"));
    QVERIFY(!Servers::openList(sign(list(2, 5, 1)), key, 0, now, &out).isEmpty());
    QVERIFY(!Servers::openList(sign(list(1, 5, 1), "candyroute-pass-v1\n"), key, 0, now, &out).isEmpty());   // signed for something else
    QVERIFY(!Servers::openList(sign(list(1, 5, 1)), QByteArray(32, 'x').toBase64(), 0, now, &out).isEmpty());
    QVERIFY(!Servers::openList(sign(list(1, 5, 1)), "", 0, now, &out).isEmpty());
    QByteArray changed = sign(list(1, 5, 1));
    const auto at = changed.indexOf("payload") + 30;
    changed[at] = changed[at] == 'A' ? 'B' : 'A';
    QVERIFY(!Servers::openList(changed, key, 0, now, &out).isEmpty());
    for (const QByteArray& junk : {QByteArray(), QByteArray("[]"), QByteArray("{}"), QByteArray("<html>"), QByteArray("{\"payload\":\"====\",\"sig\":\"\"}")}) QVERIFY(!Servers::openList(junk, key, 0, now, &out).isEmpty());
    EVP_PKEY_free(k);
  }

  // Without a signing key in the app there are no servers, and none are made up.
  void noNetworkNoServers() {
    Store s; Servers v(&s);
    QCOMPARE(v.state(), QString("none"));
    QVERIFY(v.list().isEmpty() && v.best().isEmpty() && v.deviceKey().isEmpty() && s.contacts().isEmpty());
    bool asked = false;
    v.prepare([&](const QStringList& ids) { asked = ids.isEmpty(); });
    QVERIFY(asked);
    v.refresh(); v.watch(true); v.watch(false); v.newDevice();
    QCOMPARE(v.state(), QString("none"));
    QVERIFY(!QFile::exists(Store::configDir() + "/device.json"));
  }

  // Only true inside its own AppImage, not in a program that another one started.
  void appImage() {
    qunsetenv("APPIMAGE"); qunsetenv("APPDIR");
    QCOMPARE(Store::appImage(), QString());
    qputenv("APPIMAGE", "/x/Other.AppImage"); qputenv("APPDIR", home_.path().toUtf8());
    QCOMPARE(Store::appImage(), QString());
    qputenv("APPIMAGE", "/x/CandyRoute.AppImage"); qputenv("APPDIR", QCoreApplication::applicationDirPath().toUtf8());
    QCOMPARE(Store::appImage(), QString("/x/CandyRoute.AppImage"));
    qunsetenv("APPIMAGE"); qunsetenv("APPDIR");
  }

  void deviceKeys() {
    const auto a = cr::newDeviceKey(), b = cr::newDeviceKey();
    QVERIFY(cr::validKey(a.secret) && cr::validKey(a.open) && a.secret != b.secret && a.open != a.secret);
    QCOMPARE(cr::openKeyOf(a.secret), a.open);
    QVERIFY(cr::openKeyOf("nonsense").empty() && cr::openKeyOf("").empty());
    // what "wg pubkey" says
    const auto hex = [](const char* h) { return QByteArray::fromHex(h).toBase64().toStdString(); };
    QCOMPARE(cr::openKeyOf(hex("77076d0a7318a57d3c16c17251b26645df4c2f92ebc0992ac177fba51db92c2a")), hex("f8a9535a2d2ff605e8e144d54f4ef5c62313a2055dbb21fddd3fd9c299eb015d"));
  }

  // A login entry has to start exactly this file, whatever its name.
  void atLogin() {
    QCOMPARE(Background::autostartEntry("/a b/Candy.AppImage").split('\n').value(4), QByteArray("Exec=\"/a b/Candy.AppImage\" --tray"));
    QCOMPARE(Background::autostartEntry("/50%/a$b").split('\n').value(4), QByteArray("Exec=\"/50%%/a\\\\$b\" --tray"));
    Store s; Library l; Servers v(&s); Optimizer o(&s, &l, &v); Background b(&s, &l, &o);
    QVERIFY(!b.atLogin() && b.loginHint().isEmpty());
    b.setAtLogin(true); QVERIFY(b.atLogin());
    QFile f(Background::autostartFile()); QVERIFY(f.open(QIODevice::ReadOnly)); QVERIFY(f.readAll().contains(QCoreApplication::applicationFilePath().toUtf8()));
    // Hyprland needs a line of its own, until it is there
    qputenv("XDG_CURRENT_DESKTOP", "Hyprland");
    // unless systemd starts such programs; this computer's own must not answer here
    const QByteArray path = qgetenv("PATH"); const QString bin = home_.path() + "/bin"; QVERIFY(QDir().mkpath(bin));
    const auto systemd = [&](const char* says) { QFile s(bin + "/systemctl"); return s.open(QIODevice::WriteOnly) && s.write(says) > 0 && s.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); };
    qputenv("PATH", bin.toUtf8() + ":" + path);
    QVERIFY(systemd("#!/bin/sh\nexit 0\n")); QVERIFY(b.loginHint().isEmpty());
    QVERIFY(systemd("#!/bin/sh\nexit 3\n"));
    QVERIFY(b.loginHint().contains("hyprland.conf")); QVERIFY(b.loginLine().startsWith("exec-once = "));
    const QString hypr = home_.path() + "/config/hypr"; QVERIFY(QDir().mkpath(hypr));
    QFile c(hypr + "/hyprland.lua"); QVERIFY(c.open(QIODevice::WriteOnly)); c.write("-- empty\n"); c.close();
    QVERIFY(b.loginHint().contains("hyprland.lua")); QVERIFY(b.loginLine().startsWith("hl.on("));
    QVERIFY(c.open(QIODevice::Append)); c.write("-- " + b.loginLine().toUtf8() + "\n"); c.close(); QVERIFY(!b.loginHint().isEmpty());   // commented out
    QVERIFY(c.open(QIODevice::Append)); c.write(b.loginLine().toUtf8() + "\n"); c.close(); QVERIFY(b.loginHint().isEmpty());
    qunsetenv("XDG_CURRENT_DESKTOP"); qputenv("PATH", path);
    b.setAtLogin(false); QVERIFY(!b.atLogin() && !QFile::exists(Background::autostartFile()));
  }

  void onlyOne() {
    qputenv("XDG_RUNTIME_DIR", home_.path().toUtf8());
    Single a; QVERIFY(a.first(false));
    QByteArray token = "none"; a.onCall([&](const QByteArray& t) { token = t; });
    qputenv("XDG_ACTIVATION_TOKEN", "abc");
    bool second = true;
    auto* t = QThread::create([&] { Single b; second = b.first(false); });
    t->start(); QTRY_VERIFY(t->isFinished()); delete t;
    QVERIFY(!second); QTRY_COMPARE(token, QByteArray("abc"));
    { Single c; QVERIFY(!c.first(true)); }
    a.letGo();
    { Single d; QVERIFY(d.first(false)); }
    qunsetenv("XDG_ACTIVATION_TOKEN");
  }

  void privacyChoices() {
    Store s;
    const int had = int(s.sessions().size());
    s.setPref("history", false); s.addSession({{"game", "x"}});
    QCOMPARE(int(s.sessions().size()), had);
    s.setPref("history", true);
    s.setPref("servers", "country:DE; rm"); QCOMPARE(s.prefs()["servers"].toString(), QString("auto"));
    s.setPref("servers", "country:DE"); QCOMPARE(s.prefs()["servers"].toString(), QString("country:DE"));
    s.setPref("gameDns", "elsewhere"); QCOMPARE(s.prefs()["gameDns"].toString(), QString("system"));
    s.contacted("a.example", "why"); s.contacted("a.example", "why"); s.contacted("a.example", "else");
    QCOMPARE(s.contacts().size(), 2); QCOMPARE(s.contacts()[0].toMap()["times"].toInt(), 2);
    s.setPref("servers", "auto");
    // deleting the log deletes the files too
    const QString log = Store::dataDir() + "/candyroute.log";
    s.note("something"); QVERIFY(QFile::exists(log)); QVERIFY(QFile::copy(log, log + ".1") || QFile::exists(log + ".1"));
    s.clearLog(); QVERIFY(!QFile::exists(log) && !QFile::exists(log + ".1") && s.log().isEmpty());
  }

  // Each launcher leaves its own marks. They must lead to the right game, all of its processes, and nothing else.
  void launchers() {
    const QString home = home_.path(), apps = home + "/.local/share/Steam/steamapps";
    const auto write = [&](const QString& path, const QByteArray& text) { QDir().mkpath(QFileInfo(path).path()); QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(text); };
    write(apps + "/appmanifest_77.acf", "\"AppState\"\n{\n\t\"appid\"\t\t\"77\"\n\t\"name\"\t\t\"Tiny Arena\"\n\t\"installdir\"\t\t\"Tiny Arena\"\n}\n");
    write(home + "/config/heroic/legendaryConfig/legendary/installed.json", "{\"Sugar\": {\"title\": \"Rocket League®\", \"install_path\": \"/games/rl\"}, \"Plum\": {\"title\": \"Plum Quest\", \"install_path\": \"/games/plum\"}}");
    write(home + "/config/heroic/gog_store/installed.json", "{\"installed\": [{\"appName\": \"1207\", \"install_path\": \"/games/Old Duel\", \"is_dlc\": false}]}");
    write(home + "/config/lutris/games/candy-duel-1700000000.yml", "game:\n  exe: /games/duel/drive_c/Duel/duel.exe\n  prefix: /games/duel\n");
    Library l;
    QCOMPARE(l.game("rocket-league")["from"].toString(), QString("Epic, in Heroic"));      // the one on the list, not a second one
    QVERIFY(l.game("heroic-Sugar").isEmpty());
    QCOMPARE(l.game("heroic-Plum")["name"].toString(), QString("Plum Quest"));
    QCOMPARE(l.game("heroic-1207")["name"].toString(), QString("Old Duel"));
    QCOMPARE(l.game("lutris-candy-duel")["name"].toString(), QString("Candy Duel"));

    struct Case { const char* env; const char* args; QString game; };
    for (const Case& c : {Case{"SteamAppId=77", "-c 'exec -a anything sleep 30'", "steam-77"}, {"A=1", "-c 'exec -a reaper sleep 30' x SteamLaunch AppId=77", ""}, {"HEROIC_APP_NAME=Plum", "-c 'exec -a x sleep 30'", "heroic-Plum"},
                          {"LUTRIS_GAME_UUID=1 GAME_NAME='Candy Duel'", "-c 'exec -a x sleep 30'", "lutris-candy-duel"}, {"A=1", "-c 'exec -a /games/duel/drive_c/Duel/duel.exe sleep 30'", "lutris-candy-duel"}, {"WINEPREFIX=/games/duel", "-c \"exec -a 'C:\\\\Duel\\\\duel.exe' sleep 30\"", "lutris-candy-duel"},
                          {"A=1", "-c \"exec -a 'Z:\\\\games\\\\plum\\\\bin\\\\p.exe' sleep 30\"", "heroic-Plum"}, {"GAME_NAME='Candy Duel'", "-c 'exec -a x sleep 30'", ""}, {"SteamAppId=78", "-c 'exec -a RocketLeague.exe sleep 30'", ""},
                          {"SteamAppId=77", "-c 'exec -a steamwebhelper sleep 30'", ""}, {"A=1", "-c 'exec -a /games/plumtree/x sleep 30'", ""}}) {
      QProcess p;
      p.start("/bin/sh", {"-c", QString("exec env %1 /bin/bash %2").arg(c.env, c.args)});
      QVERIFY(p.waitForStarted()); QTest::qWait(150);
      QString found;
      for (const char* id : {"steam-77", "heroic-Plum", "lutris-candy-duel", "heroic-1207"}) if (!l.pids(id).empty()) found += id;
      p.kill(); p.waitForFinished();
      QVERIFY2(found == c.game, qPrintable(QString("%1 %2 is %3").arg(c.env, c.args, found)));
    }
  }

  // Until something is connected and proven, nothing may say so.
  void selecting() {
    Store s; Library l;
    for (const auto& r : s.relays()) s.removeRelay(r.toMap()["id"].toString());
    s.setPref("game", ""); s.setPref("compareSec", 5); s.setPref("useLines", false); s.setPref("wifiPower", false);
    for (const char* id : {"cs2", "dota2"}) for (const auto& [k, v] : QVariantMap{{"server", "127.0.0.1"}, {"method", "tcp"}, {"port", 9}}.asKeyValueRange()) l.setProfile(id, k, v);
    Servers v(&s); Optimizer o(&s, &l, &v);
    QStringList seen;
    connect(&o, &Optimizer::stateChanged, this, [&] { seen << o.phase(); });
    QCOMPARE(o.phase(), QString("selecting"));
    QCOMPARE(o.area(), QString("EU"));
    QVERIFY(!o.select("no-such-game"));
    QVERIFY(o.select("cs2"));
    QCOMPARE(s.prefs()["game"].toString(), QString("cs2"));
    QVERIFY(o.select("dota2"));                                            // changed at once, while the first is still measured
    QTRY_COMPARE_WITH_TIMEOUT(o.phase(), QString("none"), 15000);
    QCOMPARE(o.game(), QString("dota2"));
    for (const char* p : {"ready", "waiting", "optimized", "preparing"}) QVERIFY(!seen.contains(p));
    QVERIFY(o.relay().isEmpty() && o.step() == 0);
    o.setArea("AS"); QCOMPARE(l.profile("dota2")["area"].toString(), QString("AS")); QCOMPARE(o.area(), QString("AS"));
    o.setArea("EU"); QCOMPARE(l.profile("dota2")["area"].toString(), QString());
    o.stop();
    QCOMPARE(o.phase(), QString("disconnected"));
    s.setPref("autoRoute", false);
    QVERIFY(o.select("cs2")); QCOMPARE(o.state(), QString("idle"));        // the old way: only chosen
    s.setPref("autoRoute", true); s.setPref("relayArea", "Mars"); QCOMPARE(s.prefs()["relayArea"].toString(), QString("EU"));
    for (const auto& [c, a] : {std::pair{"DE", "EU"}, {"GB", "EU"}, {"PL", "EU"}, {"US", "NA"}, {"BR", "SA"}, {"AE", "ME"}, {"JP", "AS"}, {"AU", "OC"}, {"ZA", "AF"}}) QCOMPARE(Servers::areaOf(c), QString(a));
  }

  void nothingAnswers() {
    Store s; Library l;
    { // a picked game waits for the internet to come back
      l.setProfile("dota2", "server", "no-such-host.invalid");
      Servers v(&s); Optimizer o(&s, &l, &v);
      QVERIFY(o.select("dota2"));
      QTRY_COMPARE_WITH_TIMEOUT(o.phase(), QString("reconnecting"), 15000);
      o.stop(); QCOMPARE(o.state(), QString("idle"));
    }
    s.setPref("autoRoute", false);
    l.setProfile("cs2", "server", "no-such-host.invalid");
    Servers v(&s); Optimizer o(&s, &l, &v);
    o.start("cs2");
    QTRY_COMPARE_WITH_TIMEOUT(o.state(), QString("idle"), 15000);
    QVERIFY(!o.problem().isEmpty());
    QVERIFY(o.routes().isEmpty() || o.routes()[0].toMap()["ping"].isNull());   // a dash, not a number
  }
};

QTEST_MAIN(TestApp)
#include "test_app.moc"
