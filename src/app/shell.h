// SPDX-License-Identifier: GPL-3.0-or-later
// Everything behind the window, and the window itself.
#pragma once
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include "library.h"
#include "look.h"
#include "optimizer.h"
#include "store.h"

struct Shell {
  Shell();
  QQuickWindow* open();   // null when the interface can't be loaded

  Store store;
  Look look;
  Library library;
  Optimizer optimizer;
  QQmlApplicationEngine engine;   // last, so it goes first
};
