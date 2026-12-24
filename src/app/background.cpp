// SPDX-License-Identifier: GPL-3.0-or-later
#include "background.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QDirIterator>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QLocalSocket>
#include <QPainter>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QWindow>

#include <unistd.h>

#include "library.h"
#include "optimizer.h"
#include "store.h"

// ---- the types of the two protocols -------------------------------------------------

struct TrayPixmap { int width = 0, height = 0; QByteArray data; };                  // (iiay)
using TrayPixmaps = QList<TrayPixmap>;
struct TrayTip { QString icon; TrayPixmaps pixmaps; QString title, text; };        // (sa(iiay)ss)
struct MenuLayout { int id = 0; QVariantMap properties; QList<QDBusVariant> children; };   // (ia{sv}av)
struct MenuItem { int id = 0; QVariantMap properties; };                           // (ia{sv})
using MenuItems = QList<MenuItem>;
struct MenuGone { int id = 0; QStringList names; };                                // (ias)
using MenuGones = QList<MenuGone>;
struct MenuEvent { int id = 0; QString what; QDBusVariant data; uint time = 0; };  // (isvu)
using MenuEvents = QList<MenuEvent>;
Q_DECLARE_METATYPE(TrayPixmap)
Q_DECLARE_METATYPE(TrayPixmaps)
Q_DECLARE_METATYPE(TrayTip)
Q_DECLARE_METATYPE(MenuLayout)
Q_DECLARE_METATYPE(MenuItem)
Q_DECLARE_METATYPE(MenuItems)
Q_DECLARE_METATYPE(MenuGone)
Q_DECLARE_METATYPE(MenuGones)
Q_DECLARE_METATYPE(MenuEvent)
Q_DECLARE_METATYPE(MenuEvents)

QDBusArgument& operator<<(QDBusArgument& a, const TrayPixmap& p) { a.beginStructure(); a << p.width << p.height << p.data; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, TrayPixmap& p) { a.beginStructure(); a >> p.width >> p.height >> p.data; a.endStructure(); return a; }
QDBusArgument& operator<<(QDBusArgument& a, const TrayTip& t) { a.beginStructure(); a << t.icon << t.pixmaps << t.title << t.text; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, TrayTip& t) { a.beginStructure(); a >> t.icon >> t.pixmaps >> t.title >> t.text; a.endStructure(); return a; }
QDBusArgument& operator<<(QDBusArgument& a, const MenuLayout& l) { a.beginStructure(); a << l.id << l.properties << l.children; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, MenuLayout& l) { a.beginStructure(); a >> l.id >> l.properties >> l.children; a.endStructure(); return a; }
QDBusArgument& operator<<(QDBusArgument& a, const MenuItem& i) { a.beginStructure(); a << i.id << i.properties; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, MenuItem& i) { a.beginStructure(); a >> i.id >> i.properties; a.endStructure(); return a; }
QDBusArgument& operator<<(QDBusArgument& a, const MenuGone& g) { a.beginStructure(); a << g.id << g.names; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, MenuGone& g) { a.beginStructure(); a >> g.id >> g.names; a.endStructure(); return a; }
QDBusArgument& operator<<(QDBusArgument& a, const MenuEvent& e) { a.beginStructure(); a << e.id << e.what << e.data << e.time; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, MenuEvent& e) { a.beginStructure(); a >> e.id >> e.what >> e.data >> e.time; a.endStructure(); return a; }

namespace {
const QString kWatcher = QStringLiteral("org.kde.StatusNotifierWatcher"), kWatcherPath = QStringLiteral("/StatusNotifierWatcher");
const QString kItemPath = QStringLiteral("/StatusNotifierItem"), kMenuPath = QStringLiteral("/MenuBar");

// The candy, with a small light while a game is being optimized.
QImage candy(int size, bool lit) {
  QImageReader r(QStringLiteral(":/assets/icons/candyroute.svg"));
  r.setScaledSize({size, size});
  QImage img = r.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
  if (lit && !img.isNull()) {
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const double d = size * 0.4;
    p.setPen(QPen(Qt::white, size * 0.07));
    p.setBrush(QColor(0x1f, 0xb5, 0x7a));
    p.drawEllipse(QRectF(size - d - size * 0.04, size - d - size * 0.04, d, d));
  }
  return img;
}

TrayPixmaps pixmaps(bool lit) {
  static TrayPixmaps made[2];
  if (made[lit].isEmpty())
    for (const int s : {16, 22, 24, 32, 48, 64}) {
      QImage img = candy(s, lit).convertToFormat(QImage::Format_ARGB32);
      TrayPixmap p{img.width(), img.height(), {}};
      for (int y = 0; y < img.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) for (const int v : {qAlpha(line[x]), qRed(line[x]), qGreen(line[x]), qBlue(line[x])}) p.data.append(char(v));   // always big-endian
      }
      made[lit] << p;
    }
  return made[lit];
}

