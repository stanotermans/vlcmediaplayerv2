// Subtitles and lyrics (v2.x main.js subtitles / siblingSubs / readLyrics, i18n.js langCodes, and the OpenSubtitles.com
// client). Text subtitles (a file, or a text track inside the video) become WebVTT through the slim FFmpeg and are
// drawn by the interface, so their font, size, colours, delay and speed are ours; image subtitles (PGS, DVD, DVB) are
// drawn by libVLC (VlcPlayer.setSpu).
#pragma once
#include <QNetworkAccessManager>
#include <QObject>
#include <QThreadPool>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class Subs : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool online READ online CONSTANT)                    // an OpenSubtitles API key is built in
  // #158: a subtitle file that isn't UTF-8 ("auto": the system's own code page, e.g. Windows-1252; or "1250" … "1258", "latin1")
  Q_PROPERTY(QString encoding MEMBER m_encoding NOTIFY encodingChanged)
  Q_PROPERTY(QString user READ user NOTIFY userChanged)           // logged in to OpenSubtitles as …
  Q_PROPERTY(bool canKeep READ canKeep CONSTANT)                  // #174: the password can be kept encrypted here (Windows)
  Q_PROPERTY(bool expired READ expired NOTIFY userChanged)        // #121: the saved login ran out or was refused (log in again)
public:
  explicit Subs(QObject *parent = nullptr);
  ~Subs() override;
  Q_INVOKABLE QStringList siblings(const QString &src) const;     // subtitle and .lrc files next to a video, same name
  Q_INVOKABLE QString readLyrics(const QString &file) const;      // a .lrc file (at most 1 MB) or an .ass one (8 MB) as text
  Q_INVOKABLE void load(int req, const QString &src, int stream); // → loaded(req, webvtt); stream -1: src is a subtitle file
  Q_INVOKABLE static QString decodeText(const QByteArray &bytes, const QString &encoding);   // #158: UTF-8 when it is, else that code page
  static QString srtToVtt(const QString &srt);   // #174: "" when there is no line with times
  Q_INVOKABLE QString testDecode(const QString &file) const;   // (testing)
  Q_INVOKABLE QStringList langCodes(const QString &text) const;   // "English, Nederlands, ger" → ["en", "nl", "de"]
  Q_INVOKABLE QString query(const QString &name) const;           // a search title from a file name
  // subtitle fonts: your own font files (copied into the app's data folder) and the fonts of the system
  Q_INVOKABLE QVariantList addFonts(const QVariantList &files);   // → [{ name, file }] of the valid ones
  Q_INVOKABLE void loadFonts(const QVariantList &fonts);          // at startup: Settings customFonts
  Q_INVOKABLE void removeFont(const QString &file);
  Q_INVOKABLE QStringList systemFonts() const;

  bool online() const { return !m_key.isEmpty(); }
  QString user() const { return m_user; }
  bool expired() const { return m_expired; }
  bool canKeep() const;
  Q_INVOKABLE void search(const QString &query, const QString &langs, const QString &src);   // → searched(result)
  Q_INVOKABLE void download(int fileId, const QString &src, const QString &lang);            // → downloaded(result)
  Q_INVOKABLE void login(const QString &username, const QString &password, bool keep = false);   // keep: log in again by itself later → loggedIn(result)
  Q_INVOKABLE void logout();
  Q_INVOKABLE QString errorText(const QVariantMap &r, const QVariantMap &texts) const;   // #174: the text for an { error }, with the reason
signals:
  void encodingChanged();
  void loaded(int req, const QString &text);
  void searched(const QVariantMap &result);      // { results: [{ fileId, name, file, lang, downloads, hi, match, title, year }] } or { error }
  void downloaded(const QVariantMap &result);    // { file, remaining } or { error }
  void loggedIn(const QVariantMap &result);      // { user } or { error }
  void userChanged();
private:
  using Done = std::function<void(int status, const QVariant &json, const QString &message)>;
  void api(const QByteArray &method, const QString &route, const QVariantMap &body, Done done);
  static QString networkReason(int code, const QString &text);
  QVariantMap error(int status, const QString &message, const QVariant &json) const;
  void send(const QNetworkRequest &r, const QByteArray &method, const QByteArray &data, std::function<void(QNetworkReply *)> done, int attempt = 0);
  void saveSession() const;
  void endSession(const QString &why);
  void relogin(std::function<void(const QVariantMap &)> done);   // → an empty map, or { error }
  void setBase(const QVariantMap &r);
  void dropSession(const QString &why);
  bool m_expired = false, m_again = false;
  QString m_login, m_pass;   // (only with "Keep me logged in")
  QString m_encoding = "auto";
  QString m_key, m_token, m_user, m_base = "https://api.opensubtitles.com/api/v1";
  QNetworkAccessManager m_net;
  QThreadPool m_pool;
  QThreadPool m_files;   // #174: subtitle files don't wait for tracks being read out of a large video
};
