// SPDX-License-Identifier: GPL-3.0-or-later
#include "shell.h"

#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QImageReader>
#include <QPainter>
#include <QBuffer>
#include <QQmlApplicationEngine>
#include <QQuickImageProvider>
#include <QQuickWindow>
#include <QTimer>

#include "library.h"
#include "look.h"
#include "optimizer.h"
#include "painters.h"
#include "store.h"

// Line icons in any colour: "image://icon/<name>/<rrggbb>", drawn from
// assets/icons/lines.txt at the size the Image asks for.
class Icons : public QQuickImageProvider {
 public:
  Icons() : QQuickImageProvider(QQuickImageProvider::Image) {
    QFile f(":/assets/icons/lines.txt");
    if (f.open(QIODevice::ReadOnly))
      for (const QByteArray& line : f.readAll().split('\n'))
        if (const auto bar = line.indexOf('|'); bar > 0) shapes_[QString::fromLatin1(line.left(bar))] = line.mid(bar + 1);
  }
  QImage requestImage(const QString& id, QSize* size, const QSize& wanted) override {
    const QByteArray color = "#" + id.section('/', 1).toLatin1();
    QByteArray svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" width=\"48\" height=\"48\" fill=\"none\" stroke=\"" + color +
                     "\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\">" + shapes_.value(id.section('/', 0, 0)).replace("currentColor", color) + "</svg>";
    QBuffer b(&svg);
    QImageReader r(&b, "svg");
    if (wanted.isValid()) r.setScaledSize(wanted);
    const QImage img = r.read();
    if (size) *size = img.size();
    return img;
  }
 private:
  QHash<QString, QByteArray> shapes_;
};

// Background patterns: "image://pattern/<name>/<rrggbb>/<rrggbb>", one tile.
class Patterns : public QQuickImageProvider {
 public:
  Patterns() : QQuickImageProvider(QQuickImageProvider::Image) {}
  QImage requestImage(const QString& id, QSize* size, const QSize&) override {
    const auto w = id.split('/');
    if (w.value(0) == "glow") {      // a soft round light, once per colour
      QImage img(512, 512, QImage::Format_ARGB32_Premultiplied);
      img.fill(Qt::transparent);
      QRadialGradient g(256, 256, 256);
      for (int i = 0; i <= 8; ++i) { QColor c("#" + w.value(1)); const float t = 1 - i / 8.0F; c.setAlphaF(0.55F * t * t * (3 - 2 * t)); g.setColorAt(i / 8.0, c); }
      QPainter p(&img);
      p.fillRect(img.rect(), g);
      if (size) *size = img.size();
      return img;
    }
    const QString a = "#" + w.value(1), b = "#" + w.value(2), heart = "M0 7C-9 0-7-7-3-7Q-1-7 0-4.500 1-7 3-7C7-7 9 0 0 7z";
    static const QHash<QString, QString> tiles = {
        {"hearts", "<g fill='A'><path transform='translate(16 18)' d='H'/><path transform='translate(48 50) scale(.75)' d='H'/></g>"},
        {"dots", "<g fill='A'><circle cx='16' cy='16' r='5'/><circle cx='48' cy='48' r='5'/></g>"},
        {"gingham", "<g fill='A' fill-opacity='.5'><path d='M0 0h32v64H0z'/><path d='M0 0h64v32H0z'/></g>"},
        {"stripes", "<path fill='A' fill-opacity='.7' d='M0 32 32 0h32L0 64zM64 32v32H32z'/>"},
        {"candies", "<g transform='translate(20 20) rotate(-25)'><path fill='B' d='M-6 0-13-5v10zM6 0l7-5v10z'/><circle r='7' fill='A'/></g><g transform='translate(50 50) rotate(30) scale(.7)'><path fill='A' d='M-6 0-13-5v10zM6 0l7-5v10z'/><circle r='7' fill='B'/></g>"}};
    QByteArray svg = ("<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64' viewBox='0 0 64 64'>" + tiles.value(w.value(0)).replace("'A'", "'" + a + "'").replace("'B'", "'" + b + "'").replace("'H'", "'" + heart + "'") + "</svg>").toUtf8();
    QBuffer buf(&svg);
    QImageReader r(&buf, "svg");
    const QImage img = r.read();
    if (size) *size = img.size();
    return img;
  }
};

Shell::Shell() : servers(&store), optimizer(&store, &library, &servers), background(&store, &library, &optimizer) {
  for (const char* w : {"Light", "Regular", "Medium", "SemiBold", "Bold", "ExtraBold"}) QFontDatabase::addApplicationFont(QString(":/assets/fonts/Rubik-%1.ttf").arg(w));
  look.init();
  qmlRegisterSingletonInstance("CandyRoute", 1, 0, "Store", &store);
  qmlRegisterSingletonInstance("CandyRoute", 1, 0, "Look", &look);
  qmlRegisterSingletonInstance("CandyRoute", 1, 0, "Library", &library);
  qmlRegisterSingletonInstance("CandyRoute", 1, 0, "Servers", &servers);
  qmlRegisterSingletonInstance("CandyRoute", 1, 0, "Optimizer", &optimizer);
  qmlRegisterSingletonInstance("CandyRoute", 1, 0, "Background", &background);
  qmlRegisterType<FrameItem>("CandyRoute", 1, 0, "FrameItem");
  qmlRegisterType<ChartItem>("CandyRoute", 1, 0, "ChartItem");
  engine.addImageProvider("icon", new Icons);
  engine.addImageProvider("pattern", new Patterns);
}

QQuickWindow* Shell::open() {
  engine.load(QUrl("qrc:/qml/Main.qml"));
  return engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow*>(engine.rootObjects().first());
}