QDBusMessage call(const QString& service, const QString& path, const QString& interface, const QString& method, const QVariantList& args = {}) {
  auto m = QDBusMessage::createMethodCall(service, path, interface, method);
  m.setArguments(args);
  return m;
}
}  // namespace

// ---- the icon -------------------------------------------------------------------------

class TrayItem : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
  Q_PROPERTY(QString Category READ category)
  Q_PROPERTY(QString Id READ id)
  Q_PROPERTY(QString Title READ title)
  Q_PROPERTY(QString Status READ status)
  Q_PROPERTY(int WindowId READ windowId)
  Q_PROPERTY(QString IconThemePath READ none)
  Q_PROPERTY(QString IconName READ none)
  Q_PROPERTY(TrayPixmaps IconPixmap READ icon)
  Q_PROPERTY(QString OverlayIconName READ none)
  Q_PROPERTY(TrayPixmaps OverlayIconPixmap READ noIcon)
  Q_PROPERTY(QString AttentionIconName READ none)
  Q_PROPERTY(TrayPixmaps AttentionIconPixmap READ noIcon)
  Q_PROPERTY(QString AttentionMovieName READ none)
  Q_PROPERTY(TrayTip ToolTip READ toolTip)
  Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
  Q_PROPERTY(QDBusObjectPath Menu READ menu)

 public:
  TrayItem(QObject* at, Background* b) : QDBusAbstractAdaptor(at), b_(b) {}
  QString category() const { return QStringLiteral("ApplicationStatus"); }
  QString id() const { return QStringLiteral("candyroute"); }
  QString title() const { return QStringLiteral("CandyRoute"); }
  QString status() const { return QStringLiteral("Active"); }
  int windowId() const { return 0; }
  QString none() const { return {}; }
  TrayPixmaps noIcon() const { return {}; }
  TrayPixmaps icon() const { return pixmaps(b_->optimizer_->step() >= 4); }
  TrayTip toolTip() const { return {QString(), {}, title(), b_->tip()}; }
  bool itemIsMenu() const { return false; }
  QDBusObjectPath menu() const { return QDBusObjectPath(kMenuPath); }

 public slots:
  void Activate(int, int) { b_->open(token_); token_.clear(); }
  void SecondaryActivate(int, int) { b_->open(token_); token_.clear(); }
  void ContextMenu(int, int) {}                       // the tray draws the menu from /MenuBar
  void Scroll(int, const QString&) {}
  void ProvideXdgActivationToken(const QString& t) { token_ = t.toUtf8(); }

 signals:
  void NewTitle();
  void NewIcon();
  void NewAttentionIcon();
  void NewOverlayIcon();
  void NewToolTip();
  void NewStatus(const QString& status);

 private:
  Background* b_;
  QByteArray token_;
};

// ---- its menu --------------------------------------------------------------------------

