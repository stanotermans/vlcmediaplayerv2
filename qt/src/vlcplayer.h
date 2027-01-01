// VlcPlayer: libVLC 3 behind a QML-friendly object. libVLC decodes straight into the memory of Qt video frames
// (no extra copy), which go to a QVideoSink (QML: VideoOutput.videoSink) and, while the mini player or the
// picture-in-picture window is open, to a second one; sound goes from libVLC to the sound card.
#pragma once
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QElapsedTimer>
#include <QVariantList>
#include <QVideoFrame>
#include <QVideoSink>
#include <QWindow>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>
#include <deque>

class VlcPlayer : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
  Q_PROPERTY(QVideoSink *extraSink READ extraSink WRITE setExtraSink NOTIFY videoSinkChanged)
  // #140: the window the picture is on (frames are timed to its screen's refreshes)
  Q_PROPERTY(QWindow *paceWindow READ paceWindow WRITE setPaceWindow NOTIFY paceWindowChanged)
  // #154: the video is HDR ("pq", "hlg"; "" = not, or shown as it is): the frames say BT.2020 with that transfer, and
  // Qt's video output maps them to the screen's normal range instead of showing them flat and pale
  Q_PROPERTY(QString hdr READ hdr WRITE setHdr NOTIFY hdrChanged)
  Q_PROPERTY(qint64 time READ time NOTIFY timeChanged)
  Q_PROPERTY(qint64 length READ length NOTIFY lengthChanged)
  Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
  Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)         // opening or buffering (the spinner)
  Q_PROPERTY(bool stalled READ stalled NOTIFY stalledChanged)       // #163: a stream that waits for data while it plays (the spinner too)
  Q_PROPERTY(bool active READ active NOTIFY stateChanged)           // something is open
  Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)   // 0…200 (libVLC's volume, 100 = normal)
  Q_PROPERTY(qreal boost READ boost WRITE setBoost NOTIFY boostChanged)   // #168: the loudest the volume goes (1: 100 %), for libvlccore's volume-boost-at-once.patch (Windows)
  Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY volumeChanged)
  Q_PROPERTY(double rate READ rate WRITE setRate NOTIFY rateChanged)
  Q_PROPERTY(QSize videoSize READ videoSize NOTIFY videoSizeChanged) // the picture's size on screen (pixel aspect applied)
  Q_PROPERTY(bool keepSpu MEMBER m_keepSpu)
  Q_PROPERTY(QString version READ version NOTIFY versionChanged)
  Q_PROPERTY(QStringList startArgs MEMBER m_startArgs)
  // Settings → General → Save a log: libVLC's messages (errors only, or all) go to this file ("" = no log)
  Q_PROPERTY(QString logFile READ logFile WRITE setLogFile NOTIFY logChanged)
  Q_PROPERTY(bool logAll READ logAll WRITE setLogAll NOTIFY logChanged)              // more libVLC start options (passthrough), before the first file
  // #167: live TV (HLS): the channel keeps only its last seconds or minutes (length), and they move on. Where they begin, on
  // time's scale (libVLC counts from what the channel had when it was opened); 0 for anything else
  Q_PROPERTY(qint64 liveStart READ liveStart NOTIFY lengthChanged)
  Q_PROPERTY(bool isDvd READ isDvd NOTIFY stateChanged)
  Q_PROPERTY(QSize frameSize READ frameSize NOTIFY videoSizeChanged)   // the picture in pixels (before the pixel aspect)
  Q_PROPERTY(int projection READ projection NOTIFY projectionChanged)  // #78: 1 = a 360° video (equirectangular), 0 = flat
  Q_PROPERTY(QVariantList pose READ pose NOTIFY projectionChanged)     // its starting view: [yaw, pitch, field of view] in degrees
  Q_PROPERTY(int title READ title NOTIFY titleChanged)               // DVD: the title that plays (menus are titles too)
  Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
  Q_PROPERTY(QString error READ error NOTIFY errorChanged)
  Q_PROPERTY(int framesShown READ framesShown NOTIFY timeChanged)
  // #137: black bars inside the picture (letterbox, pillarbox), found in the frames that play: { t, b, l, r } in the
  // picture's pixels, all 0 until frames from several moments agree; looked for while autoCropOn
  Q_PROPERTY(QVariantMap autoCrop READ autoCrop NOTIFY autoCropChanged)
  Q_PROPERTY(bool autoCropOn READ autoCropOn WRITE setAutoCropOn NOTIFY autoCropChanged)
