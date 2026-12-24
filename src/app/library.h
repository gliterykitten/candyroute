// SPDX-License-Identifier: GPL-3.0-or-later
// The games: the built-in list (data/games.json), what Steam, Heroic and Lutris
// have installed, and the ones you add. Knows which of them is running, and keeps a profile
// for each.
#pragma once
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <functional>

#include "core/system.h"

class Library : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList games READ games NOTIFY gamesChanged)
  Q_PROPERTY(QStringList running READ running NOTIFY runningChanged)
  Q_PROPERTY(QVariantList regions READ regions CONSTANT)              // cities to measure to

 public:
  explicit Library(QObject* parent = nullptr);

  QVariantList games() const { return games_; }   // {id, name, note, steam, installed, from, custom, cover, favorite}
  QStringList running() const { return running_; }
  QVariantList regions() const { return regions_; }
  Q_INVOKABLE QVariantMap game(const QString& id) const;
  Q_INVOKABLE QVariantMap profile(const QString& id) const;   // {area, region, server, method, port, route, autoSwitch, favorite}
  Q_INVOKABLE void setProfile(const QString& id, const QString& key, const QVariant& value);
  Q_INVOKABLE void resetProfile(const QString& id);
  Q_INVOKABLE QString addGame(const QString& name, const QString& executable);   // "" or what is wrong
  Q_INVOKABLE void removeGame(const QString& id);
  Q_INVOKABLE QVariantList runningPrograms() const;           // candidates for "Add a game"
  Q_INVOKABLE void rescan();                                  // what Steam, Heroic and Lutris have installed
  Q_INVOKABLE QString launch(const QString& id) const;
  QString regionHost(const QString& id) const;
  QString regionName(const QString& id) const;

  std::vector<int> pids(const QString& id);                   // every process of the game; scans now
  void watch(bool on);

 signals:
  void gamesChanged();
  void runningChanged();
  void started(const QString& id);

 private:
  struct Game {
    QString id, name, note, args, from, heroic;                 // from: the launcher that installed it
    QStringList exe, dirs, files;                               // program names, the game's folders, exact programs; lower case
    int steam = 0;
    bool installed = false, custom = false;
  };
  void addInstalled(const QString& id, const QString& name, const QString& from, const std::function<void(Game&)>& fill);
  void scanHeroic();
  void scanLutris();
  void build();
  void tick();
  bool isGame(const Game& g, const cr::Proc& p) const;
  QList<Game> list_;
  QVariantList games_, regions_;
  QHash<QString, QVariantMap> profiles_;
  QStringList running_;
  cr::ProcScanner scanner_;
  QTimer timer_;
};
