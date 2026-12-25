// SPDX-License-Identifier: GPL-3.0-or-later
#include "optimizer.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QThreadPool>

#include <unistd.h>

#include <algorithm>
#include <cmath>

#include "core/system.h"
#include "library.h"
#include "store.h"

namespace {

constexpr double kCompareRate = 5;    // probes a second while comparing
const char* const kResolver = "9.9.9.9";   // Quad9, a non-profit that keeps no addresses
constexpr double kSettle = 2;         // seconds a new tunnel gets for its handshake

QVariant number(double v) { return std::isfinite(v) ? QVariant(v) : QVariant(); }

// Runs `work` on a worker thread, then `done(result)` here, unless `owner` is gone.
template <class Work, class Done>
void background(QObject* owner, Work work, Done done) {
  QPointer<QObject> guard(owner);
  QThreadPool::globalInstance()->start([guard, work, done] {
    auto r = work();
    QMetaObject::invokeMethod(qApp, [guard, done, r = std::move(r)] { if (guard) done(r); }, Qt::QueuedConnection);
  });
}

cr::Summary summarize(const std::vector<cr::ProbeResult>& results, int key) {
  cr::Window w(1e9);
  for (const auto& r : results) if (r.key == key) w.add({r.t, r.rtt});
  return w.summary();
}

}  // namespace

QVariantMap Optimizer::numbers(const cr::Summary& s) {
  const int st = cr::stability(s);
  return {{"ping", number(s.median)}, {"jitter", number(s.jitter)}, {"loss", s.sent ? QVariant(s.lossPct) : QVariant()}, {"p95", number(s.p95)},
          {"stability", st < 0 ? QVariant() : QVariant(st)}, {"probes", s.sent}, {"cost", number(cr::cost(s))}};
}

Optimizer::Optimizer(Store* store, Library* library, Servers* servers, QObject* parent) : QObject(parent), store_(store), library_(library), servers_(servers) {
  tick_.setInterval(1000);
  connect(&tick_, &QTimer::timeout, this, &Optimizer::tick);
  connect(library_, &Library::started, this, [this](const QString& id) {
    if (!store_->prefs().value("autoStart").toBool()) return;
    const bool waits = state_ == "active" && !gameSeen_ && !compareOnly_ && id != game_ && !library_->running().contains(game_);   // prepared for another game that isn't running
    if (state_ != "idle" && !waits) return;
    store_->note(tr("%1 started.").arg(library_->game(id).value("name").toString()));
    store_->setPref("game", id);
    if (waits) change(id, tr("Changing to %1.").arg(library_->game(id)["name"].toString())); else start(id);
  });
  // A quick game is in a match a second after its start, and a connection stays
  // on the route it was opened on. So every new process on this computer is a
  // reason to look, for a moment, but never with more than 5 % of a processor.
  watch_.setInterval(100);
  connect(&watch_, &QTimer::timeout, this, [this] {
    const double now = cr::monotonicNow();
    if (gatherAt_ > 0 && now >= gatherAt_) gather();
    if (state_ != "active" || (gameSeen_ && gatherAt_ < 0) || !helperReady_) { watch_.stop(); return; }
    if (const int n = cr::newestPid(); n != newest_) { if (now > watchUntil_ + 2) burst_ = 0; newest_ = n; watchUntil_ = now + 1.5; }
    if (now > watchUntil_ || now < watchNext_) return;
    adopt();
    const double after = cr::monotonicNow();
    watchNext_ = after + std::max(0.09, (++burst_ < 8 ? 2 : 20) * (after - now));       // quick at first, light if programs keep starting
  });
  redo_.setSingleShot(true);
  redo_.setInterval(1200);
  connect(&redo_, &QTimer::timeout, this, &Optimizer::reconsider);
  const auto touched = [this] { servers_->setArea(area()); emit areaChanged(); if (state_ == "idle") look(); else redo_.start(); };
  connect(store_, &Store::prefsChanged, this, touched);
  connect(store_, &Store::relaysChanged, this, touched);
  connect(library_, &Library::gamesChanged, this, touched);
  connect(servers_, &Servers::changed, this, [this] { if (phase_ == "none" && !servers_->best().isEmpty() && !redo_.isActive()) redo_.start(); else if (phase_ == "scanning") emit stateChanged(); });
  servers_->setArea(area());
  look();
}

Optimizer::~Optimizer() {
  prober_.reset();
  if (helper_) {   // closing its input makes it put everything back
    helper_->disconnect(this);
    helper_->closeWriteChannel();
    helper_->waitForFinished(5000);
  }
}

Optimizer::Route* Optimizer::route(int slot) {
  for (auto& r : routes_) if (r.slot == slot) return &r;
  return nullptr;
}

void Optimizer::setState(const QString& s, const QString& status) {
  state_ = s;
  status_ = status;
  look();
  emit stateChanged();
}

QVariantMap Optimizer::target() const {
  if (target_.ip.empty()) return {};
  return {{"text", target_.text}, {"ip", QString::fromStdString(target_.ip)}, {"kind", target_.kind}};
}

QVariantList Optimizer::routes() const {
  QVariantList out;
  for (const auto& r : routes_) {
    auto m = numbers(r.window.summary(state_ == "active" ? 60 : 1e9));
    m.insert({{"slot", r.slot}, {"name", r.name}, {"kind", r.kind}, {"server", r.server}, {"detail", r.detail}, {"ready", r.ready}, {"error", r.error}, {"used", r.slot == slot_ && state_ == "active"}});
    out << m;
  }
  return out;
}

QVariantMap Optimizer::sideBySide() const { return sideBySide_; }

double Optimizer::progress() const {
  if (state_ != "measuring") return state_ == "active" ? 1 : 0;
  return qBound(0.0, (cr::monotonicNow() - phaseStart_) / (kSettle + store_->prefs().value("compareSec").toDouble()), 1.0);
}