public:
  explicit VlcPlayer(QObject *parent = nullptr);
  ~VlcPlayer() override;
  QVideoSink *videoSink() const { return m_sink; }
  void setVideoSink(QVideoSink *s) { if (m_sink != s) { m_sink = s; if (s && m_last.isValid()) s->setVideoFrame(m_last); emit videoSinkChanged(); } }
  QVideoSink *extraSink() const { return m_extra; }
  QWindow *paceWindow() const { return m_paceWin; }
  void setPaceWindow(QWindow *w);
  void setExtraSink(QVideoSink *s) { if (m_extra != s) { m_extra = s; if (s && m_last.isValid()) s->setVideoFrame(m_last); emit videoSinkChanged(); } }
  qint64 time() const { return m_time; }
  qint64 length() const { return m_length; }
  qint64 liveStart() const { return m_liveStart; }
  QString hdr() const { return m_hdr; }
  void setHdr(const QString &h);
  // through FFmpeg (#66) the length comes from the library; when its look at the file finishes after the file opened,
  // it is given here (else the length, and with it the seek bar, stayed unknown)
  Q_INVOKABLE void setKnownLength(double seconds);
  bool playing() const { return m_playing; }
  bool loading() const { return m_loading; }
  bool active() const { return m_mp != nullptr; }
  int volume() const { return m_volume; }
  qreal boost() const { return m_boost; }
  void setBoost(qreal b);
  void setVolume(int v);
  bool muted() const { return m_muted; }
  void setMuted(bool m);
  double rate() const { return m_rate; }
  void setRate(double r);
  QSize videoSize() const { return m_videoSize; }
  QString version() const { return m_version; }
  bool isDvd() const { return m_dvd; }
  QString logFile() const;
  void setLogFile(const QString &f);
  bool logAll() const { return m_logAll; }
  void setLogAll(bool a);
  QSize frameSize() const { return m_frameSize; }
  int projection() const { return m_projection; }
  QVariantList pose() const { return m_pose; }
  int title() const { return m_title; }
  bool recording() const { return m_recording; }
  QString error() const { return m_error; }
  int framesShown() const { return m_frames.load(); }
  bool stalled() const { return m_stalled; }
  Q_INVOKABLE void testFreeze(bool said);   // (testing: as if the decoder had stopped, and whether it said so)

  // a file, or a URL (http…, dvd://…); startMs: where to begin
  Q_INVOKABLE void open(const QString &src, qint64 startMs = 0, const QStringList &options = {});   // options: ":soundfont=…"
  Q_INVOKABLE void play();
  Q_INVOKABLE void pause();
  Q_INVOKABLE void togglePause() { m_playing ? pause() : play(); }
  Q_INVOKABLE void seek(qint64 ms);
  Q_INVOKABLE void reopen(const QStringList &options);   // the same file with other options, from where it is (paused stays paused)
  Q_INVOKABLE void answerLogin(bool ok, const QString &user = QString(), const QString &password = QString());   // #177
  Q_INVOKABLE void stop();
  static QString oggCopy(const QString &src);   // #114: where the Matroska copy of an Ogg file is kept
  Q_INVOKABLE void nextFrame();
  Q_INVOKABLE QVariantList audioTracks() const;               // [{ id, name, lang }] (id -1 = off; lang: as the file writes it)
  Q_INVOKABLE bool audioWasChosen() const { return m_audioChosen != -2; }   // (else: libVLC's own choice)
  Q_INVOKABLE int audioTrack() const;
  Q_INVOKABLE void setAudioTrack(int id);
  Q_INVOKABLE bool snapshot(const QString &file) const;
  // libVLC's subtitle tracks (image subtitles: PGS, DVD, DVB). Off by default (text subtitles are drawn by the
  // interface); keepSpu leaves libVLC's choice alone (a DVD's menus).
  Q_INVOKABLE QVariantList spuTracks() const;                 // [{ id, name }] without "Disable"
  Q_INVOKABLE void setSpu(int id);                            // -1: off
  Q_INVOKABLE void setSpuDelay(double seconds);       // the picture on screen, as PNG or JPEG
  Q_INVOKABLE void log(const QString &line);                  // testing: appends a line to VLCR_LOG
  Q_INVOKABLE void note(const QString &line);                 // #96: a line in the log (Save a log) and on the terminal

  // audio: VLC's own 10-band equalizer ([preamp, 10 bands] in dB, or null: off), its audio filters (compressor,
  // spatializer, stereo widener; "" = none) with their settings [[name, "f"|"i"|"b", value]], surround → stereo,
  // the sound earlier/later than the picture, and "fast seek" (keyframes) from the next file on
  Q_INVOKABLE void setEqualizer(const QVariant &bands);
  Q_INVOKABLE bool setAudioFx(const QString &filters, const QVariantList &params);
  Q_INVOKABLE void setStereo(bool downmix);
  Q_INVOKABLE void setAudioDelay(double ms);
  Q_INVOKABLE void changeAudioDelay(double ms, const QStringList &options);   // #181: while it plays: a large change opens the file again where it is
  Q_INVOKABLE double audioDelayNow() const;   // (ms)
  Q_INVOKABLE void setFastSeek(bool on) { m_fastSeek = on; }
  // DVD menus (libdvdnav): navigate 0 OK, 1 up, 2 down, 3 left, 4 right; the disc's menu; titles; the mouse over a
  // menu in video pixels (moves the highlight; click presses it)
  Q_INVOKABLE void navigate(int mode);
  Q_INVOKABLE bool dvdMenu();
  Q_INVOKABLE QVariantList titles() const;                    // [{ duration, name, menu, interactive }]
  Q_INVOKABLE void setTitle(int i);
  Q_INVOKABLE int dvdMouse(int x, int y, bool click);
  // VLC's Record: the playing streams saved unchanged (with sound) into folder until record(false)
  Q_INVOKABLE bool record(bool on, const QString &folder = {});

  QVariantMap autoCrop() const;
  bool autoCropOn() const { return m_cropOn; }
  void setAutoCropOn(bool on);
  Q_INVOKABLE QVariantMap testBars() const;   // testing: what the last frame alone shows
  Q_INVOKABLE QVariantMap stats() const;      // #171: libVLC's counts and Vela's own, for the statistics panel
