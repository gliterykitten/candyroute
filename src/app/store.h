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
  Q_PROPERTY(QVariantList contacts READ contacts NOTIFY contactsChanged)   // who CandyRoute talked to since it opened
  Q_PROPERTY(QString version READ version CONSTANT)
  Q_PROPERTY(int sizeAtStart READ sizeAtStart CONSTANT)                 // the interface size this window was opened with

 public:
  explicit Store(QObject* parent = nullptr);
  ~Store() override;

  QVariantMap prefs() const { return prefs_; }
  Q_INVOKABLE QUrl saveAs(const QString& name) const;   // where a file window starts, with a name that is still free
  Q_INVOKABLE void setPref(const QString& key, const QVariant& value);
  Q_INVOKABLE void resetPrefs();                                        // the network ones
  int sizeAtStart() const { return sizeAtStart_; }
  Q_INVOKABLE void restart();                                           // closes and starts CandyRoute again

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
  Q_INVOKABLE void clearLog();
  Q_INVOKABLE QString exportSessions(const QUrl& file) const;           // CSV

  QStringList log() const { return log_; }                              // newest first
  Q_INVOKABLE void say(const QString& text);                            // log + toast
  void note(const QString& text);                                       // log only
  QVariantList contacts() const { return contacts_; }                   // {host, why, times}
  void contacted(const QString& host, const QString& why);
  Q_INVOKABLE void copy(const QString& text) const;
  Q_INVOKABLE QString readText(const QString& resource) const;
  Q_INVOKABLE static QString path(const QUrl& file) { return file.toLocalFile(); }
  Q_INVOKABLE static QUrl address(const QString& path) { return QUrl::fromLocalFile(path); }
  QString version() const { return QStringLiteral(CR_VERSION); }

  static QString configDir();
  static QString dataDir();
  static QString appImage();        // the AppImage file this runs from, or empty
  static bool writeJson(const QString& path, const QJsonValue& v, bool secret = false);
  static QJsonValue readJson(const QString& path);

 signals:
  void prefsChanged();
  void relaysChanged();
  void sessionsChanged();
  void logChanged();
  void contactsChanged();
  void restarting();              // the next CandyRoute starts in a moment
  void toast(const QString& text);

 private:
  void saveRelays();
  QVariantMap prefs_;
  int sizeAtStart_ = 100;
  QJsonArray relays_;
  QVariantList sessions_;
  QStringList log_;
  QVariantList contacts_;
  QTimer save_;
};