QVariantList Optimizer::series(int slot) const {
  QVariantList out;
  for (const auto& r : routes_) if (r.slot == slot) for (const double v : r.series) out << v;
  return out;
}

// ---- start -----------------------------------------------------------------

void Optimizer::start(const QString& game) { if (!game.isEmpty()) begin(game, false); }
void Optimizer::compare() { begin(store_->prefs().value("game").toString(), true); }

void Optimizer::begin(const QString& game, bool compareOnly) {
  if (state_ != "idle") return;
  next_.clear();
  open(game, compareOnly);
}

// From one game to another, or once more for the same one. The helper stays, so
// nobody has to type the password again.
void Optimizer::change(const QString& game, const QString& why) {
  if (state_ == "active") saveSession();
  tick_.stop();
  if (prober_) prober_->set({});
  if (!why.isEmpty()) store_->note(why);
  if (helper_ && helperReady_) { helperReady_ = false; resetting_ = true; send("reset"); }
  open(game, false);
}

// No internet for now, or nothing answered. A prepared route is worth waiting for.
void Optimizer::tryAgain(const QString& why) {
  if (compareOnly_ || !store_->prefs()["autoRoute"].toBool()) { problem_ = why; end(why); return; }
  if (!waiting4net_) store_->note(why);
  tick_.stop();
  if (prober_) prober_->set({});
  problem_ = why;
  waiting4net_ = true;
  setState("starting", why);
  QTimer::singleShot(6000, this, [this, run = run_] { if (run == run_ && waiting4net_) change(game_, {}); });
}

void Optimizer::open(const QString& game, bool compareOnly) {
  ++run_;
  if (game != game_ || compareOnly) { waiting4net_ = false; }
  wanted_ = denied_ = wasReady_ = broken_ = false;
  applied_ = -1;
  relayedAt_ = strayAt_ = -1e9;
  flowsAt_ = 0;
  backPackets_.clear();
  game_ = game; compareOnly_ = compareOnly;
  if (!waiting4net_) problem_.clear();
  if (!helper_) helperReady_ = false;
  gameSeen_ = pinned_ = restarted_ = false;
  recipe_ = recipe();
  servers_->setArea(area());
  slot_ = switches_ = waiting_ = ticks_ = 0;
  matchSlot_ = -1;
  goneSince_ = -1;
  absentAt_ = -1e9;
  gatherAt_ = -1;
  target_ = {};
  routes_.clear(); adopted_.clear(); flowPackets_.clear(); flowRate_.clear(); checked_.clear(); sideBySide_.clear();
  directAll_.clear(); usedAll_.clear();
  startedAt_ = QDateTime::currentDateTime().toString(Qt::ISODate);
  const auto p = store_->prefs();
  selector_ = cr::Selector({p["minGainMs"].toDouble(), p["minGainPct"].toDouble(), p["holdSec"].toDouble(), p["cooldownSec"].toDouble(), 4});
  setState("starting", tr("Finding a server to measure…"));
  emit measured();
  findTarget();
}

// Best first: an address you typed, the server the game is on, a data centre
// in the city you chose. Later, readFlows() finds the real one.
void Optimizer::findTarget() {
  const auto profile = library_->profile(game_);
  Target t;
  std::string host;
  const QString custom = profile["server"].toString().trimmed(), method = profile["method"].toString();
  if (!custom.isEmpty()) {
    host = custom.toStdString();
    t.text = custom; t.kind = "custom";
    t.port = profile["port"].toInt();
    t.method = method == "tcp" ? cr::Method::Tcp : cr::Method::Icmp;
  } else {
    const QString region = city();
    host = library_->regionHost(region).toStdString();
    t.text = tr("%1 data centre").arg(library_->regionName(region)); t.kind = "region";
  }
  store_->contacted(QString::fromStdString(host), t.kind == "custom" ? tr("the server you typed, to measure") : tr("ping to the %1").arg(t.text));
  const int run = run_;
  background(this, [host] { const auto ips = cr::resolve(host, true); return ips.empty() ? std::string() : ips.front(); },
             [this, t, run, host](const std::string& ip) {
               if (run != run_ || state_ != "starting") return;
               if (ip.empty()) { tryAgain(tr("%1 can't be found. Is this computer online?").arg(QString::fromStdString(host))); return; }
               target_ = t;
               target_.ip = ip;
               base_ = target_;
               prepareRoutes();
             });
}

void Optimizer::prepareRoutes() {
  Route direct;
  direct.name = tr("Direct"); direct.kind = "direct"; direct.detail = tr("Your normal connection"); direct.ready = true;
  routes_.push_back(direct);
  const auto lines = cr::uplinks();
  if (store_->prefs()["useLines"].toBool())
    for (size_t i = 1; i < lines.size() && routes_.size() < 5; ++i) {   // the first is the normal one
      Route r;
      r.slot = int(routes_.size());
      r.name = lines[i].wireless ? tr("Wi-Fi") : tr("Second line"); r.kind = "line"; r.device = QString::fromStdString(lines[i].device); r.detail = r.device;
      r.setup = QString("uplink %1 %2 %3").arg(r.slot).arg(r.device, lines[i].gateway.empty() ? "-" : QString::fromStdString(lines[i].gateway));
      routes_.push_back(r);
    }
  if (store_->prefs()["servers"].toString() != "off" && servers_->state() != "none") setState("starting", tr("Asking CandyRoute's servers…"));
  const int run = run_;
  servers_->prepare([this, run](const QStringList& ids) { if (run == run_ && state_ == "starting") setUp(ids); });
}

// The line that builds a server's tunnel. The key in it never left this computer.
QString Optimizer::tunnel(int slot, const Servers::Server& s, const Servers::Session& a) const {
  return QString("wg %1 %2 %3 %4 - %5 %6 25 %7").arg(slot).arg(QString::fromStdString(servers_->secret()), a.address, QString::fromStdString(s.key), s.host).arg(s.port).arg(a.mtu);
}