class TrayMenu : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
  Q_PROPERTY(uint Version READ version)
  Q_PROPERTY(QString TextDirection READ direction)
  Q_PROPERTY(QString Status READ status)
  Q_PROPERTY(QStringList IconThemePath READ themes)

 public:
  enum { Root, Now, Open, Start, Again, Stop, Line, Exit, Last };
  TrayMenu(QObject* at, Background* b) : QDBusAbstractAdaptor(at), b_(b) {}
  uint version() const { return 3; }
  QString direction() const { return QStringLiteral("ltr"); }
  QString status() const { return QStringLiteral("normal"); }
  QStringList themes() const { return {}; }
  void changed() {
    MenuItems now;
    for (int i = Now; i < Last; ++i) now << MenuItem{i, properties(i)};
    emit ItemsPropertiesUpdated(now, {});
  }

 private:
  QVariantMap properties(int id) const {
    const QString state = b_->optimizer_->state();
    switch (id) {
      case Root: return {{"children-display", "submenu"}};
      case Now: return {{"label", b_->now().replace("_", "__")}, {"enabled", false}, {"visible", true}};
      case Open: return {{"label", b_->tr("Open CandyRoute")}, {"enabled", true}, {"visible", true}};
      case Start: return {{"label", b_->tr("Start Optimization")}, {"enabled", state == "idle" && !b_->leaving_}, {"visible", true}};
      case Again: return {{"label", b_->tr("Reconnect")}, {"enabled", state == "active"}, {"visible", true}};
      case Stop: return {{"label", b_->tr("Disconnect")}, {"enabled", state != "idle" && state != "stopping"}, {"visible", true}};
      case Line: return {{"type", "separator"}, {"visible", true}};
      case Exit: return {{"label", b_->tr("Exit CandyRoute")}, {"enabled", !b_->leaving_}, {"visible", true}};
      default: return {};
    }
  }
  static QVariantMap only(const QVariantMap& all, const QStringList& names) {
    if (names.isEmpty()) return all;
    QVariantMap out;
    for (const auto& n : names) if (all.contains(n)) out[n] = all[n];
    return out;
  }
  bool act(int id, const QString& what) {
    if (id <= Root || id >= Last) return false;
    if (what != "clicked") return true;
    // after the answer: a tray waits for it
    if (id == Open) QTimer::singleShot(0, b_, [b = b_] { b->open(); });
    if (id == Start) QTimer::singleShot(0, b_, &Background::startOptimizing);
    if (id == Again) QTimer::singleShot(0, b_->optimizer_, &Optimizer::reconnect);
    if (id == Stop) QTimer::singleShot(0, b_->optimizer_, &Optimizer::stop);
    if (id == Exit) QTimer::singleShot(0, b_, &Background::leave);
    return true;
  }

 public slots:
  uint GetLayout(int parent, int depth, const QStringList& names, MenuLayout& layout) {
    layout = {parent, only(properties(parent), names), {}};
    if (parent == Root && depth != 0)
      for (int i = Now; i < Last; ++i) layout.children << QDBusVariant(QVariant::fromValue(MenuLayout{i, only(properties(i), names), {}}));
    return 1;
  }
  MenuItems GetGroupProperties(const QList<int>& ids, const QStringList& names) {
    MenuItems out;
    for (int i = Root; i < Last; ++i) if (ids.isEmpty() || ids.contains(i)) out << MenuItem{i, only(properties(i), names)};
    return out;
  }
  QDBusVariant GetProperty(int id, const QString& name) { return QDBusVariant(properties(id).value(name, QString())); }
  void Event(int id, const QString& what, const QDBusVariant&, uint) { act(id, what); }
  QList<int> EventGroup(const MenuEvents& events) {
    QList<int> unknown;
    for (const auto& e : events) if (!act(e.id, e.what)) unknown << e.id;
    return unknown;
  }
  bool AboutToShow(int) { return false; }
  QList<int> AboutToShowGroup(const QList<int>&, QList<int>& unknown) { unknown.clear(); return {}; }

 signals:
  void ItemsPropertiesUpdated(const MenuItems& updated, const MenuGones& removed);
  void LayoutUpdated(uint revision, int parent);
  void ItemActivationRequested(int id, uint time);

 private:
  Background* b_;
};

// ---- one instance -------------------------------------------------------------------------

QString Single::place(const char* end) {
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
  return (dir.isEmpty() ? QDir::tempPath() + "/candyroute-" + QString::number(getuid()) : dir + "/candyroute") + end;
}

