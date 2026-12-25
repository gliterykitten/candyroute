// SPDX-License-Identifier: GPL-3.0-or-later
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonObject>
#include <QSocketNotifier>
#include <sys/prctl.h>
#include <csignal>
#include <cstdio>
#include <unistd.h>

#include "shell.h"

static int gAsked[2];

int main(int argc, char** argv) {
  prctl(PR_SET_NAME, "candyroute");   // inside an AppImage it would be called "AppRun"
  for (int i = 1; i < argc; ++i) {   // these need no screen
    if (!qstrcmp(argv[i], "--version")) { printf("CandyRoute %s\n", CR_VERSION); return 0; }
    if (!qstrcmp(argv[i], "--help")) { printf("candyroute [--tray]   --tray: start without a window, in the system tray\n"); return 0; }
  }
  QCoreApplication::setApplicationName("candyroute");
  QCoreApplication::setApplicationVersion(CR_VERSION);
  {   // the interface size has to be known before the application exists
    const int size = Store::readJson(Store::configDir() + "/settings.json").toObject().value("uiSize").toInt(100);
    if (size != 100 && size >= 80 && size <= 200 && !qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) qputenv("QT_SCALE_FACTOR", QByteArray::number(size / 100.0));
  }
  QQuickWindow::setDefaultAlphaBuffer(true);
  // Newer systems keep the keyboard layouts elsewhere and leave a link behind.
  // The AppImage's library only knows the old place, and Qt crashes without them.
  if (const char* now = "/usr/share/xkeyboard-config-2"; !qEnvironmentVariableIsSet("XKB_CONFIG_ROOT") && !QFileInfo("/usr/share/X11/xkb").isDir() && QFileInfo(now).isDir()) qputenv("XKB_CONFIG_ROOT", now);
  QGuiApplication app(argc, argv);
  QGuiApplication::setApplicationDisplayName("CandyRoute");
  QGuiApplication::setDesktopFileName("candyroute");
  QGuiApplication::setWindowIcon(QIcon(":/assets/icons/candyroute.svg"));
  const bool hidden = app.arguments().contains("--tray");
  Single single;
  if (!single.first(hidden)) return 0;
  QGuiApplication::setQuitOnLastWindowClosed(false);

  Shell shell;
  shell.background.begin(hidden);
  shell.library.watch(true);
  QQuickWindow* window = shell.open();
  if (!window) return 1;
  shell.background.attach(window);
  single.onCall([&shell](const QByteArray& token) { shell.background.open(token); });
  QObject::connect(&shell.store, &Store::restarting, &shell.store, [&single] { single.letGo(); });

  // ended by the system or a terminal: the same way out as Exit
  if (pipe(gAsked) == 0) {
    for (const int s : {SIGTERM, SIGINT, SIGHUP}) std::signal(s, [](int) { [[maybe_unused]] const auto n = write(gAsked[1], "x", 1); });
    QObject::connect(new QSocketNotifier(gAsked[0], QSocketNotifier::Read, &app), &QSocketNotifier::activated, &app, [&shell] { char c; [[maybe_unused]] const auto n = read(gAsked[0], &c, 1); shell.background.leave(); });
  }
  return app.exec();
}