void Optimizer::setUp(const QStringList& ids) {
  for (const auto& id : ids) {
    const auto* s = servers_->find(id);
    if (!s || routes_.size() > 15) continue;
    Route r;
    r.slot = int(routes_.size());
    r.name = s->city; r.kind = "server"; r.device = QString("candyroute%1").arg(r.slot); r.detail = s->name + ", " + s->provider; r.server = id;
    for (const auto& other : routes_) if (other.name == r.name) { r.name += " (" + id + ")"; break; }
    routes_.push_back(r);
  }
  struct Lookup { int slot; std::string host; QString pre, post; };
  std::vector<Lookup> lookups;
  for (const auto& relay : store_->enabledRelays()) {
    if (routes_.size() > 15) break;
    Route r;
    const auto& c = relay.conf;
    r.slot = int(routes_.size());
    store_->contacted(QString::fromStdString(c.endpointHost), tr("your relay %1").arg(relay.name));
    r.name = relay.name; r.kind = "relay"; r.device = QString("candyroute%1").arg(r.slot); r.detail = QString::fromStdString(c.endpointHost);
    lookups.push_back({r.slot, c.endpointHost,
                       QString("wg %1 %2 %3 %4 %5").arg(r.slot).arg(QString::fromStdString(c.privateKey), QString::fromStdString(c.address), QString::fromStdString(c.publicKey), c.presharedKey.empty() ? "-" : QString::fromStdString(c.presharedKey)),
                       QString("%1 %2 %3").arg(c.endpointPort).arg(c.keepalive).arg(c.mtu)});
    routes_.push_back(r);
  }
  emit measured();
  const auto lines = cr::uplinks();
  const bool wifi = !compareOnly_ && !lines.empty() && lines[0].wireless && store_->prefs()["wifiPower"].toBool();
  if (routes_.size() == 1 && !wifi) { measure(); return; }   // nothing that needs root

  setState("starting", ids.isEmpty() ? tr("Looking up your relays…") : tr("Opening tunnels to the servers…"));
  const int run = run_;
  auto left = std::make_shared<int>(1);                      // the relays' names, and every server's answer
  const auto ready = [this, run, wifi, left] {
    if (--*left || run != run_ || state_ != "starting") return;
    if (!wifi && std::none_of(routes_.begin(), routes_.end(), [](const Route& r) { return !r.setup.isEmpty(); })) { measure(); return; }
    startHelper();
  };
  for (auto& r : routes_)
    if (!r.server.isEmpty()) {
      ++*left;
      r.asked = cr::monotonicNow();
      servers_->enroll(r.server, [this, run, ready, slot = r.slot, id = r.server](const Servers::Session& a) {
        if (Route* to = run == run_ ? route(slot) : nullptr) {
          const auto* s = servers_->find(id);
          if (a.error.isEmpty() && s) to->setup = tunnel(slot, *s, a);
          else { to->error = a.error.isEmpty() ? tr("It is no longer on the list.") : a.error; store_->note(tr("%1: %2").arg(to->name, to->error)); }
        }
        ready();
      });
    }
  background(this, [lookups] {
    std::vector<std::pair<int, QString>> out;
    for (const auto& l : lookups) {
      auto ips = cr::resolve(l.host, true);
      if (ips.empty()) ips = cr::resolve(l.host);
      out.emplace_back(l.slot, ips.empty() ? QString() : l.pre + " " + QString::fromStdString(ips.front()) + " " + l.post);
    }
    return out;
  }, [this, run, ready](const auto& setups) {
    if (run == run_)
      for (const auto& [slot, setup] : setups) {
        route(slot)->setup = setup;
        if (setup.isEmpty()) route(slot)->error = tr("Its address can't be found.");
      }
    ready();
  });
}

// A server that restarted has forgotten this device. Asking again is all it takes.
void Optimizer::askAgain() {
  const double now = cr::monotonicNow();
  for (auto& r : routes_) {
    if (r.server.isEmpty() || !helper_ || !helperReady_ || now - r.asked < 20 || (r.ready && r.window.silentFor(now) < 8)) continue;
    r.asked = now;
    servers_->enroll(r.server, [this, run = run_, slot = r.slot, id = r.server](const Servers::Session& a) {
      Route* to = run == run_ && state_ == "active" ? route(slot) : nullptr;
      const auto* s = servers_->find(id);
      if (!to || !s) return;
      if (!a.error.isEmpty()) { to->error = a.error; return; }
      const QString setup = tunnel(slot, *s, a);
      if (setup == to->setup && to->ready) return;           // the same tunnel comes back to life by itself
      to->setup = setup;
      send(setup);
    });
  }
}

// ---- the helper --------------------------------------------------------------

void Optimizer::startHelper() {
  wanted_ = true;
  if (helper_ || denied_) {                                 // it is here from the last game, or was refused while the servers were asked
    setState(state_ == "active" ? "active" : "starting", helperReady_ || resetting_ ? tr("Setting up routes…") : tr("Asking for permission to set up routes…"));
    if (denied_) refused(); else if (helperReady_) configure();
    return;
  }
  setState("starting", tr("Asking for permission to set up routes…"));
  helperReady_ = false;
  helper_ = new QProcess(this);
  helper_->setProcessChannelMode(QProcess::MergedChannels);
  connect(helper_, &QProcess::readyReadStandardOutput, this, [this] {
    while (helper_ && helper_->canReadLine()) helperLine(QString::fromUtf8(helper_->readLine()).trimmed());
  });
  connect(helper_, &QProcess::finished, this, &Optimizer::helperGone);
  connect(helper_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) helperGone(); });
  QString path = QStringLiteral(CR_HELPER);
  if (const QString local = QCoreApplication::applicationDirPath() + "/candyroute-helper"; QFileInfo::exists(local)) path = local;   // run from the build folder or an AppImage
  if (geteuid() != 0 && !Store::appImage().isEmpty()) {
    // root can't look inside a mounted AppImage, so it gets a copy, a new one each time
    const QString copy = Store::dataDir() + "/candyroute-helper";
    QDir().mkpath(Store::dataDir());
    QFile::remove(copy);
    if (!QFile::copy(path, copy) || !QFile::setPermissions(copy, QFile::ReadOwner | QFile::ExeOwner)) problem_ = tr("The route helper couldn't be copied to %1.").arg(copy);
    path = copy;
  }
  if (geteuid() == 0) helper_->start(path, {}); else helper_->start("pkexec", {path});
}