bool Single::first(bool quiet) {
  lock_ = std::make_unique<QLockFile>(place(".lock"));
  lock_->setStaleLockTime(0);                       // held for as long as its owner lives, and no longer
  if (lock_->tryLock(100)) return true;
  if (lock_->error() != QLockFile::LockFailedError) return true;   // nowhere to put a lock: better two than none
  lock_.reset();
  if (quiet) return false;
  for (int i = 0; i < 20; ++i) {                    // the other one may still be opening
    QLocalSocket s;
    s.connectToServer(place(".sock"));
    if (s.waitForConnected(250)) {
      s.write("show " + qgetenv("XDG_ACTIVATION_TOKEN") + "\n");
      s.waitForBytesWritten(1000);
      s.disconnectFromServer();
      return false;
    }
    QThread::msleep(100);
  }
  std::fprintf(stderr, "CandyRoute is already running, but doesn't answer.\n");
  return false;
}

void Single::onCall(std::function<void(const QByteArray&)> show) {
  if (!lock_) return;
  QLocalServer::removeServer(place(".sock"));       // of one that crashed: the lock is ours
  server_ = std::make_unique<QLocalServer>();
  server_->setSocketOptions(QLocalServer::UserAccessOption);
  QObject::connect(server_.get(), &QLocalServer::newConnection, server_.get(), [this, show] {
    while (QLocalSocket* s = server_->nextPendingConnection()) {
      QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
      const auto read = [s, show] { if (s->canReadLine()) if (const QByteArray l = s->readLine(4096).trimmed(); l.startsWith("show")) show(l.mid(5)); };
      QObject::connect(s, &QLocalSocket::readyRead, s, read);
      read();
    }
  });
  server_->listen(place(".sock"));
}

void Single::letGo() { server_.reset(); lock_.reset(); }

// ---- the background --------------------------------------------------------------------------

Background::Background(Store* store, Library* library, Optimizer* optimizer, QObject* parent) : QObject(parent), store_(store), library_(library), optimizer_(optimizer) {
  late_.setSingleShot(true);
  limit_.setSingleShot(true);
  connect(&limit_, &QTimer::timeout, qApp, [] { QCoreApplication::exit(0); });
}

Background::~Background() {
  if (enlisted_) QDBusConnection::sessionBus().unregisterObject(kItemPath), QDBusConnection::sessionBus().unregisterObject(kMenuPath);
}

void Background::attach(QWindow* window) {
  window_ = window;
  qApp->installEventFilter(this);
  connect(optimizer_, &Optimizer::stateChanged, this, &Background::refresh);
  connect(optimizer_, &Optimizer::finished, this, [this] { if (leaving_) QCoreApplication::exit(0); });
  // what the window would say, said by the desktop while there is no window
  connect(store_, &Store::toast, this, [this](const QString& text) { if (window_ && !window_->isVisible()) notify(text); });
  // AppImages get moved: keep the entry pointing at this one
  if (QFile f(autostartFile()); f.open(QIODevice::ReadOnly)) if (const auto had = f.readAll(); had != autostartEntry(program()) && !had.contains("Hidden=true")) { f.close(); setAtLogin(true); }

  auto bus = QDBusConnection::sessionBus();
  if (bus.isConnected()) {
    qDBusRegisterMetaType<TrayPixmap>(); qDBusRegisterMetaType<TrayPixmaps>(); qDBusRegisterMetaType<TrayTip>();
    qDBusRegisterMetaType<MenuLayout>(); qDBusRegisterMetaType<MenuItem>(); qDBusRegisterMetaType<MenuItems>();
    qDBusRegisterMetaType<MenuGone>(); qDBusRegisterMetaType<MenuGones>(); qDBusRegisterMetaType<MenuEvent>(); qDBusRegisterMetaType<MenuEvents>();
    qDBusRegisterMetaType<QList<QDBusVariant>>(); qDBusRegisterMetaType<QList<int>>();
    auto *itemAt = new QObject(this), *menuAt = new QObject(this);
    item_ = new TrayItem(itemAt, this);
    menu_ = new TrayMenu(menuAt, this);
    enlisted_ = bus.registerObject(kItemPath, itemAt) && bus.registerObject(kMenuPath, menuAt);
    // trays come and go: a bar is restarted, or starts after CandyRoute at login
    watcher_ = new QDBusServiceWatcher(kWatcher, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher_, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString&, const QString&, const QString& now) { if (now.isEmpty()) setTray(false); else enlist(); });
    bus.connect(kWatcher, kWatcherPath, kWatcher, "StatusNotifierHostRegistered", this, SLOT(enlistAgain()));
    bus.connect(kWatcher, kWatcherPath, kWatcher, "StatusNotifierHostUnregistered", this, SLOT(lookAgain()));
    enlist();
  }
  if (hidden_) {      // nobody should have to look for a window that never came
    connect(&late_, &QTimer::timeout, this, [this] { if (!tray_ && window_ && !window_->isVisible()) { store_->note(tr("There is no tray to start in, so the window is opened.")); open(); } });
    late_.start(30000);
  }
}

