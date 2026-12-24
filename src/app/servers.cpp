// SPDX-License-Identifier: GPL-3.0-or-later
#include "servers.h"

#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSslConfiguration>
#include <algorithm>
#include <cmath>

#include "core/system.h"
#include "core/wgconf.h"
#include "store.h"

namespace {
constexpr int kMaxList = 1 << 20, kMaxAnswer = 4096, kMost = 5;   // compared at once
const char* const kContext = "candyroute-servers-v1\n";

// Where the list is and whose signature counts. The variable is for the tests
// and for people who run servers of their own.
QJsonObject config() {
  const QString own = qEnvironmentVariable("CANDYROUTE_NETWORK");
  return Store::readJson(own.isEmpty() ? ":/data/network.json" : own).toObject();
}

QByteArray read(QNetworkReply* r, int most) { return r->bytesAvailable() > most ? QByteArray() : r->readAll(); }

// A flood is cut off instead of filling the memory.
void limit(QNetworkReply* r, int most) {
  QObject::connect(r, &QNetworkReply::downloadProgress, r, [r, most](qint64 n, qint64) { if (n > most) r->abort(); });
}
}  // namespace

Servers::Servers(Store* store, QObject* parent) : QObject(parent), store_(store) {
  const auto c = config();
  for (const auto& u : c["lists"].toArray()) if (QUrl(u.toString()).scheme() == "https") urls_ << u.toString();
  key_ = c["key"].toString().toLatin1();
  if (const auto der = QByteArray::fromBase64(c["cert"].toString().toLatin1()); !der.isEmpty()) listCert_ = QSslCertificate(der, QSsl::Der);
  net_.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
  direct_.setProxy(QNetworkProxy::NoProxy);
  tick_.setInterval(1000);
  connect(&tick_, &QTimer::timeout, this, &Servers::tick);
  if (key_.isEmpty() || urls_.isEmpty()) return;                 // CandyRoute has no servers yet

  const auto d = Store::readJson(Store::configDir() + "/device.json").toObject();
  device_.secret = d["secret"].toString().toStdString();
  device_.open = cr::openKeyOf(device_.secret);
  if (device_.open.empty()) device_ = {};
  pass_ = d["pass"].toString();
  state_ = "loading";
  if (QFile f(cache()); f.open(QIODevice::ReadOnly) && f.size() <= kMaxList) accept(f.readAll(), 0);
  if (store_->prefs()["serverCheck"].toString() == "start") QTimer::singleShot(0, this, &Servers::refresh);
  else if (state_ == "loading") { state_ = "error"; problem_ = tr("The server list hasn't been looked up yet."); }
}

Servers::~Servers() = default;

QString Servers::cache() const { return Store::dataDir() + "/servers.json"; }

// ---- the list --------------------------------------------------------------------

QString Servers::openList(const QByteArray& file, const QByteArray& key, qint64 atLeast, const QDateTime& now, QJsonObject* out) {
  const auto o = QJsonDocument::fromJson(file).object();
  const std::string payload = cr::fromBase64(o["payload"].toString().toStdString());
  if (payload.empty() || !cr::signedBy(key.toStdString(), kContext + payload, cr::fromBase64(o["sig"].toString().toStdString())))
    return tr("The server list isn't signed by CandyRoute, so it wasn't used.");
  const auto l = QJsonDocument::fromJson(QByteArray::fromStdString(payload)).object();
  if (l["v"].toInt() != 1) return tr("The server list is for a newer CandyRoute.");
  const auto expires = QDateTime::fromString(l["expires"].toString(), Qt::ISODate);
  if (!expires.isValid() || expires <= now) return tr("The server list has expired, so it wasn't used.");
  if (l["serial"].toInteger() < atLeast) return tr("The server list is older than the one seen before, so it wasn't used.");
  *out = l;
  return {};
}