void Optimizer::send(const QString& line) { if (helper_) helper_->write((line + "\n").toUtf8()); }

// Everything the helper has to set up, once both it and the routes are known.
void Optimizer::configure() {
  waiting_ = 0;
  setState(state_, tr("Setting up routes…"));
  if (strict()) send("strict on");
  if (store_->prefs()["gameDns"].toString() == "route") send("dns " + QString(kResolver));
  for (const auto& r : routes_) if (!r.setup.isEmpty()) { send(r.setup); ++waiting_; }
  const auto lines = cr::uplinks();
  if (!compareOnly_ && !lines.empty() && lines[0].wireless && store_->prefs()["wifiPower"].toBool()) send("wifi " + QString::fromStdString(lines[0].device));
  if (!compareOnly_) adopt();      // a match joined while CandyRoute measures can be moved later
  if (!waiting_) measure();
}

void Optimizer::helperLine(const QString& line) {
  const auto w = line.split(' ');
  if (w.size() < 2) return;
  if (w[0] == "flow" && w.size() == 6) {
    if (resetting_) return;
    const QString key = w[1] + " " + w[2] + " " + w[3] + " " + w[4];
    const qint64 n = w[5].toLongLong();
    flowRate_[key] = flowPackets_.count(key) ? n - flowPackets_[key] : 0;
    flowPackets_[key] = n;
    return;
  }
  if (w[0] == "back" && w.size() == 6) {
    auto& had = backPackets_[w[1] + " " + w[2] + " " + w[3] + " " + w[4]];
    if (!resetting_ && had != w[5].toLongLong() && w[4].toInt() == slot_) relayedAt_ = cr::monotonicNow();
    had = w[5].toLongLong();
    return;
  }
  const bool ok = w[0] == "ok";
  if (!ok && w[0] != "err") return;
  if (resetting_ && w[1] != "reset") return;                // answers about the last game
  if (w[1] == "start" || w[1] == "reset") {
    if (!ok) { problem_ = w.mid(2).join(' ') + "."; return; }
    helperReady_ = true;
    resetting_ = false;
    applied_ = 0;                                           // it starts with everything on the normal route
    if (wanted_) configure();
  } else if (w[1] == "wg" || w[1] == "uplink") {
    if (Route* r = route(w.value(2).toInt())) {
      r->ready = ok;
      if (!ok) { r->error = w.mid(3).join(' '); store_->note(tr("%1 could not be set up: %2").arg(r->name, r->error)); }
    }
    if (waiting_ <= 0) {                     // set up again while a game runs
      if (ok) { if (w.value(2).toInt() == slot_ && slot_) send("route " + QString::number(slot_)); probe(store_->prefs()["probeRate"].toDouble()); }
    } else if (--waiting_ == 0) state_ == "active" ? probe(store_->prefs()["probeRate"].toDouble()) : measure();
  } else if (w[1] == "route" && ok) {
    applied_ = w.value(2).toInt();
  } else if (w[1] == "move" && ok) {
    applied_ = w.value(2).toInt();
  } else if (w[1] == "verify") {
    if (Route* r = route(w.value(2).toInt())) {
      r->verified = ok ? cr::monotonicNow() : -1e9;
      r->proof = ok ? QString() : w.mid(3).join(' ');
      look();
    }
  } else if (w[1] == "flows") {
    readFlows();
  } else if (!ok) {
    store_->note(tr("Helper: %1").arg(w.mid(1).join(' ')));
    if (w[1] == "route" || w[1] == "move") { slot_ = 0; applied_ = -1; problem_ = tr("The route couldn't be changed: %1").arg(w.mid(2).join(' ')); emit stateChanged(); }
  }
}

void Optimizer::helperGone() {
  if (!helper_) return;
  const int code = helper_->error() == QProcess::FailedToStart ? 127 : helper_->exitCode();
  helper_->deleteLater();
  helper_ = nullptr;
  const bool cut = resetting_;
  resetting_ = false;
  applied_ = -1;
  if (state_ == "stopping") {
    const QString next = next_;
    next_.clear();
    helperReady_ = false;
    setState("idle", {});
    emit finished();
    if (!next.isEmpty() && state_ == "idle") begin(next, false);
    return;
  }
  if (state_ == "idle") return;
  if (cut) { helperReady_ = false; if (wanted_) startHelper(); return; }
  if (!helperReady_) {   // no permission, or it isn't installed: direct still works
    if (problem_.isEmpty())
      problem_ = code == 126 || code == 127 ? tr("Without permission CandyRoute can only measure your normal connection.") : tr("The route helper couldn't start.");
    store_->note(problem_);
    denied_ = true;
    if (wanted_) refused();
    return;
  }
  helperReady_ = false;
  // It stopped by itself. Starting it again first cleans up, then sets the routes up again.
  slot_ = 0;
  adopted_.clear();
  selector_.switched(cr::monotonicNow());
  for (auto& r : routes_) if (r.slot) { r.ready = false; r.verified = r.checked = -1e9; }
  if (restarted_) { problem_ = tr("The route helper stopped twice, so your normal connection is used."); broken_ = true; store_->say(problem_); probe(store_->prefs()["probeRate"].toDouble()); emit stateChanged(); return; }
  restarted_ = true;
  store_->say(tr("The route helper stopped. Starting it again…"));
  startHelper();
}