void Background::enlist() {
  if (!enlisted_) return;
  auto bus = QDBusConnection::sessionBus();
  auto* w = new QDBusPendingCallWatcher(bus.asyncCall(call(kWatcher, kWatcherPath, kWatcher, "RegisterStatusNotifierItem", {bus.baseService()})), this);
  connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
    const bool ok = !QDBusPendingReply<>(*w).isError();
    w->deleteLater();
    if (ok) look(); else setTray(false);
  });
}

// Being on the list isn't enough, somebody has to show it.
void Background::look() {
  auto* w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call(kWatcher, kWatcherPath, "org.freedesktop.DBus.Properties", "Get", {kWatcher, QStringLiteral("IsStatusNotifierHostRegistered")})), this);
  connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
    const QDBusPendingReply<QDBusVariant> r = *w;
    w->deleteLater();
    setTray(!r.isError() && r.value().variant().toBool());
  });
}

void Background::enlistAgain() { enlist(); }
void Background::lookAgain() { look(); }

void Background::setTray(bool on) {
  if (tray_ == on) return;
  tray_ = on;
  if (on) late_.stop();
  // a bar that restarts is back within seconds
  else if (window_ && !window_->isVisible() && !leaving_) QTimer::singleShot(8000, this, [this] { if (!tray_ && !leaving_ && !window_->isVisible()) notify(tr("The tray is gone, but CandyRoute is still running. Open it again from your app menu to see its window.")); });
  emit trayChanged();
}

// The first line of the menu: the game, and the relay it has.
QString Background::now() const {
  const QString id = optimizer_->state() == "idle" ? store_->prefs()["game"].toString() : optimizer_->game();
  const QString game = library_->game(id)["name"].toString(), relay = optimizer_->relay()["name"].toString();
  return game.isEmpty() ? optimizer_->phaseName() : relay.isEmpty() ? tr("%1: %2").arg(game, optimizer_->phaseName()) : tr("%1 over %2: %3").arg(game, relay, optimizer_->phaseName());
}

QString Background::tip() const { return optimizer_->phaseName() + ". " + optimizer_->phaseText(); }

void Background::refresh() {
  if (!item_) return;
  const bool lit = optimizer_->step() >= 4, was = said_.startsWith("lit");
  const QString now_ = QString(lit ? "lit" : "") + optimizer_->state() + (leaving_ ? "!" : "") + now() + tip();
  if (now_ == said_) return;
  said_ = now_;
  if (lit != was) emit item_->NewIcon();
  emit item_->NewToolTip();
  menu_->changed();
}

// Closed on purpose by the user, so the window never comes to the front by itself.
void Background::notify(const QString& text) {
  auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) return;
  const QImage img = candy(64, false).convertToFormat(QImage::Format_RGBA8888);
  QDBusArgument pic;                                 // (iiibiiay)
  pic.beginStructure();
  pic << img.width() << img.height() << int(img.bytesPerLine()) << true << 8 << 4 << QByteArray(reinterpret_cast<const char*>(img.constBits()), img.sizeInBytes());
  pic.endStructure();
  auto* w = new QDBusPendingCallWatcher(bus.asyncCall(call("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "Notify",
      {QStringLiteral("CandyRoute"), note_, QString(), QStringLiteral("CandyRoute"), text.toHtmlEscaped(), QStringList(),
       QVariantMap{{"image-data", QVariant::fromValue(pic)}, {"desktop-entry", "candyroute"}}, 7000})), this);
  connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) { const QDBusPendingReply<uint> r = *w; if (!r.isError()) note_ = r.value(); w->deleteLater(); });
}

void Background::sentAway() {
  if (store_->prefs()["trayTold"].toBool()) return;
  store_->setPref("trayTold", true);
  notify(tr("CandyRoute keeps running in the tray. To end it, right-click the candy and choose Exit CandyRoute."));
}

