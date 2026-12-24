// SPDX-License-Identifier: GPL-3.0-or-later
#include "library.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

#include "store.h"

namespace {

QString steamRoot() {
  for (const char* p : {"/.local/share/Steam", "/.steam/steam", "/.var/app/com.valvesoftware.Steam/.local/share/Steam", "/snap/steam/common/.local/share/Steam"})
    if (QFileInfo::exists(QDir::homePath() + p + "/steamapps")) return QDir::homePath() + p;
  return {};
}

// "key" "value" pairs of Valve's text format; nesting doesn't matter here.
QList<QPair<QString, QString>> vdf(const QString& path) {
  static const QRegularExpression re("\"([^\"]+)\"\\s+\"((?:[^\"\\\\]|\\\\.)*)\"");
  QList<QPair<QString, QString>> out;
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly) || f.size() > (4 << 20)) return out;
  for (auto it = re.globalMatch(QString::fromUtf8(f.readAll())); it.hasNext();) {
    const auto m = it.next();
    out << qMakePair(m.captured(1).toLower(), m.captured(2).replace("\\\\", "\\"));
  }
  return out;
}

QString cover(const QString& root, int app) {
  if (root.isEmpty() || !app) return {};
  const QString dir = root + "/appcache/librarycache/";
  for (const QString& p : {QStringLiteral("%1/library_600x900.jpg"), QStringLiteral("%1_library_600x900.jpg")})
    if (const QString f = dir + p.arg(app); QFileInfo::exists(f)) return QUrl::fromLocalFile(f).toString();
  for (const auto& sub : QDir(dir + QString::number(app)).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
    if (QFileInfo::exists(sub.filePath() + "/library_600x900.jpg")) return QUrl::fromLocalFile(sub.filePath() + "/library_600x900.jpg").toString();
  return {};
}

// The same game in two shops: "Rocket League®" and "Rocket League"
QString plain(const QString& name) {
  QString out;
  for (const QChar c : name.toLower().normalized(QString::NormalizationForm_KD)) if (c.isLetterOrNumber() && c != QChar(0x2122)) out += c;
  return out;
}

const QVariantMap kProfile = {{"area", ""}, {"region", ""}, {"server", ""}, {"method", "auto"}, {"port", 443}, {"route", "auto"}, {"autoSwitch", true}, {"favorite", false}};

}  // namespace

Library::Library(QObject* parent) : QObject(parent) {
  regions_ = Store::readJson(":/data/regions.json").toArray().toVariantList();
  const auto saved = Store::readJson(Store::configDir() + "/profiles.json").toObject();
  for (auto it = saved.begin(); it != saved.end(); ++it) profiles_[it.key()] = it.value().toObject().toVariantMap();
  rescan();
  timer_.setInterval(3000);
  connect(&timer_, &QTimer::timeout, this, &Library::tick);
}

void Library::rescan() {
  list_.clear();
  QSet<QString> ids;
  QHash<int, int> bySteam;
  const auto load = [&](const QString& path, bool custom) {
    for (const auto& v : Store::readJson(path).toArray()) {
      const auto o = v.toObject();
      Game g;
      g.id = o["id"].toString(); g.name = o["name"].toString(); g.note = o["note"].toString(); g.steam = o["steam"].toInt(); g.args = o["args"].toString();
      for (const auto& e : o["exe"].toArray()) g.exe << e.toString().toLower();
      g.custom = custom;
      if (g.id.isEmpty() || g.name.isEmpty() || ids.contains(g.id)) continue;
      ids << g.id;
      if (g.steam) bySteam[g.steam] = int(list_.size());
      list_ << g;
    }
  };
  load(":/data/games.json", false);
  load(Store::configDir() + "/games.json", true);

  const QString root = steamRoot();
  if (!root.isEmpty()) {
    QStringList dirs{root + "/steamapps"};
    for (const auto& [k, v] : vdf(root + "/steamapps/libraryfolders.vdf"))
      if (k == "path" && !dirs.contains(v + "/steamapps")) dirs << v + "/steamapps";
    static const QRegularExpression tool("^(Proton|Steam Linux Runtime|Steamworks)");
    for (const QString& d : dirs)
      for (const QString& f : QDir(d).entryList({"appmanifest_*.acf"}, QDir::Files)) {
        int app = 0;
        QString name, folder;
        for (const auto& [k, v] : vdf(d + "/" + f)) {
          if (k == "appid" && !app) app = v.toInt();
          if (k == "name" && name.isEmpty()) name = v;
          if (k == "installdir" && folder.isEmpty()) folder = v;
        }
        if (!app || name.isEmpty() || tool.match(name).hasMatch()) continue;
        const QString dir = folder.isEmpty() ? QString() : QDir::cleanPath(d + "/common/" + folder).toLower();
        if (bySteam.contains(app)) { auto& g = list_[bySteam[app]]; g.installed = true; g.from = "Steam"; if (!dir.isEmpty()) g.dirs << dir; continue; }
        Game g;
        g.id = "steam-" + QString::number(app); g.name = name; g.steam = app; g.installed = true; g.from = "Steam";
        if (!dir.isEmpty()) g.dirs << dir;
        if (ids.contains(g.id)) continue;
        ids << g.id;
        bySteam[app] = int(list_.size());
        list_ << g;
      }
  }
  scanHeroic();
  scanLutris();
  build();
}

