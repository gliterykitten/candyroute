// SPDX-License-Identifier: GPL-3.0-or-later
#include "store.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

namespace {
const QVariantMap kDefaults = {
    {"page", "dashboard"}, {"game", ""}, {"window", ""}, {"uiSize", 100}, {"region", "eu-central-1"},
    {"compareSec", 10}, {"probeRate", 1}, {"autoSwitch", true}, {"minGainMs", 5}, {"minGainPct", 8},
    {"holdSec", 15}, {"cooldownSec", 60}, {"useLines", true}, {"wifiPower", true}, {"autoStart", false},
    {"autoRoute", true}, {"relayArea", "EU"}, {"stopOnExit", true}, {"afterGame", "keep"}, {"strict", false},
    {"closeToTray", true}, {"minimizeToTray", true}, {"trayTold", false},
    {"servers", "auto"}, {"serverAlways", false}, {"serverCheck", "start"}, {"gameDns", "system"}, {"history", true},
    {"folded", ""}, {"sliderBubble", true}, {"wheelStep", "normal"}, {"fineFactor", 5}, {"doubleClickReset", true}};
const QStringList kOwn = {"page", "game", "window", "uiSize", "folded", "sliderBubble", "wheelStep", "fineFactor", "doubleClickReset", "closeToTray", "minimizeToTray", "trayTold"};   // not about the network
constexpr int kMaxSessions = 300, kMaxLog = 400;

// A saved value of the wrong type or a silly size must not break anything.
QVariant checked(const QString& key, const QVariant& v) {
  const QVariant def = kDefaults.value(key);
  if (!def.isValid()) return {};
  if (def.typeId() == QMetaType::Bool) return v.typeId() == QMetaType::Bool ? v : QVariant();
  if (def.typeId() == QMetaType::Int) {
    static const QHash<QString, QPair<int, int>> range = {{"uiSize", {80, 200}}, {"compareSec", {5, 60}}, {"probeRate", {1, 5}}, {"minGainMs", {1, 100}},
                                                          {"minGainPct", {0, 80}}, {"holdSec", {5, 120}}, {"cooldownSec", {10, 600}}, {"fineFactor", {5, 10}}};
    bool ok = false;
    const double n = v.toDouble(&ok);
    const auto r = range.value(key);
    return ok ? QVariant(int(qBound(double(r.first), n, double(r.second)))) : QVariant();
  }
  if (key == "wheelStep" && !QStringList{"fine", "normal", "coarse"}.contains(v.toString())) return {};
  if (key == "serverCheck" && !QStringList{"start", "manual"}.contains(v.toString())) return {};
  if (key == "gameDns" && !QStringList{"system", "route"}.contains(v.toString())) return {};
  if (key == "afterGame" && !QStringList{"keep", "stop"}.contains(v.toString())) return {};
  if (key == "relayArea" && !QStringList{"auto", "EU", "NA", "SA", "AS", "OC", "ME", "AF"}.contains(v.toString())) return {};
  if (key == "servers") { static const QRegularExpression ok("^(auto|off|country:[A-Z]{2}|server:[a-z0-9-]{1,32})$"); if (!ok.match(v.toString()).hasMatch()) return {}; }
  return v.toString().left(200);
}
}  // namespace

QString Store::configDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/candyroute"; }
QString Store::dataDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/candyroute"; }

bool Store::writeJson(const QString& path, const QJsonValue& v, bool secret) {
  QDir().mkpath(QFileInfo(path).path());
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly)) return false;
  if (secret) f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  f.write((v.isArray() ? QJsonDocument(v.toArray()) : QJsonDocument(v.toObject())).toJson());
  return f.commit();
}

QJsonValue Store::readJson(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly) || f.size() > (32 << 20)) return {};
  const auto d = QJsonDocument::fromJson(f.readAll());
  return d.isArray() ? QJsonValue(d.array()) : QJsonValue(d.object());
}

Store::Store(QObject* parent) : QObject(parent), prefs_(kDefaults) {
  const auto saved = readJson(configDir() + "/settings.json").toObject();
  for (auto it = saved.begin(); it != saved.end(); ++it)
    if (const QVariant v = checked(it.key(), it.value().toVariant()); v.isValid()) prefs_[it.key()] = v;
  relays_ = readJson(configDir() + "/relays.json").toArray();
  sessions_ = readJson(dataDir() + "/sessions.json").toArray().toVariantList();
  sizeAtStart_ = prefs_["uiSize"].toInt();
  save_.setSingleShot(true);
  save_.setInterval(400);
  connect(&save_, &QTimer::timeout, this, [this] { writeJson(configDir() + "/settings.json", QJsonObject::fromVariantMap(prefs_)); });
}