void Optimizer::refused() {
  for (auto& r : routes_) if (r.slot) { r.ready = false; r.error = tr("Not set up"); }
  slot_ = 0;
  if (state_ == "starting") measure(); else { probe(store_->prefs()["probeRate"].toDouble()); look(); emit stateChanged(); }
}

// ---- measuring ------------------------------------------------------------------

void Optimizer::probe(double rate) {
  if (!prober_)
    prober_ = std::make_unique<cr::Prober>([this](const cr::ProbeResult& r) {
      QMetaObject::invokeMethod(this, [this, r] {
        Route* to = route(r.key % 100);
        if (!to || r.key / 100 != epoch_) return;   // measured an earlier target
        to->window.add({r.t, r.rtt});
        if (!r.error.empty() && to->error.isEmpty() && !to->window.summary(5).received) to->error = QString::fromStdString(r.error);
        if (r.rtt >= 0) { to->error.clear(); to->heard = cr::monotonicNow(); }
        if (state_ != "active") return;
        to->series.push_back(r.rtt);
        if (to->series.size() > 300) to->series.erase(to->series.begin(), to->series.begin() + 60);
        if (to->slot == 0) directAll_.add({r.t, r.rtt});
        if (to->slot == slot_) usedAll_.add({r.t, r.rtt});
      }, Qt::QueuedConnection);
    });
  std::vector<cr::ProbeSpec> specs;
  for (const auto& r : routes_) if (r.ready) specs.push_back({epoch_ * 100 + r.slot, r.device.toStdString(), target_.ip, target_.method, target_.port, 1 / rate});
  prober_->set(specs);
}

void Optimizer::measure() {
  for (auto& r : routes_) { r.window.clear(); r.series.clear(); }
  ++epoch_;
  phaseStart_ = cr::monotonicNow();
  setState("measuring", routes_.size() > 1 ? tr("Measuring every route to %1…").arg(where()) : tr("Measuring your connection to %1…").arg(where()));
  probe(kCompareRate);
  tick_.start();
  const int run = run_;
  // what was sent during a tunnel's handshake says nothing about the route
  QTimer::singleShot(int(kSettle * 1000), this, [this, run] { if (run == run_ && state_ == "measuring") for (auto& r : routes_) r.window.clear(); });
}

std::vector<cr::RouteView> Optimizer::views(double age) const {
  std::vector<cr::RouteView> v;
  const double now = cr::monotonicNow();
  for (const auto& r : routes_) if (r.ready || !r.slot) v.push_back({r.slot, r.name.toStdString(), r.window.summary(age), r.window.silentFor(now)});
  return v;
}

// With "always use a server", the normal connection only counts when no server answers.
std::vector<cr::RouteView> Optimizer::onlyServers(const std::vector<cr::RouteView>& all) const {
  if (!store_->prefs()["serverAlways"].toBool()) return all;
  std::vector<cr::RouteView> v;
  for (const auto& r : all) for (const auto& x : routes_) if (x.slot == r.slot && !x.server.isEmpty() && r.recent.received && r.silentFor < 4) v.push_back(r);
  return v.empty() ? all : v;
}

// In strict mode the normal connection is no way out for the game.
std::vector<cr::RouteView> Optimizer::eligible(const std::vector<cr::RouteView>& all) const {
  auto v = onlyServers(all);
  if (strict() && routes_.size() > 1 && !denied_ && !broken_) std::erase_if(v, [](const cr::RouteView& r) { return r.slot == 0; });
  return v;
}

std::vector<cr::RouteView> Optimizer::withCurrent(const std::vector<cr::RouteView>& all) const {
  auto v = eligible(all);
  if (std::none_of(v.begin(), v.end(), [this](const auto& r) { return r.slot == slot_; }))
    for (const auto& r : all) if (r.slot == slot_) v.push_back(r);
  return v;
}

void Optimizer::decide() {
  const auto v = views(1e9);
  if (std::none_of(v.begin(), v.end(), [](const auto& r) { return r.recent.received > 0; })) {
    if (target_.kind == "custom" && target_.method == cr::Method::Icmp && library_->profile(game_)["method"].toString() == "auto") {
      target_.method = cr::Method::Tcp;   // many servers ignore ping
      measure();
      return;
    }
    tryAgain(tr("Nothing answered: neither your normal connection nor any other route reached %1.").arg(where()));
    return;
  }
  waiting4net_ = false;
  if (!denied_) problem_.clear();
  cr::Decision d = selector_.choose(v);
  if (compareOnly_) {
    end(QString::fromStdString(d.reason));
    return;
  }
  if (!d.slot && onlyServers(v).size() < v.size()) {
    d = selector_.choose(onlyServers(v));
    d.reason = tr("You asked for a server always. This one is the quickest now.").toStdString();
  }
  if (!d.slot && strict()) {
    const auto only = eligible(v);
    if (!only.empty()) {
      d = selector_.choose(only);
      if (!d.slot) d.slot = only.front().slot;               // it doesn't answer yet; the game waits for it all the same
      d.reason = tr("You asked for a relay always. This one is the best now.").toStdString();
    }
  }
  const QString want = library_->profile(game_)["route"].toString();
  if (want == "direct") { d = {0, "The game's profile says direct.", false}; pinned_ = true; }
  startedMono_ = cr::monotonicNow();
  const bool first = state_ != "active";
  setState("active", {});
  switchTo(d, false);
  if (first) adopt();
  probe(store_->prefs()["probeRate"].toDouble());
}

