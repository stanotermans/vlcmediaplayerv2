// #163: Vela's own extensions. An extension is a .velaext file (a zip) with an extension.json that describes what it adds:
// colour themes, SoundFonts for MIDI, fonts for subtitles, radio or TV stations and links to channel lists. It holds no code: only that data and
// its files, checked when installed (paths, file types, sizes), so installing one can't run anything.
// Installed in <data>/extensions/<id>; Settings → Extensions lists them, switches them on and off, updates and removes
// them, and offers the catalog (extensions/index.json in the repository) and installing from a file.
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class Extensions : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(QVariantList installed READ installed NOTIFY changed)   // [{ id, name, version, author, description, homepage, enabled, types, dir }]
  Q_PROPERTY(QVariantList themes READ themes NOTIFY changed)         // of the enabled ones: [{ key, name, base, accent, colors }]
  Q_PROPERTY(QVariantList soundfonts READ soundfonts NOTIFY changed) // [{ name, file }]
  Q_PROPERTY(QVariantList fonts READ fonts NOTIFY changed)           // [{ name, file }]
  Q_PROPERTY(QVariantList stations READ stations NOTIFY changed)     // [{ name, url, group, ext }]
  Q_PROPERTY(QVariantList channels READ channels NOTIFY changed)     // #165: channel lists: [{ name, url, ext }]
  Q_PROPERTY(QVariantList catalog READ catalog NOTIFY catalogChanged)   // [{ id, name, version, author, description, types, download, sha256, size, homepage }]
  Q_PROPERTY(QString catalogState READ catalogState NOTIFY catalogChanged)   // "", "loading", "ok", or the error
  Q_PROPERTY(QString downloading READ downloading NOTIFY catalogChanged)     // the id being downloaded
public:
  explicit Extensions(QObject *parent = nullptr);
  QVariantList installed() const { return m_installed; }
  QVariantList themes() const;
  QVariantList soundfonts() const { return collect("soundfonts"); }
  QVariantList fonts() const { return collect("fonts"); }
  QVariantList stations() const;
  QVariantList channels() const { return collect("channels"); }
  QVariantList catalog() const { return m_catalog; }
  QString catalogState() const { return m_catalogState; }
  QString downloading() const { return m_downloading; }
  // a .velaext file, or an extension.json in a folder (making one): { ok, id, name, updated, error }
  Q_INVOKABLE QVariantMap installFile(const QString &path);
  Q_INVOKABLE void installFromCatalog(const QString &id);   // → done(ok, id, error)
  Q_INVOKABLE void fetchCatalog();
  Q_INVOKABLE bool remove(const QString &id);
  Q_INVOKABLE void setEnabled(const QString &id, bool on);
  Q_INVOKABLE QString catalogUrl() const;
  Q_INVOKABLE QString browseUrl() const { return QStringLiteral("https://github.com/stanotermans/vlcmediaplayerv2/tree/main/extensions"); }
  Q_INVOKABLE static int compareVersions(const QString &a, const QString &b);
signals:
  void changed();
  void catalogChanged();
  void done(bool ok, const QString &id, const QString &error);
private:
  QString root() const;
  void load();
  void saveState() const;
  QVariantList collect(const QString &kind) const;
  QVariantMap check(const QVariantMap &manifest, const QString &dir) const;   // → { error } or the manifest as installed
  QVariantList m_installed, m_catalog;
  QVariantMap m_off;   // ids switched off
  QString m_catalogState, m_downloading;
  QNetworkAccessManager m_net;
};
