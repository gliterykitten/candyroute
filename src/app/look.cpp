// SPDX-License-Identifier: GPL-3.0-or-later
#include "look.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QImageReader>
#include <QQmlPropertyMap>
#include <QRegularExpression>

#include <cmath>

#include "store.h"

namespace {

struct Spec {
  const char* key;
  const char* group;
  char kind;             // c colour, i number, e choice, b on/off, s text
  const char* def;
  int min = 0, max = 0;
  const char* more = "";   // e: the choices; c: the colour "" follows
};

// Colour defaults are Candy Pink's; the names say what a colour is for.
const Spec kSpecs[] = {
    {"windowTop", "colors", 'c', "#fff1f6"}, {"window", "colors", 'c', "#fde4ee"}, {"card", "colors", 'c', "#ffffff"},
    {"hover", "colors", 'c', "#ffedf4"}, {"press", "colors", 'c', "#fddfea"}, {"well", "colors", 'c', "#fdedf3"}, {"track", "colors", 'c', "#fadbe7"},
    {"line", "colors", 'c', "#f2c9da"}, {"hairline", "colors", 'c', "#f8e0ea"}, {"shade", "colors", 'c', "#9a4a6c"},
    {"pink", "colors", 'c', "#ffb9d2"}, {"blush", "colors", 'c', "#ffe3ee"}, {"hot", "colors", 'c', "#f27fab"}, {"second", "colors", 'c', "#c0548a"}, {"alert", "colors", 'c', "#d1386f"},
    {"heading", "colors", 'c', "#1f181c"}, {"text", "colors", 'c', "#231a20"}, {"soft", "colors", 'c', "#463840"}, {"dim", "colors", 'c', "#6a5560"},
    {"accentText", "colors", 'c', "#b0305e"}, {"onPink", "colors", 'c', "#231a20"}, {"icon", "colors", 'c', "#2b2127"},

    {"frame", "frame", 'e', "line", 0, 0, "none|line|double|stitched|pearls|lace|ribbon|glow"},
    {"frameColor", "frame", 'c', "", 0, 0, "line"}, {"frameWidth", "frame", 'i', "1", 1, 5}, {"frameOn", "frame", 'e', "all", 0, 0, "all|main"},
    {"windowFrame", "frame", 'b', "false"}, {"radius", "frame", 'i', "12", 0, 28}, {"shadow", "frame", 'i', "100", 0, 200},

    {"font", "type", 's', "Rubik"}, {"textSize", "type", 'i', "13", 11, 18}, {"headingScale", "type", 'i', "100", 85, 140},

    {"density", "layout", 'e', "regular", 0, 0, "compact|regular|roomy"}, {"buttons", "layout", 'e', "soft", 0, 0, "soft|filled|outline"},
    {"sidebar", "layout", 'e', "full", 0, 0, "full|icons"}, {"sidebarWidth", "layout", 'i', "196", 172, 280},
    {"dashboard", "layout", 'e', "spotlight", 0, 0, "spotlight|columns|focus"},
    {"dashNumbers", "layout", 'b', "true"}, {"dashChart", "layout", 'b', "true"}, {"dashRoutes", "layout", 'b', "true"}, {"dashGames", "layout", 'b', "true"},

    {"windowOpacity", "effects", 'i', "100", 70, 100}, {"cardOpacity", "effects", 'i', "100", 50, 100}, {"candies", "effects", 'b', "true"},
    {"motion", "effects", 'e', "full", 0, 0, "full|gentle|off"}, {"speed", "effects", 'i', "100", 50, 200}, {"gradientFills", "effects", 'b', "true"},

    {"back", "background", 'e', "theme", 0, 0, "theme|solid|gradient|pattern|picture"},
    {"backA", "background", 'c', "", 0, 0, "windowTop"}, {"backB", "background", 'c', "", 0, 0, "track"},
    {"backAngle", "background", 'e', "down", 0, 0, "down|across|corner"}, {"pattern", "background", 'e', "hearts", 0, 0, "hearts|dots|gingham|stripes|candies"},
    {"patternStrength", "background", 'i', "35", 5, 100}, {"backPicture", "background", 's', ""}, {"pictureVeil", "background", 'i', "35", 0, 90},
};

const Spec* specOf(const QString& key) {
  for (const auto& s : kSpecs) if (key == QLatin1String(s.key)) return &s;
  return nullptr;
}

QVariant defaultOf(const Spec& s) {
  const QString d = QString::fromLatin1(s.def);
  return s.kind == 'i' ? QVariant(d.toInt()) : s.kind == 'b' ? QVariant(d == "true") : QVariant(d);
}

const QRegularExpression kPicture("^[0-9a-f]{40}\\.(png|jpg|jpeg|webp)$");

// The value to store, or an invalid one when it can't be used.
QVariant checked(const Spec& s, const QVariant& v) {
  switch (s.kind) {
    case 'c': {
      if (v.toString().isEmpty() && v.typeId() != QMetaType::QColor) return *s.more ? QVariant(QString()) : QVariant();
      const QColor c = v.typeId() == QMetaType::QColor ? v.value<QColor>() : QColor(v.toString());
      return c.isValid() ? QVariant(c.name()) : QVariant();
    }
    case 'i': {
      bool ok = false;
      const double n = v.toDouble(&ok);
      return ok && std::isfinite(n) ? QVariant(int(std::lround(qBound(double(s.min), n, double(s.max))))) : QVariant();
    }
    case 'b': return v.typeId() == QMetaType::Bool ? v : QVariant();
    case 'e': return QString::fromLatin1(s.more).split('|').contains(v.toString()) ? QVariant(v.toString()) : QVariant();
    default: {
      const QString t = v.toString();
      if (QLatin1String(s.key) == QLatin1String("backPicture")) return t.isEmpty() || kPicture.match(t).hasMatch() ? QVariant(t) : QVariant();
      return t.isEmpty() || t.size() > 100 ? QVariant() : QVariant(t);
    }
  }
}

double light(const QColor& c) {
  const auto f = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
  return 0.2126 * f(c.redF()) + 0.7152 * f(c.greenF()) + 0.0722 * f(c.blueF());
}

QColor mix(const QColor& a, const QColor& b, double t) {
  return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t), float(a.blueF() * (1 - t) + b.blueF() * t));
}

