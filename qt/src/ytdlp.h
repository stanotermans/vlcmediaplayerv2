// #156 / #163: links to video sites (YouTube, Vimeo, Twitch, SoundCloud, …) play through yt-dlp. Vela does not ship it:
// it is downloaded once, after asking, from yt-dlp's own GitHub releases (checked against their SHA2-256SUMS), kept in
// <data>/yt-dlp and updated once a week the same way. For each link yt-dlp tells the stream's address (a picture
// and a sound stream, or one), its title and the headers it needs; libVLC plays those. The addresses expire after some
// hours, so a link is asked again each time it plays (the library keeps the page's link).
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QProcess>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class YtDlp : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(bool supported READ supported CONSTANT)              // (not on Android or iOS)
  Q_PROPERTY(bool installed READ installed NOTIFY changed)
  Q_PROPERTY(QString version READ version NOTIFY changed)
  Q_PROPERTY(QString state READ state NOTIFY changed)             // "", "downloading", "updating", or the last error
  Q_PROPERTY(bool busy READ busy NOTIFY changed)                  // downloading or updating
  Q_PROPERTY(bool latest READ latest NOTIFY changed)              // just looked: there is no newer one
  Q_PROPERTY(double progress READ progress NOTIFY changed)        // the download, 0…1
public:
  explicit YtDlp(QObject *parent = nullptr);
  bool supported() const;
  bool installed() const;
  QString version() const { return m_version; }
  QString state() const { return m_state; }
  bool busy() const { return m_state == "downloading" || m_state == "updating"; }
  bool latest() const { return m_latest; }
  double progress() const { return m_progress; }
  Q_INVOKABLE int age() const;                    // how many days old the version is (its name is its date; -1: not known)
  // a link yt-dlp is for: a page on a video site ("known": the well-known sites; "any": every web page that is not a media
  // file or a stream libVLC reads itself)
  Q_INVOKABLE bool wants(const QString &url, const QString &mode) const;
  Q_INVOKABLE void install();                     // → installDone(ok, error)
  Q_INVOKABLE void update(bool force = false);    // (at most once a week unless forced) → updateDone(ok, error)
  Q_INVOKABLE bool remove();
  // → resolved(url, { ok, url, audio, title, duration, live, userAgent, referrer, error, sounds }). maxHeight 0: no limit
  // sounds (#163): the video's sound in several languages: [{ lang, original, current, url, chunk, headers }], else empty
  // cookiesFrom (#173): a browser whose cookies yt-dlp signs in with ("firefox", "chrome" …; "": none)
  Q_INVOKABLE void resolve(const QString &url, int maxHeight, const QString &cookiesFrom = QString());
  Q_INVOKABLE QStringList resolveArgs(const QString &url, int maxHeight, const QString &cookiesFrom = QString()) const;   // (testing too)
  Q_INVOKABLE QString program() const { return programPath(); }
  static QString programPath();
  static QStringList cookieArgs(const QString &cookiesFrom);                          // (#173) none for an unknown browser
  static QString plainError(const QByteArray &said, const QString &cookiesFrom);      // what went wrong, from yt-dlp's own words
  Q_INVOKABLE double buffered(const QString &local) const;   // #163: 0…1: how far a stream resolved here has come in (0: not known)
  Q_INVOKABLE int streamError(const QString &local) const;   // #163: the site refused that stream (its HTTP status; 1: no answer; 0: fine)
  Q_INVOKABLE QString address(const QVariantMap &sound) const;   // #163: the address of one of `sounds` (see resolved)
signals:
  void changed();
  void updateDone(bool ok, const QString &error);
  void installDone(bool ok, const QString &error);
  void resolved(const QString &url, const QVariantMap &result);
private:
  static QString dir();
  void readVersion();
  void fetch(bool updating, bool quiet);
  void setState(const QString &s) { m_state = s; emit changed(); }
  QNetworkAccessManager m_net;
  QString m_version, m_state;
  double m_progress = 0;
  bool m_latest = false;
};
