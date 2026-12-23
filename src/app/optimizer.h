// SPDX-License-Identifier: GPL-3.0-or-later
// Runs one optimization from start to finish: finds what to measure, brings
// up every route, measures them side by side, picks one, keeps watching while
// the game runs, and puts everything back at the end.
#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantList>
#include <map>
#include <memory>
#include <set>

#include "servers.h"
#include "core/prober.h"
#include "core/selector.h"
#include "core/stats.h"
#include "core/trace.h"

class Library;
class Store;

class Optimizer : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString state READ state NOTIFY stateChanged)       // idle, starting, measuring, active, stopping
  Q_PROPERTY(QString status READ status NOTIFY stateChanged)     // one sentence
  Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)   // what went wrong, "" if nothing
  Q_PROPERTY(QString game READ game NOTIFY stateChanged)
  Q_PROPERTY(bool gameSeen READ gameSeen NOTIFY stateChanged)
  Q_PROPERTY(int slot READ slot NOTIFY stateChanged)             // the route in use
  Q_PROPERTY(QString matchOn READ matchOn NOTIFY stateChanged)   // an open match that stays on another route: that route's name
  Q_PROPERTY(QVariantMap target READ target NOTIFY stateChanged) // {text, ip, kind}
  Q_PROPERTY(QVariantList routes READ routes NOTIFY measured)
  Q_PROPERTY(QVariantMap sideBySide READ sideBySide NOTIFY measured)   // {direct, used, seconds}
  Q_PROPERTY(double progress READ progress NOTIFY measured)      // of the comparison, 0..1
  Q_PROPERTY(bool diagnosing READ diagnosing NOTIFY diagnosed)
  Q_PROPERTY(QVariantList findings READ findings NOTIFY diagnosed)
  Q_PROPERTY(bool tracing READ tracing NOTIFY traced)
  Q_PROPERTY(QVariantMap hops READ hops NOTIFY traced)           // {route, target, list, error}

 public:
  Optimizer(Store* store, Library* library, Servers* servers, QObject* parent = nullptr);
  ~Optimizer() override;

  QString state() const { return state_; }
  QString status() const { return status_; }
  QString problem() const { return problem_; }
  QString game() const { return game_; }
  bool gameSeen() const { return gameSeen_; }
  int slot() const { return slot_; }
  QString matchOn() const;
  QVariantMap target() const;
  QVariantList routes() const;
  QVariantMap sideBySide() const;
  double progress() const;
  bool diagnosing() const { return diagnosing_; }
  QVariantList findings() const { return findings_; }
  bool tracing() const { return tracing_; }
  QVariantMap hops() const { return hops_; }

  Q_INVOKABLE void start(const QString& game);     // Optimize
  Q_INVOKABLE void compare();                      // measure every route, change nothing
  Q_INVOKABLE void stop();
  Q_INVOKABLE void use(int slot);                  // a route picked by hand
  Q_INVOKABLE QVariantList series(int slot) const; // ping per second, -1 = lost
  Q_INVOKABLE void diagnose();
  Q_INVOKABLE void discover(int slot);             // the routers on the way

  static QVariantMap numbers(const cr::Summary& s);

 signals:
  void stateChanged();
  void measured();
  void diagnosed();
  void traced();
  void finished();

 private:
  struct Route { int slot = 0; QString name, kind, detail, device, setup, error, server; double asked = 0; bool ready = false; cr::Window window{90}; std::vector<double> series; };
  struct Target { std::string ip; QString text, kind; cr::Method method = cr::Method::Tcp; int port = 443; };

  void begin(const QString& game, bool compareOnly);
  void findTarget();
  void prepareRoutes();
  void setUp(const QStringList& servers);
  QString tunnel(int slot, const Servers::Server& s, const Servers::Session& a) const;
  void askAgain();
  void startHelper();
  void helperLine(const QString& line);
  void helperGone();
  void send(const QString& line);
  void measure();
  void decide();
  void probe(double rate);
  void tick();
  void adopt();
  void readFlows();
  void checkServer(const std::string& ip, int port, bool udp);
  void retarget(const Target& t);
  void switchTo(const cr::Decision& d, bool byHand);
  void setState(const QString& s, const QString& status);
  void end(const QString& why);
  void saveSession();
  Route* route(int slot);
  std::vector<cr::RouteView> views(double age) const;
  std::vector<cr::RouteView> onlyServers(const std::vector<cr::RouteView>& all) const;
  std::vector<cr::RouteView> withCurrent(const std::vector<cr::RouteView>& all) const;

  Store* store_;
  Library* library_;
  Servers* servers_;
  QString state_ = "idle", status_, problem_, game_;
  bool compareOnly_ = false, gameSeen_ = false, pinned_ = false, helperReady_ = false, restarted_ = false;
  int matchSlot_ = -1;                                          // the route of the busiest connection, -1: none seen
  int slot_ = 0, switches_ = 0, waiting_ = 0, run_ = 0, epoch_ = 0;
  Target target_;
  std::vector<Route> routes_;
  cr::Selector selector_;
  cr::Window directAll_{6 * 3600}, usedAll_{6 * 3600};
  QVariantMap sideBySide_;
  std::unique_ptr<cr::Prober> prober_;
  QProcess* helper_ = nullptr;
  QTimer tick_;
  int ticks_ = 0;
  double phaseStart_ = 0, goneSince_ = -1;
  QString startedAt_;
  double startedMono_ = 0, switchedAt_ = 0;
  std::set<int> adopted_;
  std::map<QString, qint64> flowPackets_, flowRate_;
  std::set<std::string> checked_;
  bool diagnosing_ = false, tracing_ = false;
  QVariantList findings_;
  QVariantMap hops_;
};
