// SPDX-License-Identifier: GPL-3.0-or-later
// From "Selecting Game" to "Game Traffic Optimized": where a session is, worked
// out from what was measured and confirmed, never from what was asked for.
#include <QCryptographicHash>
#include <QJsonDocument>

#include <algorithm>
#include <cmath>

#include "core/system.h"
#include "library.h"
#include "optimizer.h"
#include "store.h"

namespace {
constexpr double kFresh = 25;     // seconds a proof counts
constexpr double kSilent = 5;     // without an answer for this long, a route isn't working
}  // namespace

// ---- which relays ---------------------------------------------------------------

QString Optimizer::area() const {
  const QString own = library_->profile(state_ == "idle" ? store_->prefs()["game"].toString() : game_)["area"].toString();
  return own.isEmpty() ? store_->prefs()["relayArea"].toString() : own;
}

void Optimizer::setArea(const QString& a) {
  const QString game = store_->prefs()["game"].toString();
  if (game.isEmpty()) store_->setPref("relayArea", a);
  else library_->setProfile(game, "area", a == store_->prefs()["relayArea"].toString() ? QString() : a);
}

// Where to measure to until the game's own server is known. A game without a
// city of its own gets one in the part of the world that was chosen.
QString Optimizer::city() const {
  const QString own = library_->profile(game_)["region"].toString(), usual = store_->prefs()["region"].toString(), a = area();
  if (!own.isEmpty()) return own;
  const auto in = [](const QString& c) { return QString(c.startsWith("eu-") ? "EU" : c.startsWith("us-") || c.startsWith("ca-") ? "NA" : c.startsWith("sa-") ? "SA" : c.startsWith("me-") || c.startsWith("il-") ? "ME" : c.startsWith("af-") ? "AF" : c == "ap-southeast-2" ? "OC" : "AS"); };
  static const QHash<QString, QString> first = {{"EU", "eu-central-1"}, {"NA", "us-east-1"}, {"SA", "sa-east-1"}, {"ME", "me-central-1"}, {"AS", "ap-southeast-1"}, {"OC", "ap-southeast-2"}, {"AF", "af-south-1"}};
  return a == "auto" || in(usual) == a ? usual : first.value(a, usual);
}

bool Optimizer::strict() const { return store_->prefs()["strict"].toBool() && library_->profile(game_)["route"].toString() != "direct"; }

// ---- selecting ------------------------------------------------------------------

bool Optimizer::select(const QString& game) {
  if (library_->game(game).isEmpty()) return false;
  const bool other = state_ != "idle" && state_ != "stopping" && !compareOnly_ && game != game_, prepares = store_->prefs()["autoRoute"].toBool();
  if (other && gameSeen_ && state_ == "active") { store_->say(tr("%1 is running. Close it or disconnect first, so its match isn't cut off.").arg(library_->game(game_)["name"].toString())); return false; }
  if (other && !prepares) { store_->say(tr("Stop optimizing before you change the game.")); return false; }
  store_->setPref("game", game);
  if (!prepares) return true;
  if (state_ == "idle") begin(game, false);
  else if (state_ == "stopping") next_ = game;
  else if (game == game_ && (phase_ == "denied" || phase_ == "lost")) change(game, tr("Reconnecting."));
  else if (game != game_ || compareOnly_) change(game, tr("Changing to %1.").arg(library_->game(game)["name"].toString()));
  return true;
}

void Optimizer::reconnect() {
  const QString game = state_ == "idle" ? store_->prefs()["game"].toString() : game_;
  if (library_->game(game).isEmpty()) return;
  if (state_ == "idle") begin(game, false);
  else if (state_ == "stopping") next_ = game;
  else change(game, tr("Reconnecting."));
}

// Everything a prepared route depends on. The hash keeps no keys around.
QByteArray Optimizer::recipe() const {
  QVariantMap m;
  const auto p = store_->prefs(), g = library_->profile(game_);
  for (const char* k : {"servers", "region", "relayArea", "useLines", "wifiPower", "gameDns", "strict", "serverAlways"}) m[k] = p[k];
  for (const char* k : {"area", "region", "server", "method", "port", "route"}) m[QString("game ") + k] = g[k];
  QStringList relays;
  for (const auto& r : store_->enabledRelays()) relays << r.id + QString::fromStdString(r.conf.privateKey + r.conf.publicKey + r.conf.endpointHost) + QString::number(r.conf.endpointPort);
  m["relays"] = relays;
  return QCryptographicHash::hash(QJsonDocument::fromVariant(m).toJson(), QCryptographicHash::Sha256);
}

void Optimizer::reconsider() {
  if (state_ == "idle" || state_ == "stopping" || compareOnly_ || !store_->prefs()["autoRoute"].toBool()) return;
  if (gameSeen_) return;                            // not in the middle of a game; rest() asks again
  const bool servers = routes_.size() == 1 && state_ == "active" && cr::monotonicNow() - startedMono_ > 10 && !servers_->best().isEmpty() && (!servers_->needsPass() || servers_->pass()["good"].toBool());
  if (servers || recipe() != recipe_) change(game_, tr("Your choices changed, so the route is prepared again."));
}