QString Servers::accept(const QByteArray& file, qint64 atLeast) {
  QJsonObject l;
  if (const QString e = openList(file, key_, atLeast, QDateTime::currentDateTimeUtc(), &l); !e.isEmpty()) return e;
  static const QRegularExpression id("^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$"), code("^[A-Z]{2}$");
  std::vector<Server> next;
  for (const auto& v : l["servers"].toArray()) {
    const auto o = v.toObject();
    const auto word = [&o](const char* k) { return o[QLatin1String(k)].toString().simplified().left(60); };
    Server s;
    s.id = o["id"].toString(); s.country = o["country"].toString(); s.host = o["host"].toString();
    s.name = word("name"); s.city = word("city"); s.provider = word("provider"); s.checked = word("checked"); s.evidence = word("evidence");
    s.api = o["api"].toInt(); s.port = o["port"].toInt();
    s.key = o["key"].toString().toStdString();
    s.cert = QSslCertificate(QByteArray::fromBase64(o["cert"].toString().toLatin1()), QSsl::Der);
    if (!id.match(s.id).hasMatch() || !code.match(s.country).hasMatch() || !cr::publicIPv4(s.host.toStdString()) || s.api < 1 || s.api > 65535 ||
        s.port < 1 || s.port > 65535 || !cr::validKey(s.key) || s.cert.isNull() || s.cert.expiryDate() <= QDateTime::currentDateTime()) continue;
    if (std::any_of(next.begin(), next.end(), [&s](const Server& x) { return x.id == s.id; })) continue;
    // a server that stayed the same keeps what is known about it
    for (const auto& old : servers_) if (old.id == s.id && old.host == s.host && old.key == s.key && old.cert == s.cert) { s.state = old.state; s.proven = old.proven; s.load = old.load; s.tcp = old.tcp; s.window = old.window; }
    next.push_back(std::move(s));
  }
  servers_ = std::move(next);
  ++generation_;
  serial_ = l["serial"].toInteger();
  expires_ = QDateTime::fromString(l["expires"].toString(), Qt::ISODate);
  access_ = l["access"].toString() == "open" ? "open" : "pass";
  contact_ = l["contact"].toString().simplified().left(120);
  state_ = "ready";
  problem_.clear();
  if (!servers_.empty()) needDevice();
  return {};
}

void Servers::refresh() {
  if (key_.isEmpty() || urls_.isEmpty()) return;
  if (state_ != "ready") state_ = "loading";
  problem_.clear();
  emit changed();
  const auto fetch = std::make_shared<std::function<void(int)>>();
  *fetch = [this, fetch](int i) {
    QNetworkRequest q{QUrl(urls_[i])};
    q.setTransferTimeout(8000);
    q.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    q.setHeader(QNetworkRequest::UserAgentHeader, "CandyRoute");
    auto tls = QSslConfiguration::defaultConfiguration();
    tls.setProtocol(QSsl::TlsV1_2OrLater);
    if (!listCert_.isNull()) tls.setCaCertificates({listCert_});
    q.setSslConfiguration(tls);
    store_->contacted(q.url().host(), tr("the signed server list"));
    auto* r = net_.get(q);
    limit(r, kMaxList);
    connect(r, &QNetworkReply::finished, this, [this, r, i, fetch] {
      r->deleteLater();
      const QByteArray file = r->error() == QNetworkReply::NoError ? read(r, kMaxList) : QByteArray();
      const QString e = r->error() != QNetworkReply::NoError ? tr("The server list couldn't be downloaded: %1").arg(r->errorString()) : accept(file, serial_);
      if (!e.isEmpty() && i + 1 < urls_.size()) { (*fetch)(i + 1); return; }
      *fetch = nullptr;
      if (e.isEmpty()) {
        fetched_ = QDateTime::currentDateTimeUtc();
        QDir().mkpath(Store::dataDir());
        if (QFile f(cache()); f.open(QIODevice::WriteOnly)) f.write(file);
        checkAll();
      } else {
        store_->note(e);
        problem_ = e;
        if (expires_.isValid() && expires_ <= QDateTime::currentDateTimeUtc()) { servers_.clear(); ++generation_; }
        if (servers_.empty()) state_ = "error"; else checkAll();   // the one from before is still good
      }
      probe();
      emit changed();
    });
  };
  (*fetch)(0);
}

void Servers::forget() {
  QFile::remove(cache());
  emit changed();
}

// ---- one server --------------------------------------------------------------------

// The only certificate accepted is the one in the signed list, under the name
// that belongs to it. Anything else ends before a byte is sent.
QNetworkReply* Servers::ask(const Server& s, const QString& path, const QByteArray& body) {
  QNetworkRequest q{QUrl(QString("https://%1:%2%3").arg(s.host).arg(s.api).arg(path))};
  q.setTransferTimeout(5000);
  q.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
  q.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
  q.setHeader(QNetworkRequest::UserAgentHeader, "CandyRoute");
  q.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  QSslConfiguration tls;
  tls.setProtocol(QSsl::TlsV1_3OrLater);
  tls.setCaCertificates({s.cert});
  tls.setPeerVerifyMode(QSslSocket::VerifyPeer);
  q.setSslConfiguration(tls);
  q.setPeerVerifyName(s.id + ".candyroute.internal");
  auto* r = body.isEmpty() ? direct_.get(q) : direct_.post(q, body);
  limit(r, kMaxAnswer);
  return r;
}