void Background::open(const QByteArray& token) {
  if (leaving_) return;
  if (!token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token);
  emit reveal();
}

void Background::startOptimizing() {
  if (optimizer_->state() != "idle") return;
  const QString game = store_->prefs()["game"].toString();
  if (library_->game(game).isEmpty()) { emit pageWanted("games"); open(); store_->say(tr("Choose a game first.")); return; }
  optimizer_->start(game);
}

void Background::leave() {
  if (leaving_) return;
  leaving_ = true;
  emit leavingChanged();
  if (window_) window_->hide();
  refresh();
  if (optimizer_->state() == "idle") { QCoreApplication::exit(0); return; }
  limit_.start(12000);                               // the helper cleans up by itself once the app is gone
  if (optimizer_->state() != "stopping") optimizer_->stop();   // finished() then ends it
}

// Logging out or another program asks CandyRoute to quit: the same careful way.
bool Background::eventFilter(QObject* o, QEvent* e) {
  if (o == qApp && e->type() == QEvent::Quit) { leave(); return true; }
  return QObject::eventFilter(o, e);
}

bool Background::seesMinimize() const { return QGuiApplication::platformName() == "xcb"; }

// ---- at login ---------------------------------------------------------------------------------

QString Background::program() { return Store::appImage().isEmpty() ? QCoreApplication::applicationFilePath() : Store::appImage(); }
QString Background::autostartFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart/candyroute.desktop"; }

QByteArray Background::autostartEntry(const QString& program) {
  QString p;
  for (const QChar c : program) {
    if (c == '%') p += "%%";
    else if (c == '\\') p += "\\\\\\\\";               // escaped once for the quotes and once for the file
    else if (c == '"' || c == '`' || c == '$') p += QString("\\\\") + c;
    else p += c;
  }
  return "[Desktop Entry]\nType=Application\nName=CandyRoute\nComment=Opens in the tray when you log in\nExec=\"" + p.toUtf8() + "\" --tray\nIcon=candyroute\nTerminal=false\nX-KDE-autostart-after=panel\n";
}

bool Background::atLogin() const { return QFile::exists(autostartFile()); }

void Background::setAtLogin(bool on) {
  const QString path = autostartFile();
  if (on) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(autostartEntry(program())) < 0 || !f.commit()) store_->say(tr("%1 couldn't be written.").arg(path));
  } else if (!QFile::remove(path) && QFile::exists(path)) {
    store_->say(tr("%1 couldn't be removed.").arg(path));
  }
  emit atLoginChanged();
}

// Hyprland doesn't read autostart entries, unless a session manager such as uwsm does.
QString Background::loginHint() const {
  if (!atLogin() || !qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("Hyprland", Qt::CaseInsensitive)) return {};
  QProcess p;
  p.start("systemctl", {"--user", "--quiet", "is-active", "xdg-desktop-autostart.target"});
  if (p.waitForFinished(1500) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return {};
  p.kill();
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/hypr";
  for (QDirIterator it(dir, {"*.conf", "*.lua"}, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks); it.hasNext();) {
    QFile f(it.next());
    if (!f.open(QIODevice::ReadOnly)) continue;
    for (const auto& line : f.read(1 << 20).split('\n')) if (const auto l = line.trimmed(); !l.startsWith('#') && !l.startsWith("--") && l.contains(program().toUtf8()) && l.contains("--tray")) return {};
  }
  return tr("Hyprland doesn't start programs from this setting by itself. Add this line to %1:").arg(QFile::exists(dir + "/hyprland.lua") ? "~/.config/hypr/hyprland.lua" : QFile::exists(dir + "/config/autostart.conf") ? "~/.config/hypr/config/autostart.conf" : "~/.config/hypr/hyprland.conf");
}

QString Background::loginLine() const {
  const QString command = "'" + program().replace("'", "'\\''") + "' --tray";
  if (!QFile::exists(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/hypr/hyprland.lua")) return "exec-once = " + command;
  return "hl.on(\"hyprland.start\", function () hl.exec_cmd([[" + command + "]]) end)";
}

void Background::copyLoginLine() { QGuiApplication::clipboard()->setText(loginLine()); store_->say(tr("The line was copied.")); }

#include "background.moc"
