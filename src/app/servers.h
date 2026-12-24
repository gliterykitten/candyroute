// SPDX-License-Identifier: GPL-3.0-or-later
// CandyRoute's own routing servers. Only servers from a list signed with the
// key built into the app exist here; each one must also prove who it is with
// the certificate that list names, every time. Nothing is ever shown that
// wasn't answered by a real server.
#pragma once
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSslCertificate>
#include <QTimer>
#include <QVariantMap>
#include <functional>
#include <memory>

#include "core/keys.h"
#include "core/prober.h"
#include "core/stats.h"

class Store;

class Servers : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString state READ state NOTIFY changed)            // none (no network exists yet), loading, ready, error
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(QVariantList list READ list NOTIFY changed)         // only those that proved who they are since the app opened
  Q_PROPERTY(int hidden READ hidden NOTIFY changed)              // on the signed list, but they didn't
  Q_PROPERTY(bool checking READ checking NOTIFY changed)
  Q_PROPERTY(QVariantList countries READ countries NOTIFY changed)
  Q_PROPERTY(QVariantList areas READ areas NOTIFY changed)       // parts of the world with a server that proved itself: {id, text}
  Q_PROPERTY(QString best READ best NOTIFY changed)              // the recommended one, "" if none answers
  Q_PROPERTY(QString validUntil READ validUntil NOTIFY changed)
  Q_PROPERTY(bool needsPass READ needsPass NOTIFY changed)
  Q_PROPERTY(QVariantMap pass READ pass NOTIFY changed)          // {there, until, days}
  Q_PROPERTY(QString contact READ contact NOTIFY changed)
  Q_PROPERTY(QString deviceKey READ deviceKey NOTIFY changed)    // the public half, to ask for a pass

 public:
  explicit Servers(Store* store, QObject* parent = nullptr);
  ~Servers() override;

  struct Server {
    QString id, country, name, city, provider, host, checked, evidence;
    int api = 0, port = 0;
    std::string key;
    QSslCertificate cert;
    // what it said and what was measured
    QString state = "checking", error;                           // checking, online, full, offline
    bool proven = false;                                         // it answered with its own certificate
    int load = 0, misses = 0;
    bool tcp = false;                                            // it doesn't answer pings, so handshakes are timed
    cr::Window window{30};
  };

  QString state() const { return state_; }
  QString problem() const { return problem_; }
  QVariantList list() const;
  int hidden() const;
  bool checking() const;
  QVariantList countries() const;
  QVariantList areas() const;
  QString best() const;
  /// Where to look for servers: "auto" for everywhere, or an area. A country or a server you chose goes first.
  void setArea(const QString& a) { if (area_ != a) { area_ = a; emit changed(); } }
  static QString areaOf(const QString& country);
  struct Scan { int asked = 0, answered = 0; };
  Scan scan() const;                                             // of those the settings allow
  QString validUntil() const;
  bool needsPass() const { return access_ == "pass"; }
  QVariantMap pass() const;
  QString contact() const { return contact_; }
  QString deviceKey() const;

  Q_INVOKABLE void refresh();                                    // the list, then every server
  Q_INVOKABLE void watch(bool on);                               // measure them for as long as someone looks
  Q_INVOKABLE QString setPass(const QString& text);              // "" or what is wrong
  Q_INVOKABLE void removePass();
  Q_INVOKABLE void newDevice();                                  // another key, so nothing links to the old one
  void forget();                                                 // the saved list

  /// Checks and measures the servers the settings allow, then hands over the
  /// ids that are usable now, best first.
  void prepare(std::function<void(const QStringList&)> done);
  struct Session { QString error, address; int mtu = 0; };
  /// Asks a server to let this device in.
  void enroll(const QString& id, std::function<void(const Session&)> done);
  const Server* find(const QString& id) const;
  const std::string& secret() const { return device_.secret; }

  /// The list if it is genuine, current and not older than `atLeast`; else why not.
  static QString openList(const QByteArray& file, const QByteArray& key, qint64 atLeast, const QDateTime& now, QJsonObject* out);

 signals:
  void changed();

 private:
  QString accept(const QByteArray& file, qint64 atLeast);
  void check(Server& s);
  void checkAll();
  void probe();
  void tick();
  bool allowed(const Server& s) const;
  void saveDevice() const;
  void needDevice();
  QNetworkReply* ask(const Server& s, const QString& path, const QByteArray& body = {});
  QString cache() const;

  Store* store_;
  QNetworkAccessManager net_, direct_;                           // direct: a proxy in between would answer for the server
  QStringList urls_;
  QByteArray key_;
  QSslCertificate listCert_;                                     // for a list on a server with a certificate of its own
  QString state_ = "none", area_ = "EU", problem_, access_, contact_, pass_;
  qint64 serial_ = 0;
  QDateTime expires_, fetched_;
  std::vector<Server> servers_;
  int generation_ = 0;                                           // answers for an older list are ignored
  mutable cr::KeyPair device_;
  std::unique_ptr<cr::Prober> prober_;
  QTimer tick_;
  int watching_ = 0, ticks_ = 0;
};