void Servers::check(Server& s) {
  auto* r = ask(s, "/v1/health");
  store_->contacted(s.host, tr("health of %1").arg(s.city));
  connect(r, &QNetworkReply::finished, this, [this, r, id = s.id, g = generation_] {
    r->deleteLater();
    if (g != generation_) return;
    auto* x = const_cast<Server*>(find(id));
    if (!x) return;
    const auto o = QJsonDocument::fromJson(read(r, kMaxAnswer)).object();
    const QString was = x->state;
    if (r->error() == QNetworkReply::NoError && o["id"].toString() == id) {
      x->state = o["accepting"].toBool() ? "online" : "full";
      x->load = qBound(0, o["load"].toInt(), 100);
      x->error.clear();
      x->proven = true;
      x->misses = 0;
    } else if (r->error() == QNetworkReply::SslHandshakeFailedError) {
      x->state = "offline"; x->error = tr("It couldn't prove that it is the real server, so it isn't used.");
    } else if (r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 429 && (++x->misses >= 2 || was == "checking")) {
      x->state = "offline"; x->error = tr("It doesn't answer.");
    }
    if (was == "checking" && x->state == "offline") store_->note(tr("%1 (%2): %3").arg(x->city, id, x->error));
    if (was != "checking" && was != x->state) store_->note(tr("%1 is %2.").arg(x->city, x->state == "online" ? tr("available") : x->state == "full" ? tr("full") : tr("not available")));
    emit changed();
  });
}

void Servers::checkAll() { for (auto& s : servers_) check(s); }

void Servers::probe() {
  if (!watching_) { if (prober_) prober_->set({}); return; }
  if (!prober_)
    prober_ = std::make_unique<cr::Prober>([this](const cr::ProbeResult& r) {
      QMetaObject::invokeMethod(this, [this, r] {
        const int i = r.key % 1000;
        if (r.key / 1000 == generation_ % 1000 && i < int(servers_.size())) servers_[size_t(i)].window.add({r.t, r.rtt});
      }, Qt::QueuedConnection);
    });
  std::vector<cr::ProbeSpec> specs;
  for (int i = 0; i < int(servers_.size()) && i < 999; ++i) {
    const auto& s = servers_[size_t(i)];
    specs.push_back({generation_ % 1000 * 1000 + i, "", s.host.toStdString(), s.tcp ? cr::Method::Tcp : cr::Method::Icmp, s.api, s.tcp ? 2.0 : 0.5});
  }
  prober_->set(specs);
}

void Servers::watch(bool on) {
  watching_ += on ? 1 : watching_ > 0 ? -1 : 0;
  if (state_ == "none") return;
  if (on && watching_ == 1) {
    ticks_ = 0;
    if (!fetched_.isValid() ? store_->prefs()["serverCheck"].toString() == "start" : fetched_.secsTo(QDateTime::currentDateTimeUtc()) > 600) refresh();
    else checkAll();
    tick_.start();
  }
  if (!watching_) tick_.stop();
  probe();
}

void Servers::tick() {
  ++ticks_;
  if (ticks_ % 15 == 0) checkAll();
  bool other = false;
  for (auto& s : servers_)                                       // answers over HTTPS but not to pings
    if (!s.tcp && s.state != "offline" && ticks_ >= 5) if (const auto w = s.window.summary(5); w.sent >= 6 && !w.received) { s.tcp = other = true; s.window.clear(); }
  if (other) probe();
  emit changed();
}

const Servers::Server* Servers::find(const QString& id) const {
  for (const auto& s : servers_) if (s.id == id) return &s;
  return nullptr;
}

bool Servers::allowed(const Server& s) const {
  const QString want = store_->prefs()["servers"].toString();
  return (want == "auto" && (area_ == "auto" || area_ == areaOf(s.country))) || want == "country:" + s.country || want == "server:" + s.id;
}

// ---- for the pages -----------------------------------------------------------------

static double cost(const Servers::Server& s) {   // a busy server is a slower server
  const auto w = s.window.summary(20);
  return w.received ? w.median + 2 * (std::isnan(w.jitter) ? 0 : w.jitter) + 6 * w.lossPct + std::max(0, s.load - 60) * 0.5 : 1e9;
}