// A game a launcher has: one that is in the list already, or a new one.
void Library::addInstalled(const QString& id, const QString& name, const QString& from, const std::function<void(Game&)>& fill) {
  const QString key = plain(name);
  if (key.isEmpty()) return;
  Game* g = nullptr;
  for (auto& x : list_) if (x.id == id || plain(x.name) == key) { g = &x; break; }
  if (!g) { list_ << Game{}; g = &list_.last(); g->id = id; g->name = name.left(80); }
  g->installed = true;
  if (g->from.isEmpty()) g->from = from;
  fill(*g);
}

void Library::scanHeroic() {
  for (const QString& root : {QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/heroic", QDir::homePath() + "/.var/app/com.heroicgameslauncher.hgl/config/heroic"}) {
    if (!QFileInfo::exists(root)) continue;
    const auto add = [this](const QString& app, const QString& name, const QString& dir, const QString& shop) {
      if (app.isEmpty() || name.isEmpty()) return;
      addInstalled("heroic-" + app, name, shop, [&](Game& g) { g.heroic = app; if (dir.count('/') > 1 && !dir.startsWith("/usr/") && QDir::cleanPath(dir) != QDir::homePath()) g.dirs << QDir::cleanPath(dir).toLower(); });   // never a folder that holds everything
    };
    const auto epic = Store::readJson(root + "/legendaryConfig/legendary/installed.json").toObject();
    for (auto it = epic.begin(); it != epic.end(); ++it) add(it.key(), it->toObject()["title"].toString(), it->toObject()["install_path"].toString(), "Epic, in Heroic");
    // GOG and Amazon keep the names somewhere else
    QHash<QString, QString> names;
    for (const auto& v : Store::readJson(root + "/store_cache/gog_library.json").toObject()["games"].toArray()) names[v.toObject()["app_name"].toString()] = v.toObject()["title"].toString();
    for (const auto& v : Store::readJson(root + "/nile_config/nile/library.json").toArray()) names[v.toObject()["product"].toObject()["id"].toString()] = v.toObject()["product"].toObject()["title"].toString();
    const auto named = [&names](const QString& app, const QString& dir) { return names.value(app).isEmpty() ? QFileInfo(QDir::cleanPath(dir)).fileName() : names.value(app); };
    for (const auto& v : Store::readJson(root + "/gog_store/installed.json").toObject()["installed"].toArray()) {
      const auto o = v.toObject();
      if (!o["is_dlc"].toBool()) add(o["appName"].toString(), named(o["appName"].toString(), o["install_path"].toString()), o["install_path"].toString(), "GOG, in Heroic");
    }
    for (const auto& v : Store::readJson(root + "/nile_config/nile/installed.json").toArray()) add(v.toObject()["id"].toString(), named(v.toObject()["id"].toString(), v.toObject()["path"].toString()), v.toObject()["path"].toString(), "Amazon, in Heroic");
    for (const auto& v : Store::readJson(root + "/sideload_apps/library.json").toObject()["games"].toArray()) {
      const auto o = v.toObject();
      const QString exe = QDir::cleanPath(o["install"].toObject()["executable"].toString()).toLower();
      if (o["is_installed"].toBool() && !o["app_name"].toString().isEmpty()) addInstalled("heroic-" + o["app_name"].toString(), o["title"].toString(), "Heroic", [&](Game& g) { g.heroic = o["app_name"].toString(); if (exe.startsWith('/')) g.files << exe; });
    }
  }
}

// One file per game, "<name>-<number>.yml", which says what to start.
void Library::scanLutris() {
  static const QRegularExpression file("^(.+)-\\d+\\.yml$"), exe("^  exe:\\s*(.+?)\\s*$", QRegularExpression::MultilineOption);
  QSet<QString> seen;
  for (const QString& dir : {QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/lutris/games", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lutris/games",
                             QDir::homePath() + "/.var/app/net.lutris.Lutris/config/lutris/games", QDir::homePath() + "/.var/app/net.lutris.Lutris/data/lutris/games"})
    for (const QFileInfo& i : QDir(dir).entryInfoList({"*.yml"}, QDir::Files)) {
      const QString slug = file.match(i.fileName()).captured(1);
      QFile f(i.filePath());
      if (slug.isEmpty() || seen.contains(slug) || i.size() > (1 << 20) || !f.open(QIODevice::ReadOnly)) continue;
      seen << slug;
      QString path = exe.match(QString::fromUtf8(f.readAll())).captured(1);
      if (path.size() > 1 && (path[0] == '"' || path[0] == '\'') && path.back() == path[0]) path = path.mid(1, path.size() - 2);
      QStringList words = slug.split('-', Qt::SkipEmptyParts);
      for (QString& w : words) w[0] = w[0].toUpper();
      addInstalled("lutris-" + slug, words.join(' '), "Lutris", [&](Game& g) { if (path.startsWith('/')) g.files << QDir::cleanPath(path).toLower(); });
    }
}

void Library::build() {
  games_.clear();
  const QString root = steamRoot();
  QList<Game> sorted = list_;
  const auto rank = [this](const Game& g) { return profiles_.value(g.id).value("favorite").toBool() ? 0 : g.installed || g.custom ? 1 : 2; };
  std::stable_sort(sorted.begin(), sorted.end(), [&](const Game& a, const Game& b) {
    const int x = rank(a), y = rank(b);
    return x != y ? x < y : a.name.compare(b.name, Qt::CaseInsensitive) < 0;
  });
  for (const Game& g : sorted)
    games_ << QVariantMap{{"id", g.id}, {"name", g.name}, {"note", g.note}, {"steam", g.steam}, {"installed", g.installed}, {"from", g.from}, {"custom", g.custom},
                          {"cover", g.installed ? cover(root, g.steam) : QString()}, {"favorite", rank(g) == 0}, {"exe", g.exe.join(", ")}};
  emit gamesChanged();
}

QVariantMap Library::game(const QString& id) const {
  for (const auto& g : games_)
    if (g.toMap().value("id") == id) return g.toMap();
  return {};
}

QVariantMap Library::profile(const QString& id) const {
  QVariantMap p = kProfile;
  p.insert(profiles_.value(id));
  return p;
}

void Library::setProfile(const QString& id, const QString& key, const QVariant& value) {
  if (id.isEmpty() || !kProfile.contains(key) || profile(id).value(key) == value) return;
  profiles_[id][key] = value;
  if (value == kProfile.value(key)) profiles_[id].remove(key);
  QJsonObject o;
  for (auto it = profiles_.begin(); it != profiles_.end(); ++it)
    if (!it->isEmpty()) o[it.key()] = QJsonObject::fromVariantMap(*it);
  Store::writeJson(Store::configDir() + "/profiles.json", o);
  build();
}

void Library::resetProfile(const QString& id) {
  const auto keep = profiles_.value(id).value("favorite").toBool();
  for (const QString& k : kProfile.keys()) if (k != "favorite") setProfile(id, k, kProfile.value(k));
  setProfile(id, "favorite", keep);
}

QString Library::addGame(const QString& name, const QString& executable) {
  const QString n = name.simplified().left(60), e = QFileInfo(executable.trimmed().replace('\\', '/')).fileName().toLower();
  if (n.isEmpty()) return tr("Give the game a name.");
  if (e.isEmpty()) return tr("Pick the program the game runs as.");
  const QString path = Store::configDir() + "/games.json";
  auto mine = Store::readJson(path).toArray();
  QString id = "my-" + QString(n).toLower().replace(QRegularExpression("[^a-z0-9]+"), "-"), unique = id;
  const auto taken = [this](const QString& x) { return std::any_of(list_.begin(), list_.end(), [&](const Game& g) { return g.id == x; }); };
  for (int i = 2; taken(unique); ++i) unique = id + "-" + QString::number(i);
  mine << QJsonObject{{"id", unique}, {"name", n}, {"exe", QJsonArray{e}}};
  if (!Store::writeJson(path, mine)) return tr("The game couldn't be saved.");
  rescan();
  return {};
}

void Library::removeGame(const QString& id) {
  const QString path = Store::configDir() + "/games.json";
  auto mine = Store::readJson(path).toArray();
  for (int i = int(mine.size()) - 1; i >= 0; --i) if (mine[i].toObject()["id"].toString() == id) mine.removeAt(i);
  Store::writeJson(path, mine);
  rescan();
}

QVariantList Library::runningPrograms() const {
  static const QRegularExpression boring("^(systemd|dbus|pipewire|wireplumber|xdg-|gvfs|at-spi|bash|zsh|fish|sh|sleep|kwin|plasma|gnome-|kworker|ssh-agent|gpg-agent|xwayland|hyprland|waybar|candyroute|services\\.exe|"
                                         "winedevice\\.exe|explorer\\.exe|svchost\\.exe|plugplay\\.exe|rpcss\\.exe|wineserver|tabtip\\.exe|conhost\\.exe|steamwebhelper|\\(sd-pam\\))");
  cr::ProcScanner s;
  QStringList names;
  for (const auto& p : s.scan())
    if (!p.names.empty())
      if (const QString n = QString::fromStdString(p.names.back()); !boring.match(n).hasMatch() && !names.contains(n)) names << n;
  // .exe first: under Linux those are nearly always games
  std::sort(names.begin(), names.end(), [](const QString& a, const QString& b) { const bool x = a.endsWith(".exe"), y = b.endsWith(".exe"); return x != y ? x : a < b; });
  QVariantList out;
  for (const auto& n : names) out << QVariantMap{{"id", n}, {"text", n}};
  return out;
}

QString Library::launch(const QString& id) const {
  const int app = game(id).value("steam").toInt();
  if (!app) return tr("Start the game from its launcher; CandyRoute notices it.");
  return QDesktopServices::openUrl(QUrl("steam://rungameid/" + QString::number(app))) ? QString() : tr("Steam couldn't be opened.");
}

QString Library::regionHost(const QString& id) const {
  for (const auto& r : regions_) if (r.toMap()["id"] == id) return r.toMap()["host"].toString();
  return {};
}
QString Library::regionName(const QString& id) const {
  for (const auto& r : regions_) if (r.toMap()["id"] == id) return r.toMap()["text"].toString();
  return {};
}

bool Library::isGame(const Game& g, const cr::Proc& p) const {
  if (cr::isLauncher(p) || cr::isWinePart(p)) return false;
  if (g.steam && p.steamApp == g.steam) return true;
  if (p.steamApp && g.steam) return false;                       // Steam says it is another game
  if (!g.heroic.isEmpty() && p.heroic == g.heroic.toStdString()) return true;
  if (!p.title.empty() && plain(QString::fromStdString(p.title)) == plain(g.name)) return true;
  for (const QString& d : g.dirs) {
    const std::string dir = d.toStdString();
    if (p.install == dir || std::any_of(p.paths.begin(), p.paths.end(), [&](const std::string& x) { return x.size() > dir.size() && x.compare(0, dir.size(), dir) == 0 && x[dir.size()] == '/'; })) return true;
  }
  if (std::any_of(p.paths.begin(), p.paths.end(), [&](const std::string& x) { return g.files.contains(QString::fromStdString(x)); })) return true;
  if (!g.args.isEmpty() && p.cmdline.find(g.args.toStdString()) != std::string::npos) return true;
  return std::any_of(p.names.begin(), p.names.end(), [&](const std::string& n) { return g.exe.contains(QString::fromStdString(n)); });
}

std::vector<int> Library::pids(const QString& id) {
  for (const Game& g : list_)
    if (g.id == id) {
      std::vector<int> found;
      const auto& all = scanner_.scan();
      for (const auto& p : all) if (isGame(g, p)) found.push_back(p.pid);
      return cr::wholeGame(all, found);
    }
  return {};
}

void Library::watch(bool on) {
  if (on == timer_.isActive()) return;
  if (on) { timer_.start(); tick(); } else timer_.stop();
}

void Library::tick() {
  QStringList now;
  const auto& procs = scanner_.scan();
  for (const Game& g : list_)
    if (std::any_of(procs.begin(), procs.end(), [&](const auto& p) { return isGame(g, p); })) now << g.id;
  if (now == running_) return;
  const QStringList before = running_;
  running_ = now;
  emit runningChanged();
  for (const QString& id : now) if (!before.contains(id)) emit started(id);
}