// The colour, moved towards black or white until it can be read on `paper`.
QColor readable(QColor c, const QColor& paper, double ratio) {
  const QColor to = Look::contrast(paper, Qt::black) > Look::contrast(paper, Qt::white) ? Qt::black : Qt::white;
  for (int i = 0; i < 40 && Look::contrast(c, paper) < ratio; ++i) c = mix(c, to, 0.06);
  return Look::contrast(c, paper) < ratio ? to : c;
}

QString pictureDir() { return Store::dataDir() + "/backgrounds/"; }

}  // namespace

double Look::contrast(const QColor& a, const QColor& b) {
  const double x = light(a), y = light(b);
  return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
}

QVariantMap Look::defaults() {
  QVariantMap m;
  for (const auto& s : kSpecs) m[s.key] = defaultOf(s);
  return m;
}

QVariantMap Look::palette(const QColor& accent, const QColor& paper, const QColor& window, bool dark) {
  const QColor ink = dark ? mix(QColor("#ffffff"), accent, 0.06) : mix(QColor("#1c1519"), accent, 0.04);
  const QColor hot = dark ? readable(accent, paper, 5) : accent;
  const QColor pink = dark ? mix(accent, Qt::white, 0.12) : mix(accent, Qt::white, 0.46);
  const auto tint = [&](double t) { return mix(paper, accent, t); };
  const auto text = [&](double fade, double ratio) { return readable(mix(ink, mix(paper, accent, 0.35), fade), tint(dark ? 0.12 : 0.10), ratio); };
  const QColor onPink = contrast(ink, pink) >= 4.5 ? ink : readable(dark ? QColor("#1a1216") : ink, pink, 7);
  const QHash<QString, QColor> c = {
      {"windowTop", dark ? mix(window, Qt::white, 0.05) : mix(window, Qt::white, 0.45)}, {"window", window}, {"card", paper},
      {"hover", tint(dark ? 0.10 : 0.14)}, {"press", tint(dark ? 0.17 : 0.25)}, {"well", dark ? mix(paper, Qt::black, 0.25) : tint(0.13)}, {"track", tint(dark ? 0.18 : 0.27)},
      {"line", tint(dark ? 0.27 : 0.42)}, {"hairline", tint(dark ? 0.14 : 0.23)}, {"shade", dark ? QColor(Qt::black) : mix(accent, Qt::black, 0.45)},
      {"pink", pink}, {"blush", tint(dark ? 0.20 : 0.22)}, {"hot", hot}, {"second", readable(mix(accent, QColor("#8a4fc0"), 0.35), paper, 3.2)}, {"alert", readable(QColor(dark ? "#ff6b98" : "#d1386f"), paper, 4.5)},
      {"heading", ink}, {"text", ink}, {"soft", text(0.18, 7)}, {"dim", text(0.42, 4.6)}, {"accentText", readable(accent, tint(dark ? 0.2 : 0.27), 4.6)},
      {"onPink", onPink}, {"icon", dark ? mix(accent, Qt::white, 0.4) : mix(ink, accent, 0.08)}};
  QVariantMap m;
  for (auto it = c.begin(); it != c.end(); ++it) m[it.key()] = it.value().name();
  return m;
}