QVariantList Servers::list() const {
  std::vector<const Server*> v;
  for (const auto& s : servers_) if (s.proven) v.push_back(&s);
  std::sort(v.begin(), v.end(), [](const Server* a, const Server* b) { return a->name != b->name ? a->name.localeAwareCompare(b->name) < 0 : a->city != b->city ? a->city < b->city : a->id < b->id; });
  QVariantList out;
  for (const auto* s : v) {
    const auto w = s->window.summary(20);
    out << QVariantMap{{"id", s->id}, {"country", s->country}, {"name", s->name}, {"city", s->city}, {"provider", s->provider}, {"host", s->host}, {"state", s->state}, {"error", s->error}, {"load", s->load},
                       {"ping", w.received && s->state != "offline" ? QVariant(w.median) : QVariant()}, {"checked", s->checked}, {"evidence", s->evidence}, {"allowed", allowed(*s)}};
  }
  return out;
}

int Servers::hidden() const { return int(std::count_if(servers_.begin(), servers_.end(), [](const Server& s) { return !s.proven && s.state != "checking"; })); }
bool Servers::checking() const { return std::any_of(servers_.begin(), servers_.end(), [](const Server& s) { return !s.proven && s.state == "checking"; }); }

QVariantList Servers::countries() const {
  QVariantList out;
  QStringList seen;
  for (const auto& v : list()) { const auto m = v.toMap(); if (!seen.contains(m["country"].toString())) { seen << m["country"].toString(); out << QVariantMap{{"code", m["country"]}, {"name", m["name"]}}; } }
  return out;
}

QString Servers::areaOf(const QString& c) {
  static const QHash<QString, QString> areas = {
      {"EU", "AD AL AT BA BE BG BY CH CY CZ DE DK EE ES FI FO FR GB GG GI GR HR HU IE IM IS IT JE LI LT LU LV MC MD ME MK MT NL NO PL PT RO RS RU SE SI SK SM UA VA XK"},
      {"NA", "BM CA CR CU DO GL GT HN HT JM MX NI PA PR SV US"}, {"SA", "AR BO BR CL CO EC GF GY PE PY SR UY VE"},
      {"ME", "AE BH IL IQ IR JO KW LB OM PS QA SA SY TR YE"}, {"OC", "AU FJ GU NC NZ PF PG"},
      {"AF", "AO BJ BW CD CI CM DJ DZ EG ET GA GH KE LY MA MG MU MZ NA NG RE RW SD SN TN TZ UG ZA ZM ZW"}};
  for (auto it = areas.begin(); it != areas.end(); ++it) if (it->split(' ').contains(c)) return it.key();
  return "AS";
}

QVariantList Servers::areas() const {
  QStringList there;
  for (const auto& s : servers_) if (s.proven && !there.contains(areaOf(s.country))) there << areaOf(s.country);
  QVariantList out{QVariantMap{{"id", "EU"}, {"text", tr("Europe")}}};
  for (const auto& [id, text] : {std::pair{"NA", tr("North America")}, {"SA", tr("South America")}, {"ME", tr("Middle East")}, {"AS", tr("Asia")}, {"OC", tr("Oceania")}, {"AF", tr("Africa")}})
    if (there.contains(id) || area_ == id) out << QVariantMap{{"id", id}, {"text", text}};
  out << QVariantMap{{"id", "auto"}, {"text", tr("Auto, the best anywhere")}};
  return out;
}

Servers::Scan Servers::scan() const {
  Scan c;
  if (store_->prefs()["servers"].toString() == "off") return c;
  for (const auto& s : servers_) if (allowed(s)) { ++c.asked; if (s.state == "online" && s.window.summary(20).received >= 3) ++c.answered; }
  return c;
}

QString Servers::best() const {
  const Server* b = nullptr;
  for (const auto& s : servers_) if (s.state == "online" && allowed(s) && cost(s) < 1e8 && (!b || cost(s) < cost(*b))) b = &s;
  return b ? b->id : QString();
}

QString Servers::validUntil() const { return expires_.isValid() ? QLocale(QLocale::English).toString(expires_.toLocalTime(), "d MMMM yyyy") : QString(); }

// ---- this device -------------------------------------------------------------------

void Servers::needDevice() {
  if (!device_.open.empty()) return;
  device_ = cr::newDeviceKey();
  if (needsPass()) saveDevice();                                 // without passes a new key every time is more private
}

QString Servers::deviceKey() const { return QString::fromStdString(device_.open); }

void Servers::saveDevice() const {
  if (!Store::writeJson(Store::configDir() + "/device.json", QJsonObject{{"secret", QString::fromStdString(device_.secret)}, {"pass", pass_}}, true)) store_->say(tr("This device's key couldn't be saved."));
}