signals:
  void autoCropChanged();
  void videoSinkChanged();
  void paceWindowChanged();
  void timeChanged();
  void lengthChanged();
  void hdrChanged();
  void stateChanged();
  void volumeChanged();
  void boostChanged();
  void rateChanged();
  void videoSizeChanged();
  void projectionChanged();
  void errorChanged();
  void ended();          // played to the end
  void loginAsked(const QString &host, const QString &user, bool again);   // #177: the server wants a name and password: answerLogin
  void loginOver();      // … and doesn't any more (stopped, another file)
  void failed();         // libVLC could not play it
  void pictureStopped(bool card); // #171: the sound goes on, but no new picture came for some seconds; card: the graphics card's decoder gave up
  void stalledChanged();
  void versionChanged();
  void logChanged();
  void titleChanged();
  void recordingChanged();

public:
  // a stalled network stream can keep libVLC's stop busy for long: the app then ends without unloading libVLC
  static bool stopsPending();
  void askLogin(const QString &user);   // (from libVLC's thread, through the event loop)

private:
  static void release(void *mp, int waitMs);   // stop and release on a worker thread, waiting at most waitMs
  // libVLC video callbacks (on libVLC's video thread)
  static unsigned onFormat(void **opaque, char *chroma, unsigned *w, unsigned *h, unsigned *pitches, unsigned *lines);
  static void onCleanup(void *opaque);
  static void *onLock(void *opaque, void **planes);
  static void onUnlock(void *opaque, void *picture, void *const *planes);
  static void onDisplay(void *opaque, void *picture);
  void poll();
  bool load();
  void startAsync();                          // #131
  bool started(void *instance, const QString &err);
  void show(const QVideoFrame &fr);

  QPointer<QVideoSink> m_sink, m_extra;
  QVideoFrame m_last;
  bool m_cropOn = false;
  QList<QRect> m_barSamples;                  // #137: per sampled frame, the part that is not a bar
  QRect m_bars;                               // what all samples agree on (empty: none yet)
  QSize m_barsFrame;
  qint64 m_lastBarSample = -1;
  void sampleBars(const QVideoFrame &fr);
  void resetBars();
  QTimer m_timer;
  qint64 m_time = 0, m_length = 0;
  bool m_playing = false, m_loading = false, m_muted = false;
  qreal m_boost = 1;
  void applyBoost() const;
  bool nothingPlayed() const;
  int m_volume = 80, m_state = 0;
  double m_rate = 1;
  QStringList m_startArgs;
  bool m_starting = false;                    // #131: libVLC is starting on a worker thread
  QVariantMap m_pendingOpen;                  // a file asked for meanwhile
  bool m_pendingPause = false;                // … and paused before it could play
  bool m_logAll = false;
  qint64 m_liveStart = 0; bool m_hls = false;   // #167
  int m_logins = 0; bool m_loginRefused = false;   // #177: how often this server asked; no answer was given
  bool m_dvd = false, m_recording = false, m_fastSeek = false;
  // #66: playing through FFmpeg (the time counts from where FFmpeg started)
  bool m_tc = false, m_pauseWhenPlaying = false;
  qint64 m_endSeen = 0;                 // when libVLC first said "ended" while nothing seemed to have played
  bool m_delayLater = false;            // #181: the audio delay changed a lot while paused: opened again on play, with these
  QStringList m_delayOpts;
  qint64 m_tcOffset = 0, m_tcLength = 0, m_tcPlayed = 0;
  QElapsedTimer m_tcClock;
  QString m_src;
  QStringList m_opts;
  QString m_hdr;
  // #114: libVLC 3's Ogg reader lands seconds away from where you seek (more, the further in). An Ogg file is copied
  // once into Matroska (no re-encoding, kept in the cache); the copy is played, and seeking in it is exact.
  bool m_ogg = false;                     // the open file is Ogg, played from the file itself (its copy is not ready yet)
  QString m_oggJob;                       // the file whose copy is being made
  int m_title = -1;
  void *holdChild(const char *type) const;
  void applyFx(void *o) const;
  void applyStereo() const;
  void makeOggCopy(const QString &src);
  double m_sar = 0;                       // pixel aspect ratio of the video track (0: not read yet)
  int m_projection = 0;
  QVariantList m_pose;
  int m_spu = -1;
  qint64 m_spuDelay = 0;
  bool m_keepSpu = false, m_spuApplied = false;
  int m_audioChosen = -2;                 // the audio track that was chosen (-2: libVLC's own choice), kept by reopen()
  // #171: a picture that stops while the sound goes on (checkPicture)
  void checkPicture();
  bool m_slave = false; qint64 m_stillT = -1, m_stillAt = 0; int m_stillFrames = 0;   // #163: libVLC's time that stands still (see poll)
  int m_hwAt = 0, m_diedAt = 0; bool m_oneThread = false;
  int m_seenFrames = 0, m_died = 0; qint64 m_seenAt = 0, m_seenTime = 0, m_countedAt = 0, m_longest = 0, m_heldUntil = 0;
  bool m_url = false, m_stalled = false, m_testFrozen = false; qint64 m_movedAt = 0, m_movedTime = -1;
  QSize m_videoSize, m_frameSize;
  QString m_version, m_error;
  std::atomic<int> m_frames{0};
  std::atomic<int> m_toWindow{0}, m_skipped{0};   // #171: frames handed to the window, and left out (a newer one came first)
  // Pictures libVLC writes into. A picture is used again only when nothing holds it any more: not libVLC (the ring of
  // the last SLOTS it asked for), not the frame that waits to be shown and not a frame on the screen (#112: with a
  // fixed ring a picture could be written while the renderer was still reading it, when the interface was busy for
  // a moment; that stopped the app). Only the newest picture waits to be shown, so a busy interface holds one.