void Optimizer::switchTo(const cr::Decision& d, bool byHand) {
  const Route* to = route(d.slot);
  if (!to) return;
  if (d.slot != slot_) ++switches_;
  slot_ = d.slot;
  switchedAt_ = cr::monotonicNow();
  if (helper_ && helperReady_) send((d.failover ? "move " : "route ") + QString::number(d.slot));
  if (d.failover) { matchSlot_ = -1; flowPackets_.clear(); flowRate_.clear(); }   // the open match was moved too: count anew
  selector_.switched(cr::monotonicNow());
  status_ = QString::fromStdString(d.reason);
  store_->note(tr("Route: %1. %2").arg(to->name, status_));
  if (d.failover) emit store_->toast(tr("Switched to %1. %2").arg(to->name, status_));
  if (byHand) pinned_ = true;
  emit stateChanged();
  emit measured();
}

void Optimizer::use(int slot) {
  const Route* r = route(slot);
  if (state_ == "active" && r && (r->ready || !slot)) switchTo({slot, tr("You picked %1. It stays until you stop, unless it fails.").arg(r->name).toStdString(), false}, true);
}

void Optimizer::tick() {
  ++ticks_;
  const double now = cr::monotonicNow();
  if (state_ == "measuring") {
    emit measured();
    if (now - phaseStart_ >= kSettle + store_->prefs()["compareSec"].toDouble()) decide();
    return;
  }
  if (state_ != "active") return;
  const bool mayChoose = !pinned_ && store_->prefs()["autoSwitch"].toBool() && library_->profile(game_)["autoSwitch"].toBool();
  if (auto d = selector_.evaluate(now, slot_, withCurrent(views(20))); d && (d->failover || mayChoose)) switchTo(*d, false);
  if (strict() && !slot_ && !broken_ && !denied_) {          // the helper had to start again
    auto v = eligible(views(20));
    std::erase_if(v, [](const cr::RouteView& r) { return !r.recent.received || r.silentFor >= 4; });
    if (!v.empty()) {
      auto d = selector_.choose(v);
      if (!d.slot) d.slot = v.front().slot;
      d.reason = tr("You asked for a relay always.").toStdString();
      d.failover = gameSeen_;
      switchTo(d, false);
    }
  }
  if (mayChoose && !strict() && store_->prefs()["serverAlways"].toBool() && now - switchedAt_ >= store_->prefs()["cooldownSec"].toDouble()) {
    const auto all = views(20), v = onlyServers(all);       // back to a server, once one answers again
    const Route* on = route(slot_);
    if (v.size() < all.size() && on && on->server.isEmpty()) { auto d = selector_.choose(v); d.reason = tr("A server answers again.").toStdString(); switchTo(d, false); }
  }
  if (ticks_ % 2 == 0 || !gameSeen_) adopt();                // a launch should be noticed at once
  if (ticks_ % 3 == 0) askAgain();
  if (state_ != "active") return;
  if (!gameSeen_ && helperReady_ && !watch_.isActive()) watch_.start();
  verify();
  look();
  if (ticks_ % (gameSeen_ && phase_ == "detected" ? 2 : 5) == 0) { if (helper_ && helperReady_ && !adopted_.empty()) send("flows"); else readFlows(); }
  if (ticks_ % 5 == 1 || sideBySide_.isEmpty())
    sideBySide_ = {{"direct", numbers(directAll_.summary())}, {"used", numbers(usedAll_.summary())}, {"seconds", int(now - startedMono_)}, {"switches", switches_}};
  emit measured();
}

// ---- the game ---------------------------------------------------------------------

void Optimizer::adopt() {
  const auto pids = library_->pids(game_);
  const double now = cr::monotonicNow();
  if (pids.empty()) {
    absentAt_ = now;
    if (!gameSeen_) return;
    if (goneSince_ < 0) goneSince_ = now;
    if (now - goneSince_ >= 8) {
      if (const auto p = store_->prefs(); p["autoRoute"].toBool() ? p["afterGame"].toString() == "stop" : p["stopOnExit"].toBool()) end(tr("The game was closed.")); else rest();
    }
    return;
  }
  goneSince_ = -1;
  if (!gameSeen_) {
    gameSeen_ = true;
    store_->note(tr("The game is running."));
    if (state_ == "active" && store_->prefs()["autoRoute"].toBool()) {      // the report is about the game, not about the hours before it
      directAll_.clear(); usedAll_.clear(); sideBySide_.clear();
      switches_ = 0;
      startedMono_ = now;
      startedAt_ = QDateTime::currentDateTime().toString(Qt::ISODate);
    }
    look();
    emit stateChanged();
  }
  if (!helper_ || !helperReady_) return;
  QString line;
  std::erase_if(adopted_, [&](int p) { return std::find(pids.begin(), pids.end(), p) == pids.end(); });      // the number may come back as another process
  const bool first = adopted_.empty();
  for (const int p : pids) if (adopted_.insert(p).second) line += " " + QString::number(p);
  if (line.isEmpty()) return;
  send("game" + line);
  // What it opened a moment ago comes along too. That keeps the helper busy, so
  // it waits until the starter's children have had time to show up.
  if (first && (strict() || now - absentAt_ < 1.5)) { gatherAt_ = now + 0.5; watchUntil_ = std::max(watchUntil_, now + 1); watch_.start(); }
}

void Optimizer::gather() {
  gatherAt_ = -1;
  if (helper_ && helperReady_ && !adopted_.empty() && slot_) send((strict() ? "move " : "fresh ") + QString::number(slot_));
}

// The game was closed. Its route stays, ready for the next time.
void Optimizer::rest() {
  saveSession();
  store_->note(tr("The game was closed. Its route stays ready."));
  gameSeen_ = false;
  goneSince_ = -1;
  gatherAt_ = -1;
  matchSlot_ = -1;
  relayedAt_ = strayAt_ = -1e9;
  adopted_.clear(); flowPackets_.clear(); flowRate_.clear(); checked_.clear();
  switches_ = 0;
  if (target_.ip != base_.ip) retarget(base_);
  look();
  emit stateChanged();
  redo_.start();
}