static QJsonObject insideOf(const QString& pass) {
  if (!pass.startsWith("crp1.") || pass.count('.') != 2) return {};
  return QJsonDocument::fromJson(QByteArray::fromBase64(pass.section('.', 1, 1).toLatin1(), QByteArray::Base64UrlEncoding)).object();
}

QVariantMap Servers::pass() const {
  const auto o = insideOf(pass_);
  const auto until = QDateTime::fromSecsSinceEpoch(o["exp"].toInteger());
  const bool there = !o.isEmpty();
  return {{"there", there}, {"good", there && until > QDateTime::currentDateTime()}, {"until", there ? QLocale(QLocale::English).toString(until, "d MMMM yyyy") : QString()}};
}

QString Servers::setPass(const QString& text) {
  const QString p = text.simplified().remove(' ');
  const auto o = insideOf(p);
  if (o.isEmpty() || p.size() > 1024) return tr("That isn't a pass. It starts with crp1.");
  if (o["key"].toString() != deviceKey()) return tr("This pass is for another device. Ask for one with the key shown here.");
  if (o["exp"].toInteger() <= QDateTime::currentSecsSinceEpoch()) return tr("This pass has expired.");
  pass_ = p;                                                     // whether it is genuine, the servers decide
  saveDevice();
  emit changed();
  return {};
}

void Servers::removePass() { pass_.clear(); saveDevice(); emit changed(); }

void Servers::newDevice() {
  if (state_ == "none") return;
  pass_.clear();
  device_ = cr::newDeviceKey();
  if (needsPass()) saveDevice(); else QFile::remove(Store::configDir() + "/device.json");
  emit changed();
}

// ---- for the optimizer --------------------------------------------------------------

void Servers::prepare(std::function<void(const QStringList&)> done) {
  if (state_ == "none" || store_->prefs()["servers"].toString() == "off") { done({}); return; }
  if (state_ != "ready" || !fetched_.isValid() || fetched_.secsTo(QDateTime::currentDateTimeUtc()) > 600) refresh();
  watch(true);
  // long enough for the list, an answer from each server and a few round trips
  auto* t = new QTimer(this);
  t->setInterval(250);
  const double from = cr::monotonicNow();
  connect(t, &QTimer::timeout, this, [this, t, from, done] {
    const double waited = cr::monotonicNow() - from;
    int open = 0;
    for (const auto& s : servers_) if (allowed(s) && (s.state == "checking" || (s.state == "online" && s.window.summary(20).received < 3))) ++open;
    if (waited < 9 && (state_ == "loading" || open) && !(waited > 4 && !best().isEmpty())) return;
    t->deleteLater();
    std::vector<const Server*> v;
    for (const auto& s : servers_) if (allowed(s) && s.state == "online") v.push_back(&s);
    std::stable_sort(v.begin(), v.end(), [](const Server* a, const Server* b) { return cost(*a) < cost(*b); });
    QStringList ids;
    if (needsPass() && !pass()["good"].toBool()) { if (!v.empty()) store_->note(tr("The servers need a pass, so they weren't used.")); }
    else for (const auto* s : v) if (ids.size() < kMost) ids << s->id;
    watch(false);
    done(ids);
  });
  t->start();
}

void Servers::enroll(const QString& id, std::function<void(const Session&)> done) {
  const Server* s = find(id);
  if (!s) { done({tr("It is no longer on the list."), {}, 0}); return; }
  needDevice();
  QJsonObject q{{"key", deviceKey()}};
  if (needsPass()) q["pass"] = pass_;
  store_->contacted(s->host, tr("a tunnel to %1").arg(s->city));
  auto* r = ask(*s, "/v1/session", QJsonDocument(q).toJson(QJsonDocument::Compact));
  connect(r, &QNetworkReply::finished, this, [this, r, done] {
    r->deleteLater();
    const auto o = QJsonDocument::fromJson(read(r, kMaxAnswer)).object();
    Session a;
    if (r->error() == QNetworkReply::SslHandshakeFailedError) a.error = tr("It couldn't prove that it is the real server, so it isn't used.");
    else if (r->error() != QNetworkReply::NoError) a.error = o["error"].toString().isEmpty() ? tr("It doesn't answer.") : tr("It said: %1.").arg(o["error"].toString().simplified().left(100));
    else {
      a.address = o["address"].toString();
      a.mtu = o["mtu"].toInt();
      if (!cr::validIPv4(a.address.toStdString()) || cr::publicIPv4(a.address.toStdString()) || QHostAddress(a.address).isLoopback() || a.mtu < 1280 || a.mtu > 1420) a = {tr("Its answer made no sense."), {}, 0};
    }
    done(a);
  });
}
