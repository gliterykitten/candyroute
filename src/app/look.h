// SPDX-License-Identifier: GPL-3.0-or-later
// CandyRoute's look: every colour, frame, size and effect as one set of
// tokens. The window always shows the draft; Apply keeps it (look.json),
// Reset goes back, and every change is one step of undo. Themes are JSON
// files in ~/.config/candyroute/themes and can be imported and exported.
#pragma once
#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QUrl>
#include <QVariantMap>

class QQmlPropertyMap;

class Look : public QObject {
  Q_OBJECT
  Q_PROPERTY(QObject* tokens READ tokens CONSTANT)                  // resolved, one property each
  Q_PROPERTY(QVariantMap draft READ draft NOTIFY changed)           // as stored: "" = automatic
  Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
  Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
  Q_PROPERTY(bool dark READ dark NOTIFY changed)
  Q_PROPERTY(QString theme READ theme NOTIFY changed)               // the theme the draft came from
  Q_PROPERTY(bool edited READ edited NOTIFY changed)                // and whether it still matches
  Q_PROPERTY(QVariantList themes READ themes NOTIFY themesChanged)
  Q_PROPERTY(QStringList fonts READ fonts CONSTANT)
  Q_PROPERTY(QUrl picture READ picture NOTIFY changed)

 public:
  explicit Look(QObject* parent = nullptr);

  QObject* tokens() const;
  QVariantMap draft() const { return draft_; }
  bool dirty() const { return draft_ != applied_ || theme_ != appliedTheme_; }
  bool canUndo() const { return !undo_.isEmpty() || draft_ != settled_; }
  bool canRedo() const { return !redo_.isEmpty(); }
  bool dark() const;
  QString theme() const { return theme_; }
  bool edited() const;
  QVariantList themes() const;
  QStringList fonts() const;
  QUrl picture() const;

  Q_INVOKABLE bool set(const QString& key, const QVariant& value);     // preview while dragging
  Q_INVOKABLE void settle();                                           // ends a drag: one undo step
  Q_INVOKABLE bool put(const QString& key, const QVariant& value) { const bool ok = set(key, value); settle(); return ok; }
  Q_INVOKABLE void putAll(const QVariantMap& values);
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();
  Q_INVOKABLE void reset();
  Q_INVOKABLE bool apply();
  Q_INVOKABLE void load(const QString& themeId);                       // colours and frame of a theme
  Q_INVOKABLE void restoreDefaults();
  Q_INVOKABLE void setDark(bool on);
  Q_INVOKABLE void fromColor(const QColor& accent, bool dark);         // a whole palette from one colour
  Q_INVOKABLE QVariantMap spec(const QString& key) const;              // {min, max, options, group}
  Q_INVOKABLE QString saveTheme(const QString& name);                  // its id
  Q_INVOKABLE void deleteTheme(const QString& id);
  Q_INVOKABLE QString importTheme(const QUrl& file);                   // "" or what is wrong
  Q_INVOKABLE QString exportTheme(const QUrl& file) const;
  Q_INVOKABLE QString setPicture(const QUrl& file);
  Q_INVOKABLE static double contrast(const QColor& a, const QColor& b);

  static QVariantMap defaults();
  static QVariantMap palette(const QColor& accent, const QColor& paper, const QColor& window, bool dark);

 signals:
  void changed();
  void themesChanged();

 private:
  struct Theme { QString id, name; QVariantMap look; bool builtin; };
  struct Step { QVariantMap look; QString theme; };
  void publish();
  void settleAs(const QVariantMap& look, const QString& theme);
  const Theme* find(const QString& id) const;
  void loadThemes();
  static QVariantMap read(const QJsonObject& o, bool* ok);
  static QJsonObject write(const QVariantMap& look, const QString& name);

  QQmlPropertyMap* tokens_;
  QVariantMap draft_, applied_, settled_;
  QString theme_ = "candy-pink", appliedTheme_ = "candy-pink", settledTheme_ = "candy-pink", lastLight_ = "candy-pink", lastDark_ = "licorice";
  QList<Step> undo_, redo_;
  QList<Theme> themes_;
};
