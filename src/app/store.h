// SPDX-License-Identifier: GPL-3.0-or-later
// What CandyRoute remembers: settings, relays, past sessions and the log.
// Plain JSON under ~/.config/candyroute and ~/.local/share/candyroute.
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <optional>

#include "core/wgconf.h"

class Store : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap prefs READ prefs NOTIFY prefsChanged)
  Q_PROPERTY(QVariantList relays READ relays NOTIFY relaysChanged)
  Q_PROPERTY(QVariantList sessions READ sessions NOTIFY sessionsChanged)
  Q_PROPERTY(QStringList log READ log NOTIFY logChanged)
  Q_PROPERTY(QString version READ version CONSTANT)

 public:
  explicit Store(QObject* parent = nullptr);
  ~Store() override;

  QVariantMap prefs() const { return prefs_; }
  Q_INVOKABLE void setPref(const QString& key, const QVariant& value);
  Q_INVOKABLE void resetPrefs();

  QVariantList relays() const;                                          // without the keys
  Q_INVOKABLE QString addRelay(const QString& name, const QString& conf);   // "" or what is wrong
  Q_INVOKABLE QString addRelayFile(const QUrl& file);
  Q_INVOKABLE void editRelay(const QString& id, const QVariantMap& changes);   // name, enabled
  Q_INVOKABLE void removeRelay(const QString& id);
  struct Relay { QString id, name; cr::WgConf conf; };
  QList<Relay> enabledRelays() const;

  QVariantList sessions() const { return sessions_; }                   // newest first
  void addSession(const QVariantMap& s);
  Q_INVOKABLE void clearSessions();
  Q_INVOKABLE QString exportSessions(const QUrl& file) const;           // CSV

  QStringList log() const { return log_; }                              // newest first
  Q_INVOKABLE void say(const QString& text);                            // log + toast
  void note(const QString& text);                                       // log only
  Q_INVOKABLE void copy(const QString& text) const;
  Q_INVOKABLE QString readText(const QString& resource) const;
  QString version() const { return QStringLiteral(CR_VERSION); }

  static QString configDir();
  static QString dataDir();
  static bool writeJson(const QString& path, const QJsonValue& v, bool secret = false);
  static QJsonValue readJson(const QString& path);

 signals:
  void prefsChanged();
  void relaysChanged();
  void sessionsChanged();
  void logChanged();
  void toast(const QString& text);

 private:
  void saveRelays();
  QVariantMap prefs_;
  QJsonArray relays_;
  QVariantList sessions_;
  QStringList log_;
  QTimer save_;
};
