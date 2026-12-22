// SPDX-License-Identifier: GPL-3.0-or-later
// The two things QML can't draw well by itself: frames and line charts. Both
// repaint only when something about them changes.
#pragma once
#include <QColor>
#include <QQuickPaintedItem>
#include <QVariantList>

/// A card's frame: line, double, stitched, pearls, lace, ribbon or glow.
class FrameItem : public QQuickPaintedItem {
  Q_OBJECT
  Q_PROPERTY(QString kind MEMBER kind_ NOTIFY changed)
  Q_PROPERTY(QColor color MEMBER color_ NOTIFY changed)
  Q_PROPERTY(QColor fill MEMBER fill_ NOTIFY changed)       // inside of pearls and scallops
  Q_PROPERTY(qreal thickness MEMBER thickness_ NOTIFY changed)
  Q_PROPERTY(qreal radius MEMBER radius_ NOTIFY changed)
 public:
  explicit FrameItem(QQuickItem* parent = nullptr);
  void paint(QPainter* p) override;
 signals:
  void changed();
 private:
  QString kind_ = QStringLiteral("line");
  QColor color_, fill_;
  qreal thickness_ = 1, radius_ = 12;
};

/// Ping over time. `lines` is [{color, width, values}], one value per second,
/// negative for a lost probe: a gap in the line and a mark at the bottom.
class ChartItem : public QQuickPaintedItem {
  Q_OBJECT
  Q_PROPERTY(QVariantList lines MEMBER lines_ NOTIFY changed)
  Q_PROPERTY(QColor grid MEMBER grid_ NOTIFY changed)
  Q_PROPERTY(QColor label MEMBER label_ NOTIFY changed)
  Q_PROPERTY(QColor lost MEMBER lost_ NOTIFY changed)
  Q_PROPERTY(QString family MEMBER family_ NOTIFY changed)
  Q_PROPERTY(int fontSize MEMBER fontSize_ NOTIFY changed)
  Q_PROPERTY(int span MEMBER span_ NOTIFY changed)         // how many values fill the width
 public:
  explicit ChartItem(QQuickItem* parent = nullptr);
  void paint(QPainter* p) override;
  static double niceTop(double v);
 signals:
  void changed();
 private:
  QVariantList lines_;
  QColor grid_, label_, lost_;
  QString family_;
  int fontSize_ = 11, span_ = 120;
};