Look::Look(QObject* parent) : QObject(parent), tokens_(new QQmlPropertyMap(this)) {
  draft_ = defaults();
  loadThemes();
  const auto o = Store::readJson(Store::configDir() + "/look.json").toObject();
  bool ok = false;
  const auto saved = read(o, &ok);
  if (ok) {
    draft_ = saved;
    if (find(o["theme"].toString())) theme_ = o["theme"].toString();
    if (find(o["lastLight"].toString())) lastLight_ = o["lastLight"].toString();
    if (find(o["lastDark"].toString())) lastDark_ = o["lastDark"].toString();
  }
  applied_ = settled_ = draft_;
  appliedTheme_ = settledTheme_ = theme_;
  publish();
}

QObject* Look::tokens() const { return tokens_; }

void Look::loadThemes() {
  struct Seed { const char *id, *name, *accent, *paper, *window; bool dark; const char *frame; };
  static const Seed seeds[] = {
      {"vanilla-cream", "Vanilla Cream", "#ea8fb2", "#fffdfb", "#faefeb", false, "double"},
      {"bubblegum", "Bubblegum", "#ec6ca0", "#fffafc", "#fbcde1", false, "line"},
      {"strawberry-milk", "Strawberry Milk", "#f0788f", "#fffbfa", "#ffe1e1", false, "stitched"},
      {"cotton-candy", "Cotton Candy", "#d983cf", "#fffcff", "#f3e2f8", false, "pearls"},
      {"sakura", "Sakura", "#e7859f", "#fffefe", "#f9e9ec", false, "lace"},
      {"ballet-ribbon", "Ballet Ribbon", "#dd8a9c", "#fffaf8", "#f6dfdc", false, "ribbon"},
      {"licorice", "Licorice", "#ff8dba", "#211b1f", "#131012", true, "line"},
      {"midnight-berry", "Midnight Berry", "#f07cc0", "#241a2c", "#150f1c", true, "glow"},
      {"cherry-cola", "Cherry Cola", "#ff7f96", "#2a191b", "#190d0f", true, "stitched"},
  };
  themes_.clear();
  themes_ << Theme{"candy-pink", tr("Candy Pink"), defaults(), true};
  for (const auto& s : seeds) {
    QVariantMap l = defaults();
    l.insert(palette(QColor(s.accent), QColor(s.paper), QColor(s.window), s.dark));
    l["frame"] = s.frame;
    if (QLatin1String(s.frame) != QLatin1String("line")) l["frameColor"] = s.dark ? QString(s.accent) : mix(QColor(s.accent), QColor(s.paper), 0.25).name();
    themes_ << Theme{s.id, s.name, l, true};
  }
  for (const auto& f : QDir(Store::configDir() + "/themes").entryInfoList({"*.json"}, QDir::Files, QDir::Name)) {
    const auto o = Store::readJson(f.filePath()).toObject();
    bool ok = false;
    const auto l = read(o, &ok);
    if (ok && !find(f.completeBaseName())) themes_ << Theme{f.completeBaseName(), o["name"].toString().simplified().left(40), l, false};
  }
  emit themesChanged();
}

QVariantMap Look::read(const QJsonObject& o, bool* ok) {
  QVariantMap m = defaults();
  *ok = o["format"].toString() == "candyroute-look";
  const auto l = o["look"].toObject();
  if (*ok)
    for (auto it = l.begin(); it != l.end(); ++it)
      if (const Spec* s = specOf(it.key()))
        if (const QVariant v = checked(*s, it.value().toVariant()); v.isValid()) m[it.key()] = v;
  return m;
}

QJsonObject Look::write(const QVariantMap& look, const QString& name) {
  return {{"format", "candyroute-look"}, {"version", 1}, {"name", name}, {"look", QJsonObject::fromVariantMap(look)}};
}

const Look::Theme* Look::find(const QString& id) const {
  for (const auto& t : themes_) if (t.id == id) return &t;
  return nullptr;
}