QString Optimizer::matchOn() const {
  if (state_ != "active" || matchSlot_ < 0 || matchSlot_ == slot_) return {};
  for (const auto& r : routes_) if (r.slot == matchSlot_) return r.name;
  return {};
}

// The busiest UDP conversation is the match; without one, the busiest TCP one.
void Optimizer::readFlows() {
  if (state_ != "active") return;
  if (helper_ && helperReady_ && !adopted_.empty()) {
    QString best;
    qint64 rate = 0;
    const double now = cr::monotonicNow(), seconds = std::clamp(now - flowsAt_, 1.0, 10.0);
    flowsAt_ = now;
    for (const auto& [k, n] : flowRate_) {
      const qint64 weight = k.contains(" udp ") ? n * 1000 : n;
      const int port = k.section(' ', 2, 2).toInt();
      if (n >= 8 * seconds && weight > rate && port != 53 && port != 443) { best = k; rate = weight; }   // 443: launchers, voice, telemetry
    }
    for (const auto& [k, n] : flowRate_) {
      const int on = k.section(' ', 3).toInt(), port = k.section(' ', 2, 2).toInt();
      if (n >= 2 * seconds && on != slot_ && port != 53 && port != 443) strayAt_ = now;
    }
    const int on = best.isEmpty() ? -1 : best.section(' ', 3).toInt();
    flowRate_.clear();                                      // a connection that is gone isn't listed again
    if (on != matchSlot_) { matchSlot_ = on; look(); emit stateChanged(); }
    if (!best.isEmpty() && target_.kind != "custom") checkServer(best.section(' ', 0, 0).toStdString(), best.section(' ', 2, 2).toInt(), best.contains(" udp "));
    return;
  }
  if (target_.kind == "custom") return;
  const auto pids = library_->pids(game_);
  for (const auto& c : cr::connections(pids))
    if (c.port != 443 && c.port != 80 && c.port != 53) { checkServer(c.ip, c.port, c.udp); return; }
}

void Optimizer::checkServer(const std::string& ip, int port, bool udp) {
  if (ip == target_.ip || !checked_.insert(ip).second) return;
  store_->contacted(QString::fromStdString(ip), tr("ping to your game's server"));
  store_->note(tr("The game talks to %1:%2.").arg(QString::fromStdString(ip)).arg(port));
  const int run = run_;
  background(this, [ip, port, udp] {
    Target t;
    t.ip = ip; t.text = "game server"; t.kind = "server"; t.method = cr::Method::Icmp;
    if (summarize(cr::probeOnce({{1, "", ip, cr::Method::Icmp, 0, 0.2}}, 5), 1).received >= 3) return t;
    if (!udp && summarize(cr::probeOnce({{1, "", ip, cr::Method::Tcp, port, 0.3}}, 4), 1).received >= 3) { t.method = cr::Method::Tcp; t.port = port; return t; }
    // it ignores pings: the last router before it that answers is the next best thing
    const auto hops = cr::trace(ip);
    for (auto h = hops.rbegin(); h != hops.rend(); ++h)
      if (h->ttl >= 4 && !h->ip.empty() && cr::publicIPv4(h->ip) && summarize(cr::probeOnce({{1, "", h->ip, cr::Method::Icmp, 0, 0.2}}, 5), 1).received >= 4) {
        t.ip = h->ip; t.kind = "nearby"; t.text = "last router before the game server";
        return t;
      }
    t.ip.clear();
    return t;
  }, [this, run](const Target& t) {
    if (run != run_ || state_ != "active") return;
    if (t.ip.empty()) { store_->note(tr("That server doesn't answer measurements, so %1 stays the reference.").arg(where())); return; }
    retarget(t);
  });
}

// Everything measured so far was to another place; start the numbers afresh.
void Optimizer::retarget(const Target& t) {
  store_->note(tr("Now measuring to the %1 (%2).").arg(t.text, QString::fromStdString(t.ip)));
  target_ = t;
  ++epoch_;
  status_ = t.kind == base_.kind && t.ip == base_.ip ? QString() : tr("Found the server your game uses. Comparing the routes to it.");
  for (auto& r : routes_) { r.window.clear(); r.series.clear(); }
  directAll_.clear(); usedAll_.clear(); sideBySide_.clear();
  startedMono_ = cr::monotonicNow();
  selector_.switched(cr::monotonicNow() - store_->prefs()["cooldownSec"].toDouble());   // may switch as soon as it is sure
  probe(store_->prefs()["probeRate"].toDouble());
  emit stateChanged();
}

// ---- the end ------------------------------------------------------------------------

void Optimizer::stop() { next_.clear(); if (state_ != "idle" && state_ != "stopping") end(tr("Stopped.")); }

void Optimizer::end(const QString& why) {
  if (state_ == "active") saveSession();
  tick_.stop();
  if (prober_) prober_->set({});
  store_->note(why);
  if (compareOnly_ && problem_.isEmpty()) status_ = why;
  ++run_;                                  // answers still under way are ignored
  waiting4net_ = wanted_ = denied_ = broken_ = wasReady_ = false;
  slot_ = 0;
  gameSeen_ = false;
  emit measured();
  if (helper_) {
    setState("stopping", tr("Putting your network back…"));
    helper_->closeWriteChannel();
    if (!helperReady_ && !resetting_) helper_->terminate();   // still asking for the password: take the question back
  } else {
    setState("idle", compareOnly_ ? why : QString());
    emit finished();
  }
}

