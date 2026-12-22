// SPDX-License-Identifier: GPL-3.0-or-later
#include "painters.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

FrameItem::FrameItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
  connect(this, &FrameItem::changed, this, [this] { update(); });
}

void FrameItem::paint(QPainter* p) {
  if (thickness_ <= 0 || kind_ == "none" || width() < 8 || height() < 8) return;
  p->setRenderHint(QPainter::Antialiasing);
  const qreal t = thickness_;
  const auto outline = [&](qreal inset) {
    QPainterPath path;
    const QRectF r = QRectF(0, 0, width(), height()).adjusted(inset, inset, -inset, -inset);
    const qreal rad = qMax(0.0, qMin(radius_ - inset, qMin(r.width(), r.height()) / 2));
    path.addRoundedRect(r, rad, rad);
    return path;
  };
  const auto stroke = [&](qreal inset, qreal w, QColor c, QList<qreal> dash = {}) {
    QPen pen(c, w, Qt::SolidLine, dash.isEmpty() ? Qt::SquareCap : Qt::RoundCap, Qt::RoundJoin);
    if (!dash.isEmpty()) pen.setDashPattern(dash);
    p->setBrush(Qt::NoBrush);
    p->setPen(pen);
    p->drawPath(outline(inset));
  };
  const auto faded = [&](qreal a) { QColor c = color_; c.setAlphaF(float(c.alphaF() * a)); return c; };
  // Places n marks evenly along the outline, so none is cut off at the end.
  const auto along = [&](qreal inset, qreal step, auto&& draw) {
    const QPainterPath path = outline(inset);
    const qreal len = path.length();
    const int n = qMax(8, qRound(len / step));
    for (int i = 0; i < n; ++i) draw(path.pointAtPercent(path.percentAtLength(len * i / n)));
  };

  if (kind_ == "double") {
    stroke(t / 2, t, color_);
    stroke(t * 2 + 2, qMax(1.0, t * 0.6), faded(0.6));
  } else if (kind_ == "stitched") {
    stroke(t / 2, t, faded(0.45));
    const qreal w = qMax(1.2, t);
    // a whole number of stitches fits the way round
    const qreal len = outline(t + 4).length() / w, unit = len / qMax(4, qRound(len / 7));
    stroke(t + 4, w, color_, {unit * 0.55, unit * 0.45});
  } else if (kind_ == "pearls") {
    stroke(t + 1.5, qMax(0.8, t * 0.5), faded(0.6));
    const qreal r = 1.6 + t * 0.7;
    along(r + 0.5, r * 4.5, [&](QPointF c) {
      p->setPen(QPen(color_, 0.8)); p->setBrush(fill_); p->drawEllipse(c, r, r);
      p->setPen(Qt::NoPen); p->setBrush(faded(0.35)); p->drawEllipse(c + QPointF(r * 0.2, r * 0.25), r * 0.5, r * 0.5);
    });
  } else if (kind_ == "lace") {
    const qreal r = 3 + t;
    p->setPen(Qt::NoPen);
    p->setBrush(faded(0.55));
    along(r, r * 1.9, [&](QPointF c) { p->drawEllipse(c, r - 0.5, r - 0.5); });
    // the band covers the inner halves, which leaves scallops
    QPainterPath inner = outline(r);
    p->setCompositionMode(QPainter::CompositionMode_Clear);
    p->fillPath(inner, Qt::black);
    p->setCompositionMode(QPainter::CompositionMode_SourceOver);
    p->setBrush(fill_);
    along(r * 0.55, r * 1.9, [&](QPointF c) { p->drawEllipse(c, 0.9, 0.9); });
    stroke(r + t * 0.3, qMax(1.0, t * 0.7), color_);
  } else if (kind_ == "ribbon") {
    stroke(t / 2, t, color_);
    // a bow sits on the top left corner
    const qreal s = 7 + t * 1.5;
    p->translate(s * 1.5 + 3, s * 0.85 + 2);
    p->rotate(-14);
    p->setPen(QPen(color_.darker(112), 1));
    for (const int side : {-1, 1}) {
      QPainterPath tail;
      tail.moveTo(0, 0); tail.quadTo(side * s * 0.3, s * 0.7, side * s * 0.95, s * 1.15); tail.lineTo(side * s * 0.45, s * 1.25); tail.quadTo(side * s * 0.05, s * 0.8, 0, 0);
      p->setBrush(color_.lighter(108)); p->drawPath(tail);
      QPainterPath loop;
      loop.moveTo(0, 0); loop.cubicTo(side * s * 0.5, -s * 1.1, side * s * 1.6, -s * 0.9, side * s * 1.35, 0); loop.cubicTo(side * s * 1.6, s * 0.75, side * s * 0.5, s * 0.75, 0, 0);
      p->setBrush(color_); p->drawPath(loop);
    }
    p->setBrush(color_.darker(108));
    p->drawRoundedRect(QRectF(-s * 0.24, -s * 0.3, s * 0.48, s * 0.6), s * 0.18, s * 0.18);
  } else if (kind_ == "glow") {
    for (int i = 4; i >= 1; --i) stroke(t / 2 + 0.5, t + i * 2.2, faded(0.09));
    stroke(t / 2, t, color_);
  } else {
    stroke(t / 2, t, color_);
  }
}