// ---- is it really ready? -----------------------------------------------------------

bool Optimizer::proven(const Route& r) const {
  const double now = cr::monotonicNow();
  return r.slot && r.ready && helper_ && helperReady_ && applied_ == slot_ && now - r.verified < kFresh && now - r.heard < kSilent;
}

// The relay in use, or while direct is quicker, the one that would take over.
const Optimizer::Route* Optimizer::prepared() const {
  const Route* best = nullptr;
  for (const auto& r : routes_) {
    if (!r.slot) continue;
    if (r.slot == slot_) return &r;
    if (!r.ready) continue;
    const double now = cr::monotonicNow();
    const bool live = now - r.heard < kSilent, bestLive = best && now - best->heard < kSilent;
    if (!best || (live && !bestLive) || (live == bestLive && cr::cost(r.window.summary(20)) < cr::cost(best->window.summary(20)))) best = &r;
  }
  return best;
}

void Optimizer::verify() {
  if (!helper_ || !helperReady_ || compareOnly_) return;
  const Route* p = prepared();
  if (!p) return;
  Route* r = route(p->slot);
  const double now = cr::monotonicNow();
  if (!r->ready || now - r->checked < (now - r->verified < 15 ? 8 : 0.9)) return;
  r->checked = now;
  send("verify " + QString::number(r->slot));
}

void Optimizer::look() {
  const double now = cr::monotonicNow();
  const QString was = phase_;
  const bool first = !wasReady_;
  if (state_ == "idle") phase_ = library_->game(store_->prefs()["game"].toString()).isEmpty() ? "selecting" : "disconnected";
  else if (state_ == "stopping") phase_ = "stopping";
  else if (compareOnly_) phase_ = "measuring";
  else if (waiting4net_) phase_ = "reconnecting";
  else if (state_ == "starting") phase_ = wanted_ || routes_.size() > 1 ? "choosing" : "scanning";
  else if (state_ == "measuring") phase_ = routes_.size() > 1 ? "choosing" : "measuring";
  else {
    const Route* p = prepared();
    if (routes_.size() == 1) phase_ = "none";
    else if (denied_) phase_ = "denied";
    else if (broken_) phase_ = "lost";
    else if (p && !proven(*p) && now - switchedAt_ < 3 && now - p->heard < kSilent) phase_ = "preparing";      // just switched to: it answers, the helper hasn't checked it yet
    else if (!p || !proven(*p)) phase_ = wasReady_ || now - startedMono_ > 20 ? "reconnecting" : "preparing";
    else {
      if (!wasReady_ || was == "reconnecting" || was == "preparing") readyAt_ = now;
      if (!wasReady_) store_->note(tr("%1 is connected and verified.").arg(p->name));
      wasReady_ = true;
      phase_ = !gameSeen_ ? (now - readyAt_ < 4 ? "ready" : "waiting") : slot_ && (matchSlot_ < 0 || matchSlot_ == slot_) && now - relayedAt_ < 20 && now - strayAt_ > 12 ? "optimized" : "detected";
    }
  }
  if (phase_ == was) return;
  // said once, when it matters; Store shows it, or the desktop does while the window is hidden
  const QString name = library_->game(game_)["name"].toString();
  if (phase_ == "ready" && first) emit store_->toast(tr("The route for %1 is ready. Start it from Steam or wherever you like.").arg(name));
  if (phase_ == "optimized" && was == "detected") store_->note(tr("%1's traffic goes over %2.").arg(name, prepared()->name));
  if (phase_ == "reconnecting" && was != "scanning" && was != "choosing") store_->note(tr("The connection was interrupted. Reconnecting…"));
  emit stateChanged();
  emit measured();                                  // the relay's line says the same at the same time
}

QString Optimizer::phaseName() const {
  static const QHash<QString, QString> kind = {{"EU", tr("European ")}, {"NA", tr("North American ")}, {"SA", tr("South American ")}, {"AS", tr("Asian ")}, {"OC", tr("Oceanian ")}, {"ME", tr("Middle Eastern ")}, {"AF", tr("African ")}};
  static const QHash<QString, QString> names = {
      {"selecting", tr("Selecting Game")}, {"disconnected", tr("Disconnected")}, {"choosing", tr("Selecting Best Relay")}, {"preparing", tr("Preparing Route")}, {"ready", tr("Route Ready")},
      {"waiting", tr("Waiting for Game Launch")}, {"detected", tr("Game Detected")}, {"optimized", tr("Game Traffic Optimized")}, {"reconnecting", tr("Reconnecting")}, {"lost", tr("Connection Lost")},
      {"none", tr("No Relay Yet")}, {"denied", tr("Permission Needed")}, {"measuring", tr("Measuring")}, {"stopping", tr("Disconnecting")}};
  const bool own = servers_->state() == "none" || store_->prefs()["servers"].toString() == "off";      // nothing of CandyRoute's to scan
  return phase_ == "scanning" && own ? tr("Looking Up Your Relays") : phase_ == "scanning" ? tr("Scanning %1Servers").arg(kind.value(area())) : names.value(phase_);
}