void Look::publish() {
  static const QSet<QString> families = [] { const auto f = QFontDatabase::families(); return QSet<QString>(f.begin(), f.end()); }();
  for (const auto& s : kSpecs) {
    QVariant v = draft_.value(s.key);
    if (s.kind == 'c') {
      if (v.toString().isEmpty()) v = draft_.value(s.more);
      v = QColor(v.toString());
    }
    if (QLatin1String(s.key) == QLatin1String("font") && !families.contains(v.toString())) v = "Rubik";
    if (tokens_->value(s.key) != v) tokens_->insert(s.key, v);
  }
  emit changed();
}

bool Look::set(const QString& key, const QVariant& value) {
  const Spec* s = specOf(key);
  const QVariant v = s ? checked(*s, value) : QVariant();
  if (!v.isValid()) return false;
  if (draft_[key] == v) return true;
  draft_[key] = v;
  publish();
  return true;
}

void Look::settle() {
  if (draft_ == settled_ && theme_ == settledTheme_) return;
  undo_ << Step{settled_, settledTheme_};
  if (undo_.size() > 100) undo_.removeFirst();
  redo_.clear();
  settled_ = draft_;
  settledTheme_ = theme_;
  emit changed();
}

void Look::settleAs(const QVariantMap& look, const QString& theme) {
  settle();
  draft_ = look;
  theme_ = theme;
  publish();
  settle();
}

void Look::putAll(const QVariantMap& values) {
  QVariantMap l = draft_;
  for (auto it = values.begin(); it != values.end(); ++it)
    if (const Spec* s = specOf(it.key()))
      if (const QVariant v = checked(*s, it.value()); v.isValid()) l[it.key()] = v;
  settleAs(l, theme_);
}

void Look::undo() {
  settle();
  if (undo_.isEmpty()) return;
  redo_ << Step{draft_, theme_};
  const Step s = undo_.takeLast();
  draft_ = settled_ = s.look;
  theme_ = settledTheme_ = s.theme;
  publish();
}

void Look::redo() {
  if (redo_.isEmpty()) return;
  undo_ << Step{draft_, theme_};
  const Step s = redo_.takeLast();
  draft_ = settled_ = s.look;
  theme_ = settledTheme_ = s.theme;
  publish();
}

void Look::reset() { settleAs(applied_, appliedTheme_); }
void Look::restoreDefaults() { settleAs(defaults(), "candy-pink"); }

bool Look::apply() {
  settle();
  applied_ = draft_;
  appliedTheme_ = theme_;
  (dark() ? lastDark_ : lastLight_) = theme_;
  auto o = write(applied_, {});
  o["theme"] = theme_; o["lastLight"] = lastLight_; o["lastDark"] = lastDark_;
  const bool ok = Store::writeJson(Store::configDir() + "/look.json", o);
  // pictures that were only tried are not kept
  QSet<QString> used{applied_["backPicture"].toString()};
  for (const auto& t : themes_) used << t.look["backPicture"].toString();
  for (const auto& f : QDir(pictureDir()).entryList(QDir::Files)) if (!used.contains(f) && kPicture.match(f).hasMatch()) QFile::remove(pictureDir() + f);
  emit changed();
  return ok;
}

// A theme brings its colours and frame; your layout, text and sizes stay. A
// theme you saved brings everything it was saved with.
void Look::load(const QString& id) {
  const Theme* t = find(id);
  if (!t) return;
  QVariantMap l = t->builtin ? draft_ : t->look;
  if (t->builtin)
    for (const auto& s : kSpecs)
      if (QLatin1String(s.group) == QLatin1String("colors") || QString(s.key).startsWith("frameC") || QLatin1String(s.key) == QLatin1String("frame") || s.key == QLatin1String("backA") || s.key == QLatin1String("backB")) l[s.key] = t->look[s.key];
  settleAs(l, id);
}

void Look::setDark(bool on) {
  if (on != dark()) load(on ? lastDark_ : lastLight_);
}

void Look::fromColor(const QColor& accent, bool dark) {
  if (!accent.isValid()) return;
  QVariantMap l = draft_;
  l.insert(dark ? palette(accent, mix(QColor("#1d181b"), accent, 0.05), mix(QColor("#110e10"), accent, 0.04), true)
                : palette(accent, mix(QColor("#ffffff"), accent, 0.015), mix(QColor("#ffffff"), accent, 0.2), false));
  l["frameColor"] = "";
  settleAs(l, theme_);
}

bool Look::dark() const { return light(QColor(draft_["window"].toString())) < 0.2; }

bool Look::edited() const {
  const Theme* t = find(theme_);
  if (!t) return true;
  if (!t->builtin) return t->look != draft_;
  for (const auto& s : kSpecs) if (QLatin1String(s.group) == QLatin1String("colors") && t->look[s.key] != draft_[s.key]) return true;
  return t->look["frame"] != draft_["frame"];
}

