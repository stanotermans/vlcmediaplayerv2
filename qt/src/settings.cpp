#include "settings.h"
#include <QDir>
#include <QFile>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

// a.b.c paths into nested maps
static QVariant getPath(const QVariantMap &m, const QStringList &keys) {
  QVariant v = m;
  for (const QString &k : keys) { if (v.typeId() != QMetaType::QVariantMap) return {}; v = v.toMap().value(k); }
  return v;
}
static void setPath(QVariantMap &m, const QStringList &keys, int i, const QVariant &value) {
  if (i == keys.size() - 1) { m[keys[i]] = value; return; }
  QVariantMap sub = m.value(keys[i]).toMap();
  setPath(sub, keys, i + 1, value);
  m[keys[i]] = sub;
}
// stored values on top of the defaults, nested maps merged (like v2.x: new defaults appear for older settings)
static QVariantMap merge(QVariantMap base, const QVariantMap &over) {
  for (auto it = over.begin(); it != over.end(); ++it) {
    if (it.value().typeId() == QMetaType::QVariantMap && base.value(it.key()).typeId() == QMetaType::QVariantMap)
      base[it.key()] = merge(base.value(it.key()).toMap(), it.value().toMap());
    else base[it.key()] = it.value();
  }
  return base;
}

Settings::Settings(QObject *parent) : QObject(parent) {
  QFile d(":/qt/qml/VLCR/src/defaults.json");
  if (d.open(QIODevice::ReadOnly)) {
    const QJsonObject o = QJsonDocument::fromJson(d.readAll()).object();
    m_defaults = o.value("defaults").toObject().toVariantMap();
    for (const auto &a : o.value("accents").toArray()) m_accents << a.toString();
  }
  const QString dir = qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
  QDir().mkpath(dir);
  m_file = dir + "/settings.json";
  QFile f(m_file);
  QVariantMap stored;
  QByteArray raw;
  if (f.open(QIODevice::ReadOnly)) { raw = f.readAll(); f.close(); stored = QJsonDocument::fromJson(raw).object().toVariantMap(); }
  m_values = merge(m_defaults, stored);
  m_store.loaded(raw, QJsonObject::fromVariantMap(m_values));
  m_saveTimer.setSingleShot(true); m_saveTimer.setInterval(150);
  connect(&m_saveTimer, &QTimer::timeout, this, &Settings::save);
}

QVariant Settings::get(const QString &path) const { return getPath(m_values, path.split('.')); }
QVariant Settings::defaultValue(const QString &path) const { return getPath(m_defaults, path.split('.')); }
void Settings::set(const QString &path, const QVariant &value) {
  QVariant v = value;
  if (v.canConvert<QJSValue>()) v = v.value<QJSValue>().toVariant();   // arrays and objects from QML
  if (getPath(m_values, path.split('.')) == v) return;
  setPath(m_values, path.split('.'), 0, v);
  emit changed(path);
  m_saveTimer.start();
}
void Settings::reset(const QString &path) { set(path, defaultValue(path)); }
// #157: everything back to how a fresh Vela has it, except what the user put in (folders, addresses, fonts, own presets,
// the model they downloaded), where the windows are, how loud it is (a jump to the default could startle) and what Vela
// keeps for itself
QStringList Settings::resetAll() {
  static const QStringList keep{ "mediaFolders", "networkHistory", "customFonts", "vfPresets", "liveModel", "winRect", "winMaximized", "pipRect", "volume",
                                 "onboarded", "lastVersion", "importedV2", "lastUpdateCheck", "skipVersion", "extStations" };
  QVariantMap now = m_defaults;
  for (const QString &k : keep) { if (m_values.contains(k)) now[k] = m_values[k]; else now.remove(k); }
  now["skipMode"] = "files";   // (empty in the defaults: Main.qml fills it in at the start, from the older skipButtons)
  QStringList changedKeys;
  for (auto it = now.cbegin(); it != now.cend(); ++it) if (m_values.value(it.key()) != it.value()) changedKeys << it.key();
  for (auto it = m_values.cbegin(); it != m_values.cend(); ++it) if (!now.contains(it.key())) changedKeys << it.key();
  if (changedKeys.isEmpty()) return {};
  m_values = now;
  for (const QString &k : std::as_const(changedKeys)) emit changed(k);   // (all of them are back before the first one tells)
  m_saveTimer.start();
  return changedKeys;
}
void Settings::save() {
  m_store.write(m_file, QJsonObject::fromVariantMap(m_values), QJsonDocument::Indented);
}