int Optimizer::step() const {
  static const QHash<QString, int> n = {{"scanning", 1}, {"measuring", 1}, {"choosing", 2}, {"preparing", 3}, {"ready", 4}, {"waiting", 4}, {"detected", 5}, {"optimized", 6}};
  return n.value(phase_, 0);
}

QVariantMap Optimizer::relay() const {
  const Route* p = state_ == "active" ? prepared() : nullptr;
  if (!p) return {};
  auto m = numbers(p->window.summary(60));
  const auto* s = p->server.isEmpty() ? nullptr : servers_->find(p->server);
  m.insert({{"slot", p->slot}, {"name", p->name}, {"detail", p->detail}, {"used", p->slot == slot_}, {"verified", step() >= 4}, {"why", p->proof}, {"load", s ? QVariant(s->load) : QVariant()}});
  return m;
}

QString Optimizer::phaseText() const {
  const QString name = library_->game(state_ == "idle" ? store_->prefs()["game"].toString() : game_)["name"].toString();
  const Route* p = state_ == "active" ? prepared() : nullptr;
  const QString relay = p ? p->name : QString();
  if (phase_ == "selecting") return tr("Pick a game. CandyRoute then finds the best relay and has the route ready before you play.");
  if (phase_ == "disconnected") return store_->prefs()["autoRoute"].toBool() ? tr("%1 uses your normal connection. Connect prepares its route again.").arg(name) : tr("Ready. Optimize measures every route and picks the best one for this game only.");
  if (phase_ == "scanning") {
    const auto c = servers_->scan();
    if (servers_->state() == "none") return store_->enabledRelays().isEmpty() ? tr("CandyRoute has no servers of its own yet, and you haven't added a relay.") : tr("CandyRoute has no servers of its own yet, so your relays are used.");
    return c.asked ? tr("%1 of %2 servers answered. Their ping, jitter, loss and load are being measured.").arg(c.answered).arg(c.asked) : status_;
  }
  if (phase_ == "preparing") return p && !p->proof.isEmpty() ? tr("Checking %1: %2.").arg(relay, p->proof) : tr("Checking that %1 really carries this game's traffic…").arg(relay.isEmpty() ? tr("the relay") : relay);
  if (phase_ == "ready" || phase_ == "waiting") {
    if (slot_) return tr("%1 is connected and tested. Start %2 from Steam or any other launcher.").arg(relay, name);
    return pinned_ && library_->profile(game_)["route"].toString() == "direct" ? tr("This game's profile says direct. %1 is connected and tested, but only watched.").arg(relay)
                   : tr("%1 is connected and tested, but your normal connection is quicker to %2. %3 starts on that, and the relay takes over if it is better to the game's own server.").arg(relay, where(), name);
  }
  if (phase_ == "detected") {
    if (!matchOn().isEmpty()) { const Route* r = nullptr; for (const auto& x : routes_) if (x.slot == slot_) r = &x; return tr("Your open match stays on %1. The next one goes over %2.").arg(matchOn(), r ? r->name : tr("Direct")); }
    return slot_ ? tr("%1 is running. Waiting for the first answer to it through %2.").arg(name, relay) : tr("%1 is running on your normal connection, which is the quickest right now. %2 stays ready.").arg(name, relay);
  }
  if (phase_ == "optimized") return tr("%1's traffic goes over %2. Everything else uses your normal connection.").arg(name, relay);
  if (phase_ == "reconnecting") {
    if (waiting4net_) return tr("%1 Trying again…").arg(problem_);
    const QString what = p && !p->proof.isEmpty() ? tr("%1: %2.").arg(relay, p->proof) : relay.isEmpty() ? tr("No relay could be set up.") : tr("%1 doesn't answer.").arg(relay);
    return what + " " + (slot_ == 0 ? tr("%1 uses your normal connection until a relay is back.").arg(name) : strict() ? tr("%1's traffic is held back until then, as you asked.").arg(name) : tr("Trying again…"));
  }
  if (phase_ == "lost") return tr("%1 uses your normal connection. Reconnect to try again.").arg(name);
  if (phase_ == "none") {
    const QString a = area() == "EU" ? tr("in Europe ") : area() == "auto" ? QString() : tr("in that region ");
    return tr("There is no relay %1to prepare, so %2 stays on your normal connection. Add one under Routes, and it is prepared right away.").arg(a, name);
  }
  if (phase_ == "denied") return tr("Without your permission no route can be set up, so %1 stays on your normal connection.").arg(name);
  return status_;
}
