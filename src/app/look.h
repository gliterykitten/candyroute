// SPDX-License-Identifier: GPL-3.0-or-later
// CandyRoute's look: every design token (colours, type, shape, layout, effects,
// background) in one validated set, with a live preview and saved themes.
//
// There are two copies of the look. The applied one is what CandyRoute starts
// with (look.json). The draft is what the window shows: every control in the
// Customization pages changes the draft at once, and nothing is written until
// Apply. Undo and redo step through the draft's history; Reset goes back to
// the applied look; Restore Defaults loads Candy Pink into the draft.
//
// QML reads the draft through `tokens`, a property map with one property per
// token, so a change to one colour only re-evaluates the bindings that use
// that colour. Theme.qml maps the tokens onto the names the pages use.
//
// Themes are JSON files ("format": "candyroute-theme", "version": 1) in
// ~/.config/candyroute/themes. Built-in themes cannot be changed. Imported
// files, fonts and pictures are checked before anything uses them; a bad
// value falls back to the default for that token and is reported.
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QFontDatabase>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QVector>

class QQmlPropertyMap;

class Look : public QObject {
  Q_OBJECT
  Q_PROPERTY(QObject* tokens READ tokens CONSTANT)
  Q_PROPERTY(QVariantMap draft READ draft NOTIFY lookChanged)            // the draft, as stored ("" = automatic)
  Q_PROPERTY(bool dirty READ dirty NOTIFY stateChanged)                // the draft differs from the applied look
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY stateChanged)
  Q_PROPERTY(bool canRedo READ canRedo NOTIFY stateChanged)
  Q_PROPERTY(QString theme READ theme NOTIFY stateChanged)   // the theme the draft started from
  Q_PROPERTY(QString currentName READ currentName NOTIFY stateChanged)
  Q_PROPERTY(bool edited READ edited NOTIFY stateChanged)          // the draft differs from that theme
  Q_PROPERTY(bool dark READ dark NOTIFY stateChanged)                  // from the background
  Q_PROPERTY(QVariantList themes READ themes NOTIFY themesChanged)
  Q_PROPERTY(QStringList fonts READ fonts NOTIFY fontsChanged)
  Q_PROPERTY(QVariantList importedFonts READ importedFonts NOTIFY fontsChanged)
  Q_PROPERTY(QStringList issues READ issues NOTIFY issuesChanged)
  Q_PROPERTY(QUrl backgroundSource READ backgroundSource NOTIFY backgroundChanged)
  Q_PROPERTY(bool backgroundBusy READ backgroundBusy NOTIFY backgroundChanged)

 public:
  explicit Look(QObject* parent = nullptr);
  ~Look() override;

  /// Loads added fonts, saved themes and the look that was applied last.
  void init();

  QObject* tokens() const;
  QVariantMap draft() const { return draft_; }
  bool dirty() const { return draft_ != applied_ || base_ != appliedBase_; }
  bool canUndo() const { return !undo_.isEmpty() || draft_ != committed_; }
  bool canRedo() const { return !redo_.isEmpty(); }
  QString theme() const { return base_; }
  QString currentName() const;
  bool edited() const;
  bool dark() const;
  QVariantList themes() const;
  QStringList fonts() const { return families_; }
  QVariantList importedFonts() const;
  QStringList issues() const { return issues_; }
  QUrl backgroundSource() const { return bgSource_; }
  bool backgroundBusy() const { return bgBusy_; }

  // ---- editing the draft
  /// Changes one token at once (the preview follows). The history step is
  /// made by settle(), so a drag is one undo step. Returns false for an
  /// unknown key; out-of-range values are clamped.
  Q_INVOKABLE bool set(const QString& key, const QVariant& value);
  Q_INVOKABLE bool put(const QString& key, const QVariant& value);   // set + commit
  Q_INVOKABLE void putAll(const QVariantMap& values);                  // one undo step
  Q_INVOKABLE void settle();
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();
  Q_INVOKABLE void reset();             // back to the applied look
  Q_INVOKABLE void restoreDefaults();   // Candy Pink, as shipped
  Q_INVOKABLE bool apply();             // the draft becomes the applied look (look.json)
  Q_INVOKABLE QVariantMap spec(const QString& key) const;   // {kind, min, max, options, def, link, group}
  Q_INVOKABLE QVariant value(const QString& key) const;     // effective value (automatic resolved)

  // ---- themes
  Q_INVOKABLE void load(const QString& id);
  Q_INVOKABLE void setDark(bool on);                       // the last light or dark theme used
  Q_INVOKABLE void fromColor(const QColor& accent, bool dark);   // every colour, worked out from one
  Q_INVOKABLE QString saveTheme(const QString& name);       // a new theme from the draft; returns its id
  Q_INVOKABLE bool saveToCurrent();                         // overwrite the current theme (yours only)
  Q_INVOKABLE bool renameTheme(const QString& id, const QString& name);
  Q_INVOKABLE QString duplicateTheme(const QString& id);
  Q_INVOKABLE bool deleteTheme(const QString& id);
  Q_INVOKABLE QVariantMap importTheme(const QString& path);   // {ok, id, message}
  Q_INVOKABLE QVariantMap exportTheme(const QString& id, const QString& path);
  Q_INVOKABLE QVariantMap themeColors(const QString& id) const;   // for previews

  // ---- fonts and pictures
  Q_INVOKABLE QVariantMap importFont(const QString& path);    // {ok, families, message}
  Q_INVOKABLE bool removeFont(const QString& file);
  Q_INVOKABLE bool hasFamily(const QString& family) const { return familySet_.contains(family); }
  // fonts of pictures and signs (Dingbats and the like) cannot spell their own name
  Q_INVOKABLE static bool isSymbolFont(const QString& family) {
    const auto ws = QFontDatabase::writingSystems(family);
    return ws.contains(QFontDatabase::Symbol) && !ws.contains(QFontDatabase::Latin);
  }
  Q_INVOKABLE QVariantMap setBackgroundImage(const QString& path);   // {ok, message}
  /// Pictures in Pictures, Downloads and Desktop (and one folder down), newest
  /// first, at most `limit`: one click picks a background without a file window.
  Q_INVOKABLE QStringList findPictures(int limit = 30) const;
  /// Deletes copied background pictures (and their blurred copies) that no
  /// theme and not the applied look use any more. Returns how many went.
  int prunePictures();

  // ---- helpers
  Q_INVOKABLE static double contrast(const QColor& a, const QColor& b);
  static QVariantMap palette(const QColor& accent, const QColor& paper, const QColor& window, bool dark);

  // ---- for tests and the command line
  static QString themesDir();
  static QString dataDir();          // ~/.local/share/candyroute
  static QString lookPath();
  /// Checks a theme document and returns the full set of token values
  /// (defaults for missing or bad ones). Problems are listed in `problems`;
  /// `ok` is false when the document is not a CandyRoute theme at all.
  static QVariantMap validate(const QJsonObject& doc, QStringList* problems, bool* ok);
  static QJsonObject toDocument(const QVariantMap& look, const QString& name);
  static QVariantMap defaults();
  static QStringList keys();

 signals:
  void lookChanged();
  void stateChanged();
  void themesChanged();
  void fontsChanged();
  void issuesChanged();
  void backgroundChanged();

 private:
  struct Theme {
    QString id, name;
    QVariantMap look;
    bool builtin = false;
    QString file;
  };
  struct Step {
    QVariantMap look;
    QString base;
  };

  void changed();                     // after the draft changed: tokens, issues, background, state
  void publish();
  void updateIssues();
  void scheduleBackground();
  void processBackground();
  void loadFonts();
  void refreshFamilies();
  void loadThemes();
  bool writeTheme(const Theme& t);
  const Theme* find(const QString& id) const;
  Theme* findMutable(const QString& id);
  QString uniqueId(const QString& name) const;
  QString uniqueName(const QString& name) const;
  QVariant resolve(const QString& key, const QVariantMap& look) const;
  void keepStep();
  bool writeLook();

  QQmlPropertyMap* tokens_ = nullptr;
  QVariantMap draft_, applied_, committed_;
  QString base_, appliedBase_, committedBase_;
  QString lightTheme_ = QStringLiteral("candy-pink"), darkTheme_ = QStringLiteral("licorice");
  QVector<Step> undo_, redo_;
  QVector<Theme> themes_;
  QStringList families_;
  QSet<QString> familySet_;
  QHash<QString, int> fontIds_;       // imported font file -> QFontDatabase id
  QStringList issues_;
  QUrl bgSource_;
  bool bgBusy_ = false;
  QString bgWanted_;                  // the picture + blur the window should show
  QString bgAverage_;                 // its average colour, for the readability check
  QTimer bgTimer_;
};
