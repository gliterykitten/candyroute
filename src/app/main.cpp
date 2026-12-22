// SPDX-License-Identifier: GPL-3.0-or-later
#include <QGuiApplication>
#include <QIcon>
#include <QJsonObject>
#include <cstdio>

#include "shell.h"

int main(int argc, char** argv) {
  QCoreApplication::setApplicationName("candyroute");
  QCoreApplication::setApplicationVersion(CR_VERSION);
  {   // the interface size has to be known before the application exists
    const int size = Store::readJson(Store::configDir() + "/settings.json").toObject().value("uiSize").toInt(100);
    if (size != 100 && size >= 80 && size <= 200 && !qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) qputenv("QT_SCALE_FACTOR", QByteArray::number(size / 100.0));
  }
  QQuickWindow::setDefaultAlphaBuffer(true);
  QGuiApplication app(argc, argv);
  QGuiApplication::setApplicationDisplayName("CandyRoute");
  QGuiApplication::setDesktopFileName("candyroute");
  QGuiApplication::setWindowIcon(QIcon(":/assets/icons/candyroute.svg"));
  if (app.arguments().contains("--version")) { printf("CandyRoute %s\n", CR_VERSION); return 0; }
  Shell shell;
  shell.library.watch(true);
  if (!shell.open()) return 1;
  return app.exec();
}