public:
  struct Picture { QByteArray data; QSize size; QSize fit; int stride[3] = {}; int lines[3] = {}; };   // fit: the picture in it (#167)
private:
  static constexpr int SLOTS = 6;
  std::mutex m_lock;
  QVideoFrameFormat m_format;
  bool m_fresh = false;                   // m_format is this file's (not the last one's)
  QSize m_fmtFit;                         // #167: the size of the picture the frames hold now (set where libVLC asks the format)
  QSize m_sizedFor;                       // the size the pixel aspect was read for
  int m_stride[3] = {}, m_lines[3] = {};
  std::vector<std::shared_ptr<Picture>> m_pool;
  std::shared_ptr<Picture> m_slots[SLOTS];
  // #140 (libVLC's thread): its last call for a frame, the smoothed time of it and the frame interval
  std::atomic<qint64> m_arrive{0};
  qint64 m_ideal = 0, m_period = 0;
  std::atomic<qint64> m_target{0}; qint64 m_prevIdeal = 0;   // the refresh the last frame went to, and that frame's smoothed time
  int m_steady = 0;
  qint64 pace();
  void deliver(bool picture);
  void onSwap();
  void onSynced();
  std::atomic<bool> m_drawing{false};   // (#140) the window draws at every refresh
  std::atomic<qint64> m_handed{0};      // #171: when a frame went to the window that no picture has taken yet (0: one has)
  QMetaObject::Connection m_syncConn;
  QPointer<QWindow> m_paceWin;
  QMetaObject::Connection m_paceConn, m_swapConn;
  struct Due { std::shared_ptr<Picture> p; qint64 target; qint64 at; };   // (target: the refresh it goes on; 0: at once; at: when it came)
  std::deque<Due> m_due;                                        // (under m_lock) frames to show, newest last
  bool m_posted = false;
  int m_next = 0;
  void *m_mp = nullptr;
};
