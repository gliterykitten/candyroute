// SPDX-License-Identifier: GPL-3.0-or-later
// CandyRoute without its window: the tray icon and its menu, one instance at a
// time, opening at login, and the one way out that puts the network back.
//
// The tray speaks the StatusNotifierItem and dbusmenu protocols directly, which
// is what Plasma and the bars used with Hyprland (Waybar and others) show. The
// window is only ever hidden while a tray really shows the icon.
#pragma once
#include <QImage>
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>
#include <memory>

class Store;
class Library;
class Optimizer;
class QDBusServiceWatcher;
class QWindow;

// Makes sure that only one CandyRoute runs per user. A second start asks the
// first one to show its window instead.
class Single {
 public:
  // False: another one runs, and has been told (unless `quiet`).
  bool first(bool quiet);
  void onCall(std::function<void(const QByteArray& token)> show);
  void letGo();                                     // before starting its own successor

 private:
  static QString place(const char* end);
  std::unique_ptr<QLockFile> lock_;
  std::unique_ptr<QLocalServer> server_;
};

class Background : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool tray READ tray NOTIFY trayChanged)                 // an icon is really on show
  Q_PROPERTY(bool startHidden READ startHidden CONSTANT)
  Q_PROPERTY(bool leaving READ leaving NOTIFY leavingChanged)
  Q_PROPERTY(bool atLogin READ atLogin WRITE setAtLogin NOTIFY atLoginChanged)
  Q_PROPERTY(QString loginHint READ loginHint NOTIFY atLoginChanged)   // what this desktop needs besides, or ""
  Q_PROPERTY(QString loginLine READ loginLine NOTIFY atLoginChanged)
  Q_PROPERTY(bool seesMinimize READ seesMinimize CONSTANT)           // Wayland doesn't tell programs

 public:
  Background(Store* store, Library* library, Optimizer* optimizer, QObject* parent = nullptr);
  ~Background() override;

  void begin(bool hidden) { hidden_ = hidden; }                      // before the window is made
  void attach(QWindow* window);                                      // after: the icon appears

  bool tray() const { return tray_; }
  bool startHidden() const { return hidden_; }
  bool leaving() const { return leaving_; }
  bool atLogin() const;
  void setAtLogin(bool on);
  QString loginHint() const;
  QString loginLine() const;
  bool seesMinimize() const;

  Q_INVOKABLE void sentAway();                                       // the window was hidden: says where it went, once
  Q_INVOKABLE void leave();                                          // stops optimizing, puts the network back, ends
  Q_INVOKABLE void copyLoginLine();
  void open(const QByteArray& token = {});                           // shows the window
  void startOptimizing();

  static QString autostartFile();
  static QByteArray autostartEntry(const QString& program);

 signals:
  void trayChanged();
  void leavingChanged();
  void atLoginChanged();
  void reveal();                                                     // the window shows itself
  void pageWanted(const QString& id);

 protected:
  bool eventFilter(QObject* o, QEvent* e) override;

 private slots:
  void enlistAgain();
  void lookAgain();

 private:
  friend class TrayItem;
  friend class TrayMenu;
  void look();                                                       // is there a tray?
  void enlist();
  void setTray(bool on);
  void refresh();
  void notify(const QString& text);
  QString now() const;
  QString tip() const;
  static QString program();

  Store* store_;
  Library* library_;
  Optimizer* optimizer_;
  QWindow* window_ = nullptr;
  class TrayItem* item_ = nullptr;
  class TrayMenu* menu_ = nullptr;
  QDBusServiceWatcher* watcher_ = nullptr;
  QTimer late_, limit_;
  bool tray_ = false, enlisted_ = false, hidden_ = false, leaving_ = false;
  QString said_;                                                     // what the tray shows now
  uint note_ = 0;
};