ChartItem::ChartItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
  connect(this, &ChartItem::changed, this, [this] { update(); });
}

double ChartItem::niceTop(double v) {
  for (const double s : {10.0, 20.0, 40.0, 60.0, 80.0, 100.0, 150.0, 200.0, 300.0, 400.0, 600.0, 800.0, 1000.0}) if (v <= s) return s;
  return 1600;
}

void ChartItem::paint(QPainter* p) {
  p->setRenderHint(QPainter::Antialiasing);
  double high = 0;
  for (const auto& l : lines_) for (const auto& v : l.toMap()["values"].toList()) high = qMax(high, v.toDouble());
  const double top = niceTop(high * 1.1);
  QFont f(family_);
  f.setPixelSize(fontSize_);
  p->setFont(f);
  const QFontMetricsF fm(f);
  const qreal left = fm.horizontalAdvance("1600 ms") + 6, bottom = height() - 6, up = fm.height() / 2 + 1;
  const auto y = [&](double v) { return bottom - (bottom - up) * v / top; };
  for (int i = 0; i <= 2; ++i) {
    const double v = top * i / 2;
    p->setPen(QPen(grid_, 1));
    p->drawLine(QPointF(left, qRound(y(v)) + 0.5), QPointF(width(), qRound(y(v)) + 0.5));
    if (high <= 0 && i) continue;   // no data, no scale
    p->setPen(label_);
    p->drawText(QRectF(0, y(v) - fm.height() / 2, left - 6, fm.height()), Qt::AlignRight | Qt::AlignVCenter, QString::number(v) + (i ? " ms" : ""));
  }
  const qreal step = (width() - left - 4) / qMax(1, span_ - 1);
  for (const auto& entry : lines_) {
    const auto l = entry.toMap();
    const auto values = l["values"].toList();
    const QColor c = l["color"].value<QColor>();
    const qreal w = l.value("width", 2).toReal();
    const int skip = qMax(0, int(values.size()) - span_);
    const qreal x0 = width() - 4 - step * (values.size() - skip - 1);   // newest on the right
    QPainterPath path;
    bool pen = false;
    p->setPen(Qt::NoPen);
    for (int i = skip; i < values.size(); ++i) {
      const double v = values[i].toDouble();
      const qreal x = x0 + step * (i - skip);
      if (v < 0) {
        pen = false;
        p->setBrush(lost_);
        p->drawRoundedRect(QRectF(x - 1.2, bottom - 7, 2.4, 7), 1.2, 1.2);
        continue;
      }
      if (pen) path.lineTo(x, y(v)); else path.moveTo(x, y(v));
      pen = true;
    }
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(c, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path);
    if (!values.isEmpty() && values.last().toDouble() >= 0) {
      p->setPen(Qt::NoPen);
      p->setBrush(c);
      p->drawEllipse(QPointF(width() - 4, y(values.last().toDouble())), w + 1, w + 1);
    }
  }
}