QVariantList Look::themes() const {
  QVariantList out;
  for (const auto& t : themes_) {
    QVariantMap c;
    for (const char* k : {"windowTop", "window", "card", "pink", "hot", "track", "text", "accentText", "line"}) c[k] = QColor(t.look[k].toString());
    c["frameColor"] = QColor(t.look["frameColor"].toString().isEmpty() ? t.look["line"].toString() : t.look["frameColor"].toString());
    out << QVariantMap{{"id", t.id}, {"name", t.name}, {"builtin", t.builtin}, {"frame", t.look["frame"]}, {"colors", c}, {"dark", light(QColor(t.look["window"].toString())) < 0.2}};
  }
  return out;
}

QStringList Look::fonts() const {
  QStringList out;
  for (const QString& f : QFontDatabase::families())
    if (!f.startsWith('.') && !QFontDatabase::isPrivateFamily(f) && QFontDatabase::writingSystems(f).contains(QFontDatabase::Latin)) out << f;
  return out;
}

QVariantMap Look::spec(const QString& key) const {
  const Spec* s = specOf(key);
  if (!s) return {};
  return {{"min", s->min}, {"max", s->max}, {"group", s->group}, {"def", defaultOf(*s)}, {"options", s->kind == 'e' ? QString(s->more).split('|') : QStringList()}};
}

QString Look::saveTheme(const QString& name) {
  const QString n = name.simplified().left(40);
  if (n.isEmpty()) return {};
  QString base = n.toLower().replace(QRegularExpression("[^a-z0-9]+"), "-");
  if (base.isEmpty() || base == "-") base = "theme";
  QString id = base;
  for (int i = 2; find(id); ++i) id = base + "-" + QString::number(i);
  if (!Store::writeJson(Store::configDir() + "/themes/" + id + ".json", write(draft_, n))) return {};
  loadThemes();
  settleAs(draft_, id);
  return id;
}

void Look::deleteTheme(const QString& id) {
  const Theme* t = find(id);
  if (!t || t->builtin) return;
  QFile::remove(Store::configDir() + "/themes/" + id + ".json");
  loadThemes();
  for (QString* s : {&theme_, &appliedTheme_, &settledTheme_, &lastLight_}) if (*s == id) *s = "candy-pink";
  if (lastDark_ == id) lastDark_ = "licorice";
  emit changed();
}

QString Look::importTheme(const QUrl& file) {
  const auto o = Store::readJson(file.toLocalFile()).toObject();
  bool ok = false;
  auto l = read(o, &ok);
  if (!ok) return tr("That isn't a CandyRoute theme.");
  if (!QFile::exists(pictureDir() + l["backPicture"].toString())) l["backPicture"] = "";   // pictures don't travel
  if (l["backPicture"].toString().isEmpty() && l["back"] == "picture") l["back"] = "theme";
  settleAs(l, theme_);
  const QString name = o["name"].toString();
  return saveTheme(name.isEmpty() ? tr("Imported") : name).isEmpty() ? tr("The theme couldn't be saved.") : QString();
}

QString Look::exportTheme(const QUrl& file) const {
  const Theme* t = find(theme_);
  return Store::writeJson(file.toLocalFile(), write(draft_, t ? t->name : tr("My theme"))) ? QString() : tr("The theme couldn't be saved there.");
}

QUrl Look::picture() const {
  const QString p = draft_["backPicture"].toString();
  return p.isEmpty() || !QFile::exists(pictureDir() + p) ? QUrl() : QUrl::fromLocalFile(pictureDir() + p);
}

QString Look::setPicture(const QUrl& file) {
  QFile f(file.toLocalFile());
  if (!f.open(QIODevice::ReadOnly) || f.size() > (40 << 20)) return tr("That picture can't be opened, or it is larger than 40 MB.");
  const QByteArray data = f.readAll();
  QImageReader r(file.toLocalFile());
  r.setDecideFormatFromContent(true);
  const QByteArray type = r.format();
  if (!QList<QByteArray>{"png", "jpg", "jpeg", "webp"}.contains(type) || !r.canRead()) return tr("Use a PNG, JPEG or WebP picture.");
  const QString name = QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex() + "." + type;
  QDir().mkpath(pictureDir());
  if (QFile out(pictureDir() + name); !out.exists() && (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size())) return tr("The picture couldn't be copied.");
  putAll({{"backPicture", name}, {"back", "picture"}});
  return {};
}