void Optimizer::saveSession() {
  if (!gameSeen_ && store_->prefs()["autoRoute"].toBool()) return;   // it was only waiting
  const auto d = directAll_.summary(), u = usedAll_.summary();
  if (d.sent < 20 && u.sent < 20) return;   // too short to mean anything
  const Route* r = route(slot_);
  QVariantList others;
  for (const auto& x : routes_) if (x.slot) { auto n = numbers(x.window.summary()); n["name"] = x.name; others << n; }
  store_->addSession({{"game", library_->game(game_).value("name")}, {"gameId", game_}, {"start", startedAt_}, {"seconds", int(cr::monotonicNow() - startedMono_)}, {"server", QString::fromStdString(target_.ip)},
                      {"target", target_.text}, {"targetKind", target_.kind}, {"route", r ? r->name : tr("Direct")}, {"switches", switches_}, {"direct", numbers(d)}, {"used", numbers(u)}, {"others", others}});
}

// ---- diagnosis ------------------------------------------------------------------------

void Optimizer::diagnose() {
  if (diagnosing_) return;
  diagnosing_ = true;
  findings_.clear();
  emit diagnosed();
  const std::string host = library_->regionHost(store_->prefs()["region"].toString()).toStdString();
  const QString region = library_->regionName(store_->prefs()["region"].toString());
  background(this, [host, region] {
    QVariantList out;
    const auto add = [&out](const char* level, const QString& title, const QString& text) { out << QVariantMap{{"level", level}, {"title", title}, {"text", text}}; };
    const auto ms = [](double v) { return QString::number(v, 'f', v < 10 ? 1 : 0) + " ms"; };
    const auto lines = cr::uplinks();
    if (lines.empty()) { add("bad", tr("No internet connection"), tr("There is no default route, so nothing can reach the internet.")); return out; }
    const auto& l = lines[0];
    if (l.wireless) add("info", tr("You're on Wi-Fi (%1)").arg(QString::fromStdString(l.device)), tr("A cable is steadier than any Wi-Fi. If you can use one, do that before anything else."));
    else add("good", tr("Wired connection (%1)").arg(QString::fromStdString(l.device)), tr("The best start for a steady ping."));

    const double t0 = cr::monotonicNow();
    const auto ips = cr::resolve(host, true);
    const double dns = (cr::monotonicNow() - t0) * 1000;
    if (ips.empty()) add("bad", tr("Names can't be looked up"), tr("Your DNS server didn't answer. Games won't find their servers."));
    else add(dns < 150 ? "good" : "warn", tr("Name lookup took %1").arg(ms(dns)), dns < 150 ? tr("Quick enough. It never affects ping during a match.") : tr("Slow. It delays logins and server lists, not the match itself."));

    std::vector<cr::ProbeSpec> specs;
    if (!l.gateway.empty()) specs.push_back({1, "", l.gateway, cr::Method::Icmp, 0, 0.1});
    if (!ips.empty()) specs.push_back({2, "", ips[0], cr::Method::Tcp, 443, 0.1});
    if (specs.empty()) return out;
    const auto r = cr::probeOnce(specs, 50);
    const auto gw = summarize(r, 1), net = summarize(r, 2);
    const bool gwOk = gw.received > 0;
    if (!l.gateway.empty()) {
      if (!gwOk) add("info", tr("Your router doesn't answer pings"), tr("That's allowed, but your home network can't be judged separately."));
      else if (gw.lossPct > 1 || gw.jitter > 4 || gw.median > 15)
        add("bad", tr("Your home network is unsteady"), tr("%1 to your own router, %2 jitter, %3 % lost. This is between you and the router, so no other route can fix it.").arg(ms(gw.median), ms(gw.jitter)).arg(gw.lossPct, 0, 'f', 1));
      else add("good", tr("Your home network is fine"), tr("%1 to your router with %2 jitter.").arg(ms(gw.median), ms(gw.jitter)));
    }
    if (!ips.empty()) {
      const QString n = tr("%1 to %2, %3 jitter, %4 % lost.").arg(net.received ? ms(net.median) : "–", region, std::isnan(net.jitter) ? "–" : ms(net.jitter)).arg(net.lossPct, 0, 'f', 1);
      if (!net.received) add("bad", tr("%1 can't be reached").arg(region), tr("The test data centre didn't answer over your normal connection."));
      else if (net.lossPct > 1 || net.jitter > 8) add("warn", tr("The way through the internet is unsteady"), n + " " + tr("This is where another route can help."));
      else add("good", tr("The way through the internet is steady"), n);
    }
    return out;
  }, [this](const QVariantList& r) { findings_ = r; diagnosing_ = false; emit diagnosed(); });
}

void Optimizer::discover(int slot) {
  if (tracing_) return;
  const Route* r = route(slot);
  const bool viaTunnel = r && r->ready && slot && state_ == "active";
  tracing_ = true;
  hops_ = {{"route", viaTunnel ? r->name : tr("Direct")}, {"target", {}}, {"list", QVariantList()}, {"error", ""}};
  emit traced();
  const std::string device = viaTunnel ? r->device.toStdString() : "", ip = target_.ip;
  const QString region = store_->prefs()["region"].toString();
  const std::string host = library_->regionHost(region).toStdString();
  const QString text = ip.empty() ? tr("%1 data centre").arg(library_->regionName(region)) : target_.text;
  background(this, [ip, device, host] {
    std::string to = ip, error;
    if (to.empty()) { const auto ips = cr::resolve(host, true); if (!ips.empty()) to = ips[0]; }
    QVariantList list;
    if (to.empty()) error = "The server's address can't be found.";
    else for (const auto& h : cr::trace(to, device, 30, 3, &error)) list << QVariantMap{{"ttl", h.ttl}, {"ip", QString::fromStdString(h.ip)}, {"ping", number(h.best() < 0 ? cr::kNaN : h.best())}, {"last", h.target}};
    return QVariantMap{{"list", list}, {"error", QString::fromStdString(error)}, {"ip", QString::fromStdString(to)}};
  }, [this, text](const QVariantMap& m) { hops_.insert(m); hops_["target"] = text; tracing_ = false; emit traced(); });
}