Store::~Store() {
  if (save_.isActive()) writeJson(configDir() + "/settings.json", QJsonObject::fromVariantMap(prefs_));
}

void Store::setPref(const QString& key, const QVariant& value) {
  const QVariant v = checked(key, value);
  if (!v.isValid() || prefs_.value(key) == v) return;
  prefs_[key] = v;
  save_.start();
  emit prefsChanged();
}

void Store::resetPrefs() {
  for (auto it = kDefaults.begin(); it != kDefaults.end(); ++it) if (!kOwn.contains(it.key())) prefs_[it.key()] = it.value();
  save_.start();
  emit prefsChanged();
}

QString Store::appImage() {
  // programs started from another AppImage inherit its variables, so look where this one really is
  const QString file = qEnvironmentVariable("APPIMAGE"), dir = qEnvironmentVariable("APPDIR");
  return !file.isEmpty() && !dir.isEmpty() && QCoreApplication::applicationFilePath().startsWith(QDir(dir).canonicalPath() + "/") ? file : QString();
}

QUrl Store::saveAs(const QString& name) const {
  const QFileInfo f(QDir::homePath() + "/" + name);
  QString path = f.filePath();
  for (int i = 2; QFileInfo::exists(path) && i < 1000; ++i) path = f.path() + "/" + f.completeBaseName() + QString(" %1.").arg(i) + f.suffix();
  return QUrl::fromLocalFile(path);
}

void Store::restart() {
  if (save_.isActive()) { save_.stop(); writeJson(configDir() + "/settings.json", QJsonObject::fromVariantMap(prefs_)); }
  // the new window sets its own size; this one's must not be passed on
  auto env = QProcessEnvironment::systemEnvironment();
  if (sizeAtStart_ != 100) env.remove("QT_SCALE_FACTOR");
  emit restarting();
  QProcess p;
  p.setProgram(appImage().isEmpty() ? QCoreApplication::applicationFilePath() : appImage());   // an AppImage's inside goes away with it
  p.setProcessEnvironment(env);
  if (p.startDetached()) QCoreApplication::quit();
  else say(tr("CandyRoute couldn't start again by itself. Close and open it."));
}

// ---- relays --------------------------------------------------------------

QVariantList Store::relays() const {
  QVariantList out;
  for (const auto& v : relays_) {
    const auto o = v.toObject();
    cr::WgConf c;
    const bool ok = cr::parseWgConf(o["conf"].toString().toStdString(), &c).empty();
    out << QVariantMap{{"id", o["id"].toString()}, {"name", o["name"].toString()}, {"enabled", o["enabled"].toBool(true)},
                       {"endpoint", ok ? QString::fromStdString(c.endpointHost) : tr("unreadable")}};
  }
  return out;
}

void Store::saveRelays() {
  if (!writeJson(configDir() + "/relays.json", relays_, true)) say(tr("Your relays couldn't be saved."));   // holds private keys
  emit relaysChanged();
}

QString Store::addRelay(const QString& name, const QString& conf) {
  cr::WgConf c;
  if (const auto e = cr::parseWgConf(conf.toStdString(), &c); !e.empty()) return QString::fromStdString(e);
  if (relays_.size() >= 10) return tr("Ten relays are the most CandyRoute can compare at once.");
  for (const auto& v : relays_)
    if (v.toObject()["conf"].toString() == conf) return tr("This relay is already in the list.");
  const QString n = name.simplified().left(40);
  relays_ << QJsonObject{{"id", QUuid::createUuid().toString(QUuid::Id128).left(12)}, {"name", n.isEmpty() ? QString::fromStdString(c.endpointHost).left(40) : n}, {"enabled", true}, {"conf", conf}};
  saveRelays();
  return {};
}

QString Store::addRelayFile(const QUrl& file) {
  QFile f(file.toLocalFile());
  if (!f.open(QIODevice::ReadOnly) || f.size() > 65536) return tr("That file can't be read.");
  return addRelay(QFileInfo(f).completeBaseName(), QString::fromUtf8(f.readAll()));
}

void Store::editRelay(const QString& id, const QVariantMap& changes) {
  for (int i = 0; i < relays_.size(); ++i) {
    auto o = relays_[i].toObject();
    if (o["id"].toString() != id) continue;
    if (const QString n = changes.value("name").toString().simplified().left(40); !n.isEmpty()) o["name"] = n;
    if (changes.contains("enabled")) o["enabled"] = changes["enabled"].toBool();
    relays_[i] = o;
    saveRelays();
    return;
  }
}

void Store::removeRelay(const QString& id) {
  for (int i = 0; i < relays_.size(); ++i)
    if (relays_[i].toObject()["id"].toString() == id) { relays_.removeAt(i); saveRelays(); return; }
}

QList<Store::Relay> Store::enabledRelays() const {
  QList<Relay> out;
  for (const auto& v : relays_) {
    const auto o = v.toObject();
    Relay r{o["id"].toString(), o["name"].toString(), {}};
    if (o["enabled"].toBool(true) && cr::parseWgConf(o["conf"].toString().toStdString(), &r.conf).empty()) out << r;
  }
  return out;
}

// ---- sessions and the log --------------------------------------------------

void Store::clearLog() {
  log_.clear();
  for (const char* end : {"", ".1"}) QFile::remove(dataDir() + "/candyroute.log" + end);
  emit logChanged();
}

void Store::contacted(const QString& host, const QString& why) {
  for (auto& v : contacts_) if (auto m = v.toMap(); m["host"] == host && m["why"] == why) { m["times"] = m["times"].toInt() + 1; v = m; emit contactsChanged(); return; }
  if (contacts_.size() >= 200) contacts_.removeFirst();
  contacts_ << QVariantMap{{"host", host}, {"why", why}, {"times", 1}};
  emit contactsChanged();
}

void Store::addSession(const QVariantMap& s) {
  if (!prefs_["history"].toBool()) return;
  sessions_.prepend(s);
  while (sessions_.size() > kMaxSessions) sessions_.removeLast();
  writeJson(dataDir() + "/sessions.json", QJsonArray::fromVariantList(sessions_));
  emit sessionsChanged();
}

void Store::clearSessions() {
  sessions_.clear();
  writeJson(dataDir() + "/sessions.json", QJsonArray());
  emit sessionsChanged();
}

QString Store::exportSessions(const QUrl& file) const {
  QSaveFile f(file.toLocalFile());
  if (!f.open(QIODevice::WriteOnly)) return tr("The report couldn't be saved there.");
  f.write("start,game,minutes,server,measured_to,route,switches,direct_ping_ms,direct_jitter_ms,direct_loss_pct,used_ping_ms,used_jitter_ms,used_loss_pct\n");
  const auto num = [](const QVariant& v) { return v.isNull() ? QByteArray() : QByteArray::number(v.toDouble(), 'f', 2); };
  for (const auto& v : sessions_) {
    const auto s = v.toMap(), d = s["direct"].toMap(), u = s["used"].toMap();
    QString name = s["game"].toString(), route = s["route"].toString();
    f.write(s["start"].toString().toUtf8() + ",\"" + name.replace('"', "\"\"").toUtf8() + "\"," + num(s["seconds"].toDouble() / 60) + "," + s["server"].toString().toUtf8() + "," +
            s["targetKind"].toString().toUtf8() + ",\"" + route.replace('"', "\"\"").toUtf8() + "\"," + QByteArray::number(s["switches"].toInt()) + "," + num(d["ping"]) + "," + num(d["jitter"]) + "," +
            num(d["loss"]) + "," + num(u["ping"]) + "," + num(u["jitter"]) + "," + num(u["loss"]) + "\n");
  }
  return f.commit() ? QString() : tr("The report couldn't be saved there.");
}

void Store::note(const QString& text) {
  log_.prepend(QDateTime::currentDateTime().toString("HH:mm:ss") + "  " + text);
  while (log_.size() > kMaxLog) log_.removeLast();
  const QString path = dataDir() + "/candyroute.log";
  QDir().mkpath(dataDir());
  if (QFileInfo(path).size() > (512 << 10)) { QFile::remove(path + ".1"); QFile::rename(path, path + ".1"); }
  QFile f(path);
  if (f.open(QIODevice::Append)) f.write((QDateTime::currentDateTime().toString(Qt::ISODate) + "  " + text + "\n").toUtf8());
  emit logChanged();
}

void Store::say(const QString& text) { note(text); emit toast(text); }
void Store::copy(const QString& text) const { QGuiApplication::clipboard()->setText(text); }
QString Store::readText(const QString& resource) const {
  QFile f(":/" + resource);
  return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
