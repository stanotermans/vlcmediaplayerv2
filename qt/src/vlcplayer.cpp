#include "vlcplayer.h"
#include "vsync.h"
#include "system.h"
#include <cstdlib>
#include <QPointer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QProcess>
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#include "android.h"
#endif
#include <QFileInfo>
#include <QCryptographicHash>
#include <QStandardPaths>
#include <QMetaObject>
#include <cstring>
#include <atomic>
#include <chrono>
#include <thread>
#include <QQuickWindow>
#include <future>
#include <thread>
#include <QImage>
#include <QDateTime>
#include <cstdarg>
#include <cstdio>
#include <QRegularExpression>
#include <QAbstractVideoBuffer>
#ifdef _WIN32
#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#else
#include <dlfcn.h>
#endif

// ---- libVLC, loaded at runtime (the folder "vlc" next to the program, or VLCR_VLC) ----
typedef struct libvlc_instance_t libvlc_instance_t;
typedef struct libvlc_media_t libvlc_media_t;
typedef struct libvlc_media_player_t libvlc_media_player_t;
typedef void *(*lock_cb)(void *, void **);
typedef void (*unlock_cb)(void *, void *, void *const *);
typedef void (*display_cb)(void *, void *);
typedef unsigned (*format_cb)(void **, char *, unsigned *, unsigned *, unsigned *, unsigned *);
typedef void (*cleanup_cb)(void *);
struct track_desc { int id; char *name; track_desc *next; };   // libvlc_track_description_t
struct title_desc { int64_t duration; char *name; unsigned flags; };   // libvlc_title_description_t
// libvlc_media_track_t and libvlc_video_track_t (libVLC 3), for the pixel aspect ratio and 360° video (#78)
struct video_track { unsigned height, width, sar_num, sar_den, fr_num, fr_den; int orientation, projection; float yaw, pitch, roll, fov; };
struct media_track { uint32_t codec, fourcc; int id; int type; int profile, level; void *detail; unsigned bitrate; char *language, *description; };
struct media_stats {   // libvlc_media_stats_t (libVLC 3), for the statistics panel (#171)
  int read_bytes; float input_bitrate; int demux_read_bytes; float demux_bitrate; int demux_corrupted, demux_discontinuity;
  int decoded_video, decoded_audio, displayed_pictures, lost_pictures, played_abuffers, lost_abuffers, sent_packets, sent_bytes; float send_bitrate;
};
struct vlc_event { int type; void *obj; };   // the beginning of libvlc_event_t
struct dialog_cbs {                          // libvlc_dialog_cbs (libVLC 3)
  void (*error)(void *, const char *, const char *);
  void (*login)(void *, void *, const char *, const char *, const char *, bool);
  void (*question)(void *, void *, const char *, const char *, int, const char *, const char *, const char *);
  void (*progress)(void *, void *, const char *, const char *, bool, float, const char *);
  void (*cancel)(void *, void *);
  void (*update_progress)(void *, void *, float, const char *);
};
static struct {
  libvlc_instance_t *(*new_)(int, const char *const *);
  const char *(*get_version)();
  libvlc_media_t *(*media_new_path)(libvlc_instance_t *, const char *);
  libvlc_media_t *(*media_new_location)(libvlc_instance_t *, const char *);
  libvlc_media_t *(*media_new_callbacks)(libvlc_instance_t *, int (*)(void *, void **, uint64_t *), ptrdiff_t (*)(void *, unsigned char *, size_t),
                                         int (*)(void *, uint64_t), void (*)(void *), void *);
  void (*media_add_option)(libvlc_media_t *, const char *);
  void (*media_release)(libvlc_media_t *);
  libvlc_media_player_t *(*mp_new_from_media)(libvlc_media_t *);
  void (*mp_release)(libvlc_media_player_t *);
  int (*mp_play)(libvlc_media_player_t *);
  void (*mp_set_pause)(libvlc_media_player_t *, int);
  void (*mp_stop)(libvlc_media_player_t *);
  int64_t (*mp_get_time)(libvlc_media_player_t *);
  void (*mp_set_time)(libvlc_media_player_t *, int64_t);
  int64_t (*mp_get_length)(libvlc_media_player_t *);
  float (*mp_get_position)(libvlc_media_player_t *);
  int (*mp_get_state)(libvlc_media_player_t *);
  int (*audio_set_volume)(libvlc_media_player_t *, int);
  void (*audio_set_mute)(libvlc_media_player_t *, int);
  int (*mp_set_rate)(libvlc_media_player_t *, float);
  void (*mp_next_frame)(libvlc_media_player_t *);
  track_desc *(*audio_get_track_description)(libvlc_media_player_t *);
  int (*audio_get_track)(libvlc_media_player_t *);
  int (*audio_set_track)(libvlc_media_player_t *, int);
  void (*track_description_list_release)(track_desc *);
  track_desc *(*video_get_spu_description)(libvlc_media_player_t *);
  int (*video_set_spu)(libvlc_media_player_t *, int);
  int (*video_set_spu_delay)(libvlc_media_player_t *, int64_t);
  libvlc_media_t *(*mp_get_media)(libvlc_media_player_t *);
  unsigned (*media_tracks_get)(libvlc_media_t *, media_track ***);
  void (*media_tracks_release)(media_track **, unsigned);
  void (*video_set_callbacks)(libvlc_media_player_t *, lock_cb, unlock_cb, display_cb, void *);
  void (*video_set_format_callbacks)(libvlc_media_player_t *, format_cb, cleanup_cb);
  int (*video_get_size)(libvlc_media_player_t *, unsigned, unsigned *, unsigned *);
  void *(*eq_new)();
  void (*eq_release)(void *);
  int (*eq_set_preamp)(void *, float);
  int (*eq_set_amp)(void *, float, unsigned);
  int (*mp_set_equalizer)(libvlc_media_player_t *, void *);
  int (*audio_set_delay)(libvlc_media_player_t *, int64_t);
  void (*navigate)(libvlc_media_player_t *, unsigned);
  int (*get_titles)(libvlc_media_player_t *, title_desc ***);
  void (*titles_release)(title_desc **, unsigned);
  int (*get_title)(libvlc_media_player_t *);
  void (*set_title)(libvlc_media_player_t *, int);
  void (*log_set)(libvlc_instance_t *, void (*)(void *, int, const void *, const char *, va_list), void *);
  int (*media_get_stats)(libvlc_media_t *, media_stats *);
  void *(*mp_event_manager)(libvlc_media_player_t *);
  int (*event_attach)(void *, int, void (*)(const vlc_event *, void *), void *);
  void (*dialog_set_callbacks)(libvlc_instance_t *, const dialog_cbs *, void *);
  int (*dialog_post_login)(void *, const char *, const char *, bool);
  int (*dialog_dismiss)(void *);
} vlc;
// the log (Settings → General → Save a log)
static std::mutex logLock;
static QString logPath;
static bool logEverything;
static void writeLog(int level, QString text) {
  static const QRegularExpression password("(://[^/\\s:@]*):[^/\\s]*@");   // #177: ftp://name:password@server
  text.replace(password, "\\1:***@");
  std::lock_guard<std::mutex> g(logLock);
  if (logPath.isEmpty()) return;
  QFile f(logPath);
  if (f.open(QIODevice::Append | QIODevice::Text))
    f.write((QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + (level >= 4 ? " [error] " : level == 3 ? " [warning] " : " [info] ") + text + "\n").toUtf8());
}
// #171: the video decoder gave up (the graphics card had no room for a picture for a second, or its driver was started
// again): see checkPicture. And how often a decoder on the graphics card was started
static std::atomic<int> g_decoderDied{0}, g_hwUsed{0};
static void onLog(void *, int level, const void *, const char *fmt, va_list args) {
  if (level >= 4 && (std::strstr(fmt, "avcodec_send_packet critical error") || std::strstr(fmt, "avcodec_receive_frame critical error") || std::strstr(fmt, "Failed to map source surface"))) g_decoderDied++;
  else if (std::strstr(fmt, "for hardware decoding")) g_hwUsed++;
  if (level < (logEverything ? 2 : 4)) return;                 // 2 notice, 3 warning, 4 error (debug left out)
  char line[1024]; vsnprintf(line, sizeof line, fmt, args);
  writeLog(level, "libVLC: " + QString::fromUtf8(line));
}
static const QString ONE_THREAD = QStringLiteral(":avcodec-threads=1");   // (Engine.options)
static libvlc_instance_t *inst;
static qint64 steadyNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }   // (#140)

// VLC's audio filters, the stereo mode, recording and DVD mouse input are object variables (like VLC's own interface
// sets them); libvlc has no calls for them, so they are set through libvlccore (the media player is a VLC object)
typedef union { int64_t i_int; int b_bool; float f_float; char *psz_string; void *p_address; struct { int32_t x, y; } c; } vlc_value_t;
typedef struct { int i_type; int i_count; vlc_value_t *p_values; } vlc_list_t;
enum { VAR_BOOL = 0x20, VAR_INTEGER = 0x30, VAR_STRING = 0x40, VAR_FLOAT = 0x50, VAR_COORDS = 0xA0 };
static struct {
  int (*var_Create)(void *, const char *, int);
  int (*var_SetChecked)(void *, const char *, int, vlc_value_t);
  vlc_list_t *(*list_children)(void *);
  void (*obj_hold)(void *);
  void (*obj_release)(void *);
  void (*free_)(void *);
  int (*var_Trigger)(void *, const char *);
} core;
static bool coreOk() { return core.var_Create && core.var_SetChecked && core.list_children && core.obj_hold && core.obj_release && core.free_; }
static void setVar(void *o, const char *name, int type, vlc_value_t v) {
  if (core.var_SetChecked(o, name, type, v) != 0) { core.var_Create(o, name, type); core.var_SetChecked(o, name, type, v); }
}
static void *eq;                                     // the equalizer (NULL: off), kept across files
static int64_t audioDelayUs;
static int stereoMode;                               // 0 as in the file, 1 stereo (downmix)
static QByteArray fxFilters;                         // "compressor:spatializer"
static QList<QPair<QByteArray, QPair<int, double>>> fxParams;

// #131: libVLC's DLLs and libvlc_new, without touching the player (it may run on a worker thread). On some PCs this
// sometimes takes 15–45 seconds (a virus scanner checking libVLC's files, a slow disk after waking up); on the
// interface's thread the window stayed away all that time.
#ifdef _WIN32
// libVLC 3's audio output for Windows (mmdevice) crashes when Windows refuses the volume of its sound session: it goes on
// with a pointer that was never set. That happens in AVG's and Avast's sandbox, which tries a program they don't know yet
// before it may start. The same question is asked here first; when it is refused, libVLC gets its older output (DirectSound).
static bool sessionVolumeRefused() {
  if (qEnvironmentVariableIsSet("VLCR_TEST_NO_VOLUME")) return true;   // (testing)
  const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  bool refused = false;
  IMMDeviceEnumerator *e = nullptr; IMMDevice *d = nullptr; IAudioSessionManager *m = nullptr; ISimpleAudioVolume *v = nullptr;
  if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(&e)))
      && SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eConsole, &d))
      && SUCCEEDED(d->Activate(__uuidof(IAudioSessionManager), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&m))))
    refused = FAILED(m->GetSimpleAudioVolume(nullptr, FALSE, &v));
  if (!refused && v) v->Release();
  if (m) m->Release();
  if (d) d->Release();
  if (e) e->Release();
  if (SUCCEEDED(co)) CoUninitialize();
  return refused;
}
#endif
static libvlc_instance_t *startLib(const QStringList &startArgs, bool quiet, QString *err) {
#ifdef _WIN32
  QString dir = qEnvironmentVariable("VLCR_VLC", QCoreApplication::applicationDirPath() + "/vlc");
  SetDllDirectoryW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(dir).utf16()));
  HMODULE dll = LoadLibraryW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(dir + "/libvlc.dll").utf16()));
  if (!dll) { *err = "libVLC not found in " + dir; return nullptr; }
#define LOAD(f, s) if (!(*(FARPROC *)&vlc.f = GetProcAddress(dll, s))) { *err = "libVLC: missing " s; return nullptr; }
#else
  // the bundled libVLC (phase 7 packages it next to the program), or the system's
  QString dir = qEnvironmentVariable("VLCR_VLC", QCoreApplication::applicationDirPath() + "/vlc");
  auto open = [](const QString &p) { return dlopen(p.toUtf8().constData(), RTLD_NOW | RTLD_GLOBAL); };
#ifdef __APPLE__
  // VLC.app's layout (scripts/fetch-vlc.js): lib/ and plugins/ side by side. libVLC and the plugins ask for
  // @rpath/libvlccore.dylib, an rpath only VLC's own program has: loading libvlccore by its full path first makes
  // that name refer to it (the dylibs keep VideoLAN's signatures)
  if (!qEnvironmentVariableIsSet("VLC_PLUGIN_PATH")) qputenv("VLC_PLUGIN_PATH", QString(dir + "/plugins").toUtf8());
  if (!open(dir + "/lib/libvlccore.dylib")) open(dir + "/lib/libvlccore.9.dylib");
  void *dll = open(dir + "/lib/libvlc.dylib");
  if (!dll) dll = open(dir + "/lib/libvlc.5.dylib");
#elif defined(Q_OS_ANDROID)
  // #53: VideoLAN's libVLC for Android (libvlc-all, one libvlc.so with its plugins and libvlccore inside), in the APK.
  // Java loads it, so that its JNI_OnLoad gives VLC's Android parts (audio output, hardware decoding) the Java VM.
  Q_UNUSED(dir);
  const QString so = Android::nativeLibraryDir() + "/libvlc.so";
  QJniObject::callStaticMethod<void>("java/lang/System", "load", "(Ljava/lang/String;)V", QJniObject::fromString(so).object<jstring>());
  QJniEnvironment().checkAndClearExceptions();
  void *dll = open(so);
#else
  // build/vlc-linux: lib/libvlc.so.5, lib/libvlccore.so.9 and lib/vlc/plugins (found next to libvlccore)
  void *dll = open(dir + "/lib/libvlc.so.5");
  if (!dll) dll = open("libvlc.so.5");                                 // a system libVLC (development)
#endif
  if (!dll) { *err = "libVLC not found in " + dir; return nullptr; }
#define LOAD(f, s) if (!(*(void **)&vlc.f = dlsym(dll, s))) { *err = "libVLC: missing " s; return nullptr; }
#endif
  LOAD(new_, "libvlc_new") LOAD(get_version, "libvlc_get_version")
  LOAD(media_new_path, "libvlc_media_new_path") LOAD(media_release, "libvlc_media_release")
  LOAD(media_new_location, "libvlc_media_new_location") LOAD(media_new_callbacks, "libvlc_media_new_callbacks") LOAD(media_add_option, "libvlc_media_add_option")
  LOAD(audio_set_mute, "libvlc_audio_set_mute") LOAD(mp_set_rate, "libvlc_media_player_set_rate") LOAD(mp_next_frame, "libvlc_media_player_next_frame")
  LOAD(audio_get_track_description, "libvlc_audio_get_track_description") LOAD(audio_get_track, "libvlc_audio_get_track")
  LOAD(audio_set_track, "libvlc_audio_set_track") LOAD(track_description_list_release, "libvlc_track_description_list_release")
  LOAD(video_get_spu_description, "libvlc_video_get_spu_description") LOAD(video_set_spu, "libvlc_video_set_spu") LOAD(video_set_spu_delay, "libvlc_video_set_spu_delay")
  LOAD(mp_event_manager, "libvlc_media_player_event_manager") LOAD(event_attach, "libvlc_event_attach")
  LOAD(dialog_set_callbacks, "libvlc_dialog_set_callbacks") LOAD(dialog_post_login, "libvlc_dialog_post_login") LOAD(dialog_dismiss, "libvlc_dialog_dismiss")
  LOAD(media_get_stats, "libvlc_media_get_stats") LOAD(mp_get_media, "libvlc_media_player_get_media") LOAD(media_tracks_get, "libvlc_media_tracks_get") LOAD(media_tracks_release, "libvlc_media_tracks_release")
  LOAD(mp_new_from_media, "libvlc_media_player_new_from_media") LOAD(mp_release, "libvlc_media_player_release")
  LOAD(mp_play, "libvlc_media_player_play") LOAD(mp_set_pause, "libvlc_media_player_set_pause") LOAD(mp_stop, "libvlc_media_player_stop")
  LOAD(mp_get_time, "libvlc_media_player_get_time") LOAD(mp_set_time, "libvlc_media_player_set_time")
  LOAD(mp_get_position, "libvlc_media_player_get_position")
  LOAD(mp_get_length, "libvlc_media_player_get_length") LOAD(mp_get_state, "libvlc_media_player_get_state")
  LOAD(audio_set_volume, "libvlc_audio_set_volume")
  LOAD(video_set_callbacks, "libvlc_video_set_callbacks") LOAD(video_set_format_callbacks, "libvlc_video_set_format_callbacks")
  LOAD(video_get_size, "libvlc_video_get_size")
  LOAD(eq_new, "libvlc_audio_equalizer_new") LOAD(eq_release, "libvlc_audio_equalizer_release")
  LOAD(eq_set_preamp, "libvlc_audio_equalizer_set_preamp") LOAD(eq_set_amp, "libvlc_audio_equalizer_set_amp_at_index")
  LOAD(mp_set_equalizer, "libvlc_media_player_set_equalizer") LOAD(audio_set_delay, "libvlc_audio_set_delay")
  LOAD(navigate, "libvlc_media_player_navigate") LOAD(get_titles, "libvlc_media_player_get_full_title_descriptions")
  LOAD(log_set, "libvlc_log_set") LOAD(titles_release, "libvlc_title_descriptions_release") LOAD(get_title, "libvlc_media_player_get_title") LOAD(set_title, "libvlc_media_player_set_title")
#ifdef _WIN32
  if (HMODULE c = GetModuleHandleW(L"libvlccore.dll")) {
#define CORE(f, s) *(FARPROC *)&core.f = GetProcAddress(c, s);
    CORE(var_Create, "var_Create") CORE(var_SetChecked, "var_SetChecked") CORE(list_children, "vlc_list_children")
    CORE(obj_hold, "vlc_object_hold") CORE(obj_release, "vlc_object_release") CORE(var_Trigger, "var_TriggerCallback")
  }
  if (HMODULE crt = LoadLibraryW(L"msvcrt.dll")) *(FARPROC *)&core.free_ = GetProcAddress(crt, "free");   // libVLC is built against msvcrt
#else
  {
#ifdef __APPLE__
    void *c = open(dir + "/lib/libvlccore.dylib");
    if (!c) c = open(dir + "/lib/libvlccore.9.dylib");
#elif defined(Q_OS_ANDROID)
    void *c = dll;                                   // libvlccore is inside libvlc.so
#else
    void *c = open(dir + "/lib/libvlccore.so.9");
    if (!c) c = open("libvlccore.so.9");
#endif
    if (!c) c = RTLD_DEFAULT;
    *(void **)&core.var_Create = dlsym(c, "var_Create"); *(void **)&core.var_SetChecked = dlsym(c, "var_SetChecked");
    *(void **)&core.list_children = dlsym(c, "vlc_list_children"); *(void **)&core.obj_hold = dlsym(c, "vlc_object_hold");
    *(void **)&core.obj_release = dlsym(c, "vlc_object_release"); *(void **)&core.var_Trigger = dlsym(c, "var_TriggerCallback");
    core.free_ = free;
  }
#endif
  // --quiet also keeps libVLC's messages from the log; with the log on they are wanted
  QList<QByteArray> keep = { "--no-video-title-show", "--no-sub-autodetect-file", quiet ? "--quiet" : "--verbose=2", "--no-osd", "--no-snapshot-preview", "--no-lua" };   // (#171: with libVLC's statistics, as VLC: the statistics panel)
#ifdef _WIN32
  // #142: libVLC's plugin cache (plugins/plugins.dat) only counts when every plugin's size and time match what it lists.
  // The installer gives the files new times, so libVLC ignored it and loaded all ~300 plugin DLLs at every start: after
  // a fresh boot, with nothing in memory and a virus scanner checking each one, that took seconds. So on the first start
  // of a version (in this folder) libVLC rebuilds the cache itself, and a note says it was done. Only where Vela may write
  // (installed for this user, or portable): elsewhere a rebuild couldn't be saved and would scan everything at each start,
  // and the installer's cache (files keep their times since 3.2.31) is used as it is.
  const QString cacheNote = dir + "/plugins/vela-cache.txt", cacheKey = QStringLiteral(VLCR_VERSION) + " " + QDir(dir).absolutePath();
  bool cacheOk = false;
  { QFile f(cacheNote); cacheOk = f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).trimmed() == cacheKey; }
  bool cacheReset = false;
  if (!cacheOk) { QFile f(cacheNote); cacheReset = f.open(QIODevice::WriteOnly | QIODevice::Append); }
  if (cacheReset) keep << "--reset-plugins-cache";
  if (sessionVolumeRefused()) { keep << "--aout=directsound"; writeLog(1, "Windows refuses the volume of a sound session: libVLC plays through DirectSound"); }
#endif
  QList<QByteArray> all = keep;
  for (const QString &a : startArgs) all << a.toUtf8();
  QVector<const char *> args; for (const QByteArray &a : all) args << a.constData();
  System::mark("libVLC loaded");   // #131: its DLLs
  if (qEnvironmentVariableIsSet("VLCR_TEST_SLOW_VLC")) std::this_thread::sleep_for(std::chrono::milliseconds(qEnvironmentVariableIntValue("VLCR_TEST_SLOW_VLC")));   // (testing: a slow start)
  libvlc_instance_t *inst = vlc.new_(args.size(), args.data());
  if (!inst && all.size() > keep.size()) {   // #123: an option libVLC doesn't know (Extra VLC options) must not stop playback
    QVector<const char *> base; for (const QByteArray &a : keep) base << a.constData();
    inst = vlc.new_(base.size(), base.data());
    if (inst) writeLog(1, "libVLC refused the extra options " + startArgs.join(' ') + ": started without them");
  }
  if (!inst) { *err = "libvlc_new failed"; return nullptr; }
#ifdef _WIN32
  if (cacheReset) {
    QFile f(cacheNote);
    const bool saved = f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(cacheKey.toUtf8()) > 0;
    writeLog(2, saved ? "libVLC's plugin cache rebuilt (faster starts from now on)" : "libVLC's plugin cache could not be noted in " + dir);
    System::mark("plugin cache rebuilt");
  }
#endif
  return inst;
}
static std::atomic<int> g_starting{ 0 };
bool VlcPlayer::load() {
  if (inst) return true;
  if (m_starting || !m_error.isEmpty()) return false;   // starting on the worker thread (or failed)
  QString err;
  libvlc_instance_t *i = startLib(m_startArgs, logFile().isEmpty(), &err);
  return started(i, err);
}
// #131: libVLC starts on a worker thread, the window shows meanwhile; what is asked of the player before it is ready
// waits (a file to open) or is set again once it is (the equalizer, effects: Engine.qml on versionChanged)
void VlcPlayer::startAsync() {
#ifdef Q_OS_ANDROID
  load();   // (Android: through Java, on this thread)
#else
  if (inst || m_starting) return;
  m_starting = true; g_starting++;
  const QStringList args = m_startArgs; const bool quiet = logFile().isEmpty();
  QPointer<VlcPlayer> self(this);
  std::thread([self, args, quiet]() {
    QString err;
    libvlc_instance_t *i = startLib(args, quiet, &err);
    QMetaObject::invokeMethod(qApp, [self, i, err]() {
      g_starting--;
      if (!self) return;
      self->m_starting = false;
      if (self->started(i, err) && self->m_pendingOpen.contains("src")) {
        const QVariantMap p = self->m_pendingOpen; const bool paused = self->m_pendingPause; self->m_pendingOpen.clear();
        self->open(p["src"].toString(), p["startMs"].toLongLong(), p["options"].toStringList());
        if (paused) self->m_pauseWhenPlaying = true;
      }
    }, Qt::QueuedConnection);
  }).detach();
#endif
}
// #177: a file that couldn't be opened goes from "error" to "ended" at once in libVLC 3, so that poll() only saw "ended":
// no message, the file counted as watched, and with "to the trash after playing" it could be thrown away. The event says so
static std::atomic<void *> g_failed{ nullptr };
static void onFailed(const vlc_event *e, void *) { g_failed = e->obj; }
// #177: libVLC asks for a name and password on its own thread and waits for the answer. The one who takes the id out of
// g_login answers it (once: after that it is gone)
static std::mutex loginLock;
static void *g_login = nullptr;
static void *takeLogin() { std::lock_guard<std::mutex> g(loginLock); return std::exchange(g_login, nullptr); }
static void onLogin(void *p, void *id, const char *, const char *, const char *user, bool) {
  { std::lock_guard<std::mutex> g(loginLock); if (!g_login) { g_login = id; id = nullptr; } }
  if (id) { vlc.dialog_dismiss(id); return; }   // (one at a time)
  const QString name = QString::fromUtf8(user ? user : "");
  auto *self = static_cast<VlcPlayer *>(p);
  QMetaObject::invokeMethod(self, [self, name]() { self->askLogin(name == "anonymous" ? QString() : name); }, Qt::QueuedConnection);
}
static void onLoginCancel(void *p, void *id) {
  { std::lock_guard<std::mutex> g(loginLock); if (g_login != id) return; g_login = nullptr; }
  vlc.dialog_dismiss(id);
  auto *self = static_cast<VlcPlayer *>(p);
  QMetaObject::invokeMethod(self, [self]() { emit self->loginOver(); }, Qt::QueuedConnection);
}
void VlcPlayer::askLogin(const QString &user) {
  { std::lock_guard<std::mutex> g(loginLock); if (!g_login) return; }   // (stopped meanwhile)
  emit loginAsked(QUrl(m_src).host(), user, m_logins++ > 0);
}
void VlcPlayer::answerLogin(bool ok, const QString &user, const QString &password) {
  void *id = takeLogin();
  if (!id) return;
  if (ok) vlc.dialog_post_login(id, user.toUtf8().constData(), password.toUtf8().constData(), false);
  else { m_loginRefused = true; vlc.dialog_dismiss(id); }
}
bool VlcPlayer::started(void *instance, const QString &err) {
  if (!instance) { m_error = err; m_pendingOpen.clear(); emit errorChanged(); return false; }
  inst = static_cast<libvlc_instance_t *>(instance);
  m_version = QString::fromUtf8(vlc.get_version());
  vlc.log_set(inst, onLog, nullptr);
  static const dialog_cbs dialogs{ nullptr, onLogin, nullptr, nullptr, onLoginCancel, nullptr };   // (the rest stays with libVLC's own answers)
  vlc.dialog_set_callbacks(inst, &dialogs, this);
  writeLog(2, "libVLC " + m_version + " started");
  System::mark("libVLC started");   // #131
  emit versionChanged();
  applyStereo();
  return true;
}

VlcPlayer::VlcPlayer(QObject *parent) : QObject(parent) {
  // after QML has set the properties (startArgs); on a worker thread (#131)
  QMetaObject::invokeMethod(this, [this]() { startAsync(); }, Qt::QueuedConnection);
  m_timer.setInterval(50);
  connect(&m_timer, &QTimer::timeout, this, &VlcPlayer::poll);
  m_timer.start();
}
static libvlc_media_player_t *MP(void *p) { return static_cast<libvlc_media_player_t *>(p); }
static std::atomic<int> g_stopping{ 0 };
bool VlcPlayer::stopsPending() { return g_stopping > 0 || g_starting > 0; }   // (#131: or libVLC still starting)
void VlcPlayer::release(void *mp, int waitMs) {
  auto done = std::make_shared<std::promise<void>>();
  auto fut = done->get_future();
  g_stopping++;
  std::thread([mp, done]() { vlc.mp_stop(MP(mp)); vlc.mp_release(MP(mp)); g_stopping--; done->set_value(); }).detach();
  fut.wait_for(std::chrono::milliseconds(waitMs));   // usually at once; a stalled stream finishes on its own later
}
VlcPlayer::~VlcPlayer() { stop(); }


// ---- #66 (v2.x's Classic engine): files VLC cannot decode go through FFmpeg, converted on the fly to H.264/AAC
// in fragmented MP4, which libVLC reads from FFmpeg's output. The process lives on libVLC's input thread (opened,
// read and closed there by libVLC's callbacks). Seeking starts FFmpeg again at that moment.
namespace {
QString ffmpegPath() {
  if (qEnvironmentVariableIsSet("VLCR_FFMPEG")) return qEnvironmentVariable("VLCR_FFMPEG");
#ifdef Q_OS_WIN
  const QString own = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
#elif defined(Q_OS_ANDROID)
  const QString own = QCoreApplication::applicationDirPath() + "/libffmpeg.so";   // (lib/<abi>/ of the APK: unpacked as a program)
#else
  const QString own = QCoreApplication::applicationDirPath() + "/ffmpeg";
#endif
  return QFileInfo::exists(own) ? own : QStringLiteral("ffmpeg");
}
struct TcSource { QStringList args; QProcess *p = nullptr; };
int tcOpen(void *opaque, void **data, uint64_t *size) {
  auto *t = static_cast<TcSource *>(opaque);
  t->p = new QProcess;
  t->p->start(ffmpegPath(), t->args, QIODevice::ReadOnly);
  *data = t; *size = UINT64_MAX;   // a stream of unknown length
  return t->p->waitForStarted(5000) ? 0 : -1;
}
ptrdiff_t tcRead(void *data, unsigned char *buf, size_t len) {
  auto *t = static_cast<TcSource *>(data);
  while (t->p->bytesAvailable() == 0) {
    if (t->p->state() == QProcess::NotRunning) return 0;   // the end
    t->p->waitForReadyRead(200);
  }
  return ptrdiff_t(t->p->read(reinterpret_cast<char *>(buf), qint64(len)));
}
void tcClose(void *data) {
  auto *t = static_cast<TcSource *>(data);
  if (t->p) { t->p->kill(); t->p->waitForFinished(2000); delete t->p; }
  delete t;
}
}

// #114: Ogg files (Vorbis, Opus, FLAC, Theora) are played from a copy in Matroska (made with FFmpeg without re-encoding,
// in a moment, while the file itself plays): libVLC 3's Ogg reader seeks seconds away from the place asked for.
// The copy is used from the next seek on, and for the whole song next time. Without FFmpeg the file itself plays.
static bool isOgg(const QString &src) {
  static const QStringList ext = { "ogg", "oga", "ogv", "opus", "ogx", "spx" };
  return ext.contains(QFileInfo(src).suffix().toLower());
}
QString VlcPlayer::oggCopy(const QString &src) {
  const QFileInfo fi(src);
  const QByteArray key = (fi.absoluteFilePath() + "|" + QString::number(fi.size()) + "|" + QString::number(fi.lastModified().toMSecsSinceEpoch())).toUtf8();
  return qEnvironmentVariable("VLCR_USER_DATA", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + "/ogg/"
         + QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex()) + ".mkv";
}

void VlcPlayer::open(const QString &src, qint64 startMs, const QStringList &options) {
  System::mark("file opened");   // #142 (the first time only)
  if (m_starting) { m_pendingOpen = { { "src", src }, { "startMs", startMs }, { "options", options } }; m_pendingPause = false; return; }   // #131
  if (!load()) return;
  stop();
  resetBars();   // #137
  const bool url = QRegularExpression("^[a-z][a-z0-9+.-]*://", QRegularExpression::CaseInsensitiveOption).match(src).hasMatch();
  // ":vlcr-ffmpeg=<seconds>": play through FFmpeg (the length comes from the library: the stream does not know it)
  QStringList opts; double tcLen = -1;
  for (const QString &o : options) { if (o.startsWith(":vlcr-ffmpeg=")) tcLen = o.mid(13).toDouble(); else opts << o; }
  m_src = src; m_opts = options; m_tc = tcLen >= 0 && !url; m_tcOffset = m_tc ? startMs : 0; m_tcLength = qint64(tcLen * 1000);
  m_tcPlayed = 0; m_tcClock.invalidate();
  QString path = src;   // what libVLC opens
  m_ogg = false;
  if (!url && !m_tc && isOgg(src) && QFileInfo(src).isFile()) {
    const QString copy = oggCopy(src);
    if (QFileInfo(copy).size() > 0) path = copy;
    else { m_ogg = true; makeOggCopy(src); }
  }
  libvlc_media_t *m = nullptr;
  if (m_tc) {
    auto *t = new TcSource;
    t->args = { "-hide_banner", "-loglevel", "error", "-nostdin" };
    if (startMs > 0) t->args << "-ss" << QString::number(startMs / 1000.0, 'f', 3);
    t->args << "-i" << QDir::toNativeSeparators(src) << "-map" << "0:v:0?" << "-map" << "0:a:0?"
            << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << "20" << "-pix_fmt" << "yuv420p"
            << "-c:a" << "aac" << "-b:a" << "192k" << "-ac" << "2"
            << "-f" << "mp4" << "-movflags" << "frag_keyframe+empty_moov+default_base_moof" << "pipe:1";
    m = vlc.media_new_callbacks(inst, tcOpen, tcRead, nullptr, tcClose, t);
    if (!m) { delete t; return; }
  } else {
    m = url ? vlc.media_new_location(inst, src.toUtf8().constData())
            : vlc.media_new_path(inst, QDir::toNativeSeparators(path).toUtf8().constData());   // libVLC wants backslashes on Windows
    if (!m) return;
    if (startMs > 0) vlc.media_add_option(m, QString(":start-time=%1").arg(startMs / 1000.0, 0, 'f', 3).toUtf8().constData());
  }
  for (const QString &o : opts) vlc.media_add_option(m, o.toUtf8().constData());
  auto *mp = vlc.mp_new_from_media(m); vlc.media_release(m);
  g_failed = nullptr; m_logins = 0; m_loginRefused = false;
  vlc.event_attach(vlc.mp_event_manager(mp), 0x10A, onFailed, nullptr);   // libvlc_MediaPlayerEncounteredError (#177)
  m_delayLater = false; m_endSeen = 0;
  m_mp = mp; m_frames = 0; m_toWindow = 0; m_skipped = 0; m_state = 0; m_last = QVideoFrame();
  m_ideal = m_period = m_prevIdeal = 0; m_arrive = 0; m_target = 0; m_steady = 0;   // (#140: libVLC has stopped this file)
  { std::lock_guard<std::mutex> g(m_lock); m_due.clear(); m_fresh = false; m_fmtFit = QSize(); }
  m_handed = 0;
  m_sizedFor = QSize();
  m_spu = -1; m_spuDelay = 0; m_spuApplied = false; m_sar = 0; m_audioChosen = -2;
  m_heldUntil = audioDelayUs ? steadyNs() / 1'000'000 + qAbs(audioDelayUs) / 1000 + 2000 : 0;
  m_seenFrames = 0; m_seenAt = 0; m_countedAt = 0; m_longest = 0; m_movedAt = steadyNs() / 1'000'000; m_movedTime = -1; m_testFrozen = false;
  m_hwAt = g_hwUsed.load(); m_diedAt = g_decoderDied.load(); m_oneThread = opts.contains(ONE_THREAD);
  m_url = url;
  static const QRegularExpression hls("\\.(m3u8|mpd)([?#]|$)", QRegularExpression::CaseInsensitiveOption);
  m_hls = url && src.contains(hls); m_liveStart = 0;
  if (m_stalled) { m_stalled = false; emit stalledChanged(); }
  m_slave = !opts.filter(QRegularExpression("^:input-slave=https?:")).isEmpty(); m_stillT = -1;
  if (m_projection) { m_projection = 0; emit projectionChanged(); }
  if (!m_error.isEmpty()) { m_error.clear(); emit errorChanged(); }
  vlc.video_set_callbacks(mp, onLock, onUnlock, onDisplay, this);
  vlc.video_set_format_callbacks(mp, onFormat, onCleanup);
  applyBoost();
  vlc.audio_set_volume(mp, m_volume);
  vlc.mp_set_equalizer(mp, eq);                    // NULL is "off"
  applyFx(mp);
  if (coreOk()) { vlc_value_t f{}; f.b_bool = m_fastSeek; setVar(mp, "input-fast-seek", VAR_BOOL, f); }   // the input inherits it
  const bool dvd = src.startsWith("dvd:", Qt::CaseInsensitive);
  if (dvd != m_dvd) m_dvd = dvd;
  if (m_title != -1) { m_title = -1; emit titleChanged(); }
  if (m_recording) { m_recording = false; emit recordingChanged(); }
  vlc.mp_play(mp);
  if (audioDelayUs) vlc.audio_set_delay(mp, audioDelayUs);   // the input exists once play() returns
  vlc.audio_set_mute(mp, m_muted);
  if (m_rate != 1) vlc.mp_set_rate(mp, float(m_rate));
  m_loading = true; m_time = startMs; emit stateChanged(); emit timeChanged();
}
void VlcPlayer::play() {
  if (!m_mp) return;
  if (m_state == 6) { open(m_src, 0, m_opts); return; }   // ended: from the start (#118: not from where it was opened at)
  if (m_delayLater && m_state == 4) { const QStringList o = m_delayOpts; reopen(o); m_pauseWhenPlaying = false; return; }
  vlc.mp_set_pause(MP(m_mp), 0);
}
void VlcPlayer::pause() {
  if (m_mp) vlc.mp_set_pause(MP(m_mp), 1);
  else if (!m_pendingOpen.isEmpty()) m_pendingPause = true;   // (libVLC still starts: paused once the file plays)
}
void VlcPlayer::reopen(const QStringList &options) {
  if (!m_mp || m_src.isEmpty()) return;
  const bool paused = !m_playing && m_state != 6;
  const int audio = m_audioChosen, spu = m_spu; const qint64 delay = m_spuDelay;
  open(m_src, m_state == 6 || (m_url && m_length <= 0) ? 0 : qMax<qint64>(0, time() - m_liveStart), options);   // (live: on from now; #167: its time starts again at what the channel has now)
  m_pauseWhenPlaying = paused; m_audioChosen = audio; m_spu = spu; m_spuDelay = delay;   // (the chosen tracks too, once it plays: see poll)
}
// #154: an HDR video's frames use the BT.2020 matrix; the PQ / HLG curve and the tone mapping are done in Vela's
// video shader (videofx.frag), which Qt does not do for 8-bit frames
static void applyHdr(QVideoFrameFormat &f, const QString &hdr) {
  if (hdr == "pq" || hdr == "hlg") {
    f.setColorSpace(QVideoFrameFormat::ColorSpace_BT2020);
    f.setColorTransfer(QVideoFrameFormat::ColorTransfer_Unknown);   // (Qt does not map 8-bit frames: Vela's shader does, videofx.frag)
  } else {
    f.setColorSpace(f.frameHeight() > 576 ? QVideoFrameFormat::ColorSpace_BT709 : QVideoFrameFormat::ColorSpace_BT601);
    f.setColorTransfer(QVideoFrameFormat::ColorTransfer_Unknown);
  }
}
void VlcPlayer::setHdr(const QString &h) {
  if (h == m_hdr) return;
  { std::lock_guard<std::mutex> g(m_lock); m_hdr = h; if (m_format.isValid()) applyHdr(m_format, h); }
  emit hdrChanged();
}
void VlcPlayer::setKnownLength(double seconds) {
  if (!m_tc || m_tcLength > 0 || seconds <= 0) return;
  m_tcLength = qint64(seconds * 1000);
  for (QString &o : m_opts) if (o.startsWith(":vlcr-ffmpeg=")) o = ":vlcr-ffmpeg=" + QString::number(seconds);   // (a seek opens it again)
}
void VlcPlayer::seek(qint64 ms) {
  if (!m_mp) return;
  m_lastBarSample = -1;   // (#137: the next frame is a new moment)
  if (m_tc) {   // through FFmpeg: start it again there (paused stays paused)
    const bool paused = !m_playing;
    open(m_src, qMax<qint64>(0, m_tcLength > 0 ? qMin(ms, m_tcLength - 300) : ms), m_opts);
    m_pauseWhenPlaying = paused;
    return;
  }
  if (m_liveStart > 0 && m_length > 0) {   // #167: not to what the channel has thrown away, nor to what it doesn't have yet
    const qint64 edge = qMin<qint64>(10000, m_length / 4);
    ms = qBound(m_liveStart + qMin<qint64>(4000, m_length / 4), ms, m_liveStart + m_length - edge);
  } else ms = qMax<qint64>(0, m_length > 0 ? qMin(ms, m_length - 300) : ms);
  if (m_ogg && QFileInfo(oggCopy(m_src)).size() > 0) {   // #114: its exact copy is ready: on from there
    const bool paused = !m_playing && m_state != 6;
    open(m_src, ms, m_opts);
    m_pauseWhenPlaying = paused;
    return;
  }
  if (m_state == 6) { open(m_src, ms, m_opts); return; }   // ended: open it again there (#118: a restart kept its start time)
  vlc.mp_set_time(MP(m_mp), ms);
  m_time = ms; emit timeChanged();
}
void VlcPlayer::setVolume(int v) { v = qBound(0, v, 200); if (v == m_volume) return; m_volume = v; if (m_mp) vlc.audio_set_volume(MP(m_mp), m_volume); emit volumeChanged(); }
void VlcPlayer::setBoost(qreal b) { b = qBound(1.0, b, 2.0); if (qFuzzyCompare(b, m_boost)) return; m_boost = b; if (b == 1) applyBoost(); emit boostChanged(); }   // (more: from the next file on, without a gap in the sound; until then the volume works as it did)
void VlcPlayer::applyBoost() const {   // (on the player for its audio output, and on the one that plays, which then starts again: a short gap)
#ifdef Q_OS_WIN
  if (!m_mp || !coreOk()) return;
  vlc_value_t v{}; v.f_float = float(m_boost);
  setVar(m_mp, "vela-boost", VAR_FLOAT, v);
  if (void *a = holdChild("audio output")) { setVar(a, "vela-boost", VAR_FLOAT, v); core.obj_release(a); }
#endif
}
void VlcPlayer::setMuted(bool m) { if (m == m_muted) return; m_muted = m; if (m_mp) vlc.audio_set_mute(MP(m_mp), m); emit volumeChanged(); }
void VlcPlayer::setRate(double r) { r = qBound(0.25, r, 4.0); if (qFuzzyCompare(r, m_rate)) return; m_rate = r; if (m_mp) vlc.mp_set_rate(MP(m_mp), float(r)); emit rateChanged(); }
void VlcPlayer::nextFrame() { if (m_mp) vlc.mp_next_frame(MP(m_mp)); }
QVariantList VlcPlayer::audioTracks() const {
  QVariantList out;
  if (!m_mp) return out;
  QHash<int, QString> langs;   // #144
  if (libvlc_media_t *m = vlc.mp_get_media(MP(m_mp))) {
    media_track **all = nullptr; const unsigned n = vlc.media_tracks_get(m, &all);
    for (unsigned i = 0; i < n; ++i) if (all[i]->type == 0 && all[i]->language) langs[all[i]->id] = QString::fromUtf8(all[i]->language);
    if (n) vlc.media_tracks_release(all, n);
    vlc.media_release(m);
  }
  track_desc *list = vlc.audio_get_track_description(MP(m_mp));
  for (track_desc *t = list; t; t = t->next) out << QVariantMap{ { "id", t->id }, { "name", QString::fromUtf8(t->name ? t->name : "") }, { "lang", langs.value(t->id) } };
  if (list) vlc.track_description_list_release(list);
  return out;
}
int VlcPlayer::audioTrack() const { return m_mp ? vlc.audio_get_track(MP(m_mp)) : -1; }
void VlcPlayer::setAudioTrack(int id) { m_audioChosen = id; if (m_mp) vlc.audio_set_track(MP(m_mp), id); }
QVariantList VlcPlayer::spuTracks() const {
  QVariantList out;
  if (!m_mp) return out;
  track_desc *list = vlc.video_get_spu_description(MP(m_mp));
  for (track_desc *t = list; t; t = t->next) if (t->id >= 0) out << QVariantMap{ { "id", t->id }, { "name", QString::fromUtf8(t->name ? t->name : "") } };
  if (list) vlc.track_description_list_release(list);
  return out;
}
void VlcPlayer::setSpu(int id) { m_spu = id; if (m_mp && m_spuApplied) { vlc.video_set_spu(MP(m_mp), id); vlc.video_set_spu_delay(MP(m_mp), m_spuDelay); } }
void VlcPlayer::setSpuDelay(double s) { const qint64 us = qRound64(s * 1e6); if (us == m_spuDelay) return; m_spuDelay = us; if (m_mp && m_spuApplied && m_spu >= 0) vlc.video_set_spu_delay(MP(m_mp), us); }
bool VlcPlayer::snapshot(const QString &file) const {
  if (!m_last.isValid()) return false;
  QImage img = QVideoFrame(m_last).toImage();
  const QRect vp = m_last.surfaceFormat().viewport();
  if (vp.isValid() && vp != img.rect()) img = img.copy(vp);
  return !img.isNull() && img.save(file);
}
void VlcPlayer::makeOggCopy(const QString &src) {
  if (!m_oggJob.isEmpty()) return;   // one at a time (the next song's copy is made when it is opened again or sought in)
  const QString copy = oggCopy(src), part = copy + ".part";
  QDir().mkpath(QFileInfo(copy).absolutePath());
  { // keep the cache small: the 200 newest copies
    QDir d(QFileInfo(copy).absolutePath());
    const QFileInfoList all = d.entryInfoList({ "*.mkv" }, QDir::Files, QDir::Time);
    for (int i = 200; i < all.size(); i++) QFile::remove(all[i].absoluteFilePath());
  }
  m_oggJob = src;
  auto *p = new QProcess(this);
  connect(p, &QProcess::finished, this, [this, p, copy, part](int code, QProcess::ExitStatus st) {
    if (st == QProcess::NormalExit && code == 0 && QFileInfo(part).size() > 0) { QFile::remove(copy); QFile::rename(part, copy); }
    else QFile::remove(part);
    m_oggJob.clear(); p->deleteLater();
  });
  connect(p, &QProcess::errorOccurred, this, [this, p, part](QProcess::ProcessError e) {
    if (e != QProcess::FailedToStart) return;
    QFile::remove(part); m_oggJob.clear(); p->deleteLater();
  });
  // the sound (and a real video, not the cover picture) with its tags; the cover stays in the library
  p->start(ffmpegPath(), { "-hide_banner", "-loglevel", "error", "-nostdin", "-y", "-i", QDir::toNativeSeparators(src),
                           "-map", "0:a", "-map", "0:V?", "-c", "copy", "-f", "matroska", QDir::toNativeSeparators(part) });
}

void VlcPlayer::stop() {
  m_pendingOpen.clear(); m_pendingPause = false;   // (a file that waits for libVLC: no longer wanted)
  if (!m_mp) return;
  if (m_recording) record(false);
  void *mp = m_mp; m_mp = nullptr;
  release(mp, 1500);
  m_playing = m_loading = false; m_state = 0; m_time = m_length = 0; m_last = QVideoFrame();
  if (m_videoSize.isValid()) { m_videoSize = m_frameSize = QSize(); emit videoSizeChanged(); }
  emit stateChanged(); emit timeChanged(); emit lengthChanged();
}

// #167: the size of the video track these frames belong to: the decoder's size is a few rows and columns bigger. A stream
// with several qualities has a track for each it has played, and libVLC's own "the video's size" is the first one's
static QSize trackOf(libvlc_media_player_t *mp, const QSize &frame) {
  libvlc_media_t *m = vlc.mp_get_media(mp); if (!m) return {};
  media_track **t = nullptr; const unsigned n = vlc.media_tracks_get(m, &t);
  QSize best; int off = 0;
  for (unsigned i = 0; i < n; i++) if (t[i]->type == 1 && t[i]->detail) {   // libvlc_track_video
    const auto *v = static_cast<video_track *>(t[i]->detail);
    const int dw = frame.width() - int(v->width), dh = frame.height() - int(v->height);
    if (!v->width || !v->height || dw < 0 || dh < 0 || dw >= 64 || dh >= 64) continue;
    if (!best.isValid() || dw + dh < off) { best = QSize(int(v->width), int(v->height)); off = dw + dh; }
  }
  if (t) vlc.media_tracks_release(t, n);
  vlc.media_release(m);   // get_media added a reference
  return best;
}

// #171: a decoder on the graphics card can stop for good (no room for a picture, its driver was restarted, the card went to
// sleep …): the sound goes on and the picture stands still, also after a seek. libVLC goes on showing the last picture, 12
// times a second, so its calls say nothing: what counts is how many pictures it decoded. When the decoder said it gave up,
// and no new picture came in 1.5 s, or when none came for 8 s in a video that gave them all the time: pictureStopped
// (Playback opens it again there). And, for a stream: whether it waits for data (stalled: the spinner).
// A decoder on the graphics card that gave up is opened again at once: libVLC can't start only the decoder again, as what
// takes its pictures goes on with the graphics card's old device (each picture then fails, "Failed to map source surface").
void VlcPlayer::checkPicture() {
  const qint64 now = steadyNs() / 1'000'000;
  if (now - m_countedAt < 200) return;
  m_countedAt = now;
  int n = 0; bool video = false;
  if (libvlc_media_t *md = vlc.mp_get_media(MP(m_mp))) {
    media_stats s{}; if (vlc.media_get_stats(md, &s)) n = s.decoded_video;
    vlc.media_release(md);
  }
  if (m_testFrozen) n = m_seenFrames;
  video = n > 0 || m_frames.load() > 0;
  const int died = g_decoderDied.load();
  const bool hw = g_hwUsed.load() != m_hwAt;
  if (hw && m_state == 3 && n >= 48 && died != m_diedAt) {
    m_diedAt = m_died = died; m_seenAt = now; m_seenTime = m_time;
    emit pictureStopped(true);
    return;
  }
  // one thread is for the graphics card (Engine.options): when the processor turns out to decode this video after all, a
  // large one is opened again with all its threads, right after its start
  if (m_oneThread && !hw && m_state == 3 && n >= 6) {
    m_oneThread = false;
    if (qint64(m_videoSize.width()) * m_videoSize.height() > 1000 * 600) {
      QStringList o = m_opts; o.removeAll(ONE_THREAD);
      note("the graphics card can't decode this video: opened again with all the processor's threads");
      reopen(o);
      return;
    }
  }
  if (m_state != 3 || !m_seenAt || m_time < m_seenTime || now < m_heldUntil) { m_seenFrames = n; m_seenAt = now; m_seenTime = m_time; m_died = died; }
  else if (n != m_seenFrames) {
    if (n > 48) m_longest = qMax(m_longest, now - m_seenAt);
    m_seenFrames = n; m_seenAt = now; m_seenTime = m_time; m_died = died;
  }
  if (m_time != m_movedTime) { m_movedTime = m_time; m_movedAt = now; }
  const qint64 still = now - m_seenAt, went = m_time - m_seenTime;
  // waiting for data: no picture, and the time stands still too, or no picture for longer (not in the last seconds: all is read)
  const bool end = m_length > 0 && m_time > m_length - 3000;
  const bool wait = m_url && m_state == 3 && !end && ((now - m_movedAt > 700 && (!video || still > 700)) || (video && still > 1500 && m_longest < 1000));
  if (wait != m_stalled) { m_stalled = wait; emit stalledChanged(); }
  if (m_state != 3 || n < 48) return;
  if (!(died != m_died && still >= 1500 && went > 700) && !(still >= 8000 && went > 6000 && n > 200 && m_longest < 1000)) return;
  m_seenAt = now; m_seenTime = m_time; m_died = died;
  emit pictureStopped(false);
}

void VlcPlayer::testFreeze(bool said) { m_testFrozen = true; if (said) g_decoderDied++; }

// #177: a damaged file (or one another program holds) often gives no error at all, only "ended": no picture, no sound,
// no length. Even a sound of 0.05 s has those
bool VlcPlayer::nothingPlayed() const {
  if (m_frames > 0) return false;
  media_stats q{};
  if (libvlc_media_t *m = vlc.mp_get_media(MP(m_mp))) { vlc.media_get_stats(m, &q); vlc.media_release(m); }
  static const int testLate = qEnvironmentVariableIntValue("VLCR_TEST_LATE_COUNTS");   // (testing: libVLC has not counted yet, for this many ms after the end)
  if (testLate && (!m_endSeen || steadyNs() / 1'000'000 - m_endSeen < testLate)) q = {};
  if (q.played_abuffers > 0) return false;
  const qint64 len = qMax<qint64>(m_length, vlc.mp_get_length(MP(m_mp)));   // (over within one poll: m_length is not filled in yet)
  return (len <= 0 && m_time <= 0) || q.decoded_video + q.decoded_audio == 0;
}
void VlcPlayer::poll() {
  if (!m_mp) return;
  auto *mp = MP(m_mp);
  // #72: what the signals below start can open the next file (at the end: the next episode) and release this player;
  // after each of them, stop when the player is no longer the one this pass began with
  const auto gone = [&] { return MP(m_mp) != mp; };
  int st = vlc.mp_get_state(mp);
  static const bool testBlink = qEnvironmentVariableIsSet("VLCR_TEST_BLINK");   // (testing: this pass falls in the 0.2 ms in which libVLC says "playing" for a file it can't read)
  if (testBlink && st == 6 && m_state < 3) st = 3;
  // (#177; an error at the very end of a film that played: it has ended)
  if (st == 6 && g_failed == mp && !(m_length > 0 && m_time > m_length * 0.95)) st = 7;
  // (libVLC counts what it decoded only after it says "ended" and has closed the decoders, so that a very short sound on a
  // computer without a sound device looked like a file that can't be played: with a length known, up to a second for that)
  if (st == 6 && m_state != 6 && m_state != 7 && nothingPlayed()) {
    const qint64 now = steadyNs() / 1'000'000; if (!m_endSeen) m_endSeen = now;
    if (now - m_endSeen < (vlc.mp_get_length(mp) > 0 ? 1000 : 50)) return;
    st = 7;
  }
  if (st == 6 && m_state == 7) st = 7;
  qint64 t = vlc.mp_get_time(mp), l = vlc.mp_get_length(mp);
  if (m_tc) {
    // libVLC gives no time for FFmpeg's stream (fragmented MP4 from a pipe): our own clock while it plays
    if (st == 3) { if (m_tcClock.isValid()) m_tcPlayed += qint64(m_tcClock.restart() * m_rate); else m_tcClock.start(); }
    else m_tcClock.invalidate();
    t = m_tcOffset + m_tcPlayed;
    l = m_tcLength > 0 ? m_tcLength : -1;
    if (l > 0 && t > l) t = l;
  }
  // #163: with the sound in a stream of its own (YouTube), libVLC's time stands still once it has read the last of the
  // picture's stream, up to 17 seconds before the end, while the video plays on: the clock goes on by itself then
  if (m_slave) {
    const qint64 now = steadyNs() / 1'000'000; const int n = m_frames.load();
    if (st != 3 || t != m_stillT) { m_stillT = t; m_stillAt = now; m_stillFrames = n; }
    else if (now - m_stillAt > 1500 && n - m_stillFrames > 10) { t += qint64((now - m_stillAt) * m_rate); if (l > 0) t = qMin(t, l); t = qMax(t, m_time); }
  }
  if (m_pauseWhenPlaying && st == 3) { m_pauseWhenPlaying = false; vlc.mp_set_pause(mp, 1); }
  const bool p = st == 3, ld = st == 1 || st == 2;
  if (t >= 0 && t != m_time && st != 6) { m_time = t; emit timeChanged(); if (gone()) return; }
  if (m_url && !m_tc && !m_slave && st == 3 && l > 0 && t > 0) {
    if (t > l + 1500) m_hls = true;   // (past its own end: only a live stream does that)
    if (const double pos = m_hls ? vlc.mp_get_position(mp) : 0; pos > 0) {
      qint64 from = t - qint64(pos * l); if (from < 1500) from = 0;
      if (qAbs(from - m_liveStart) > 1000) { m_liveStart = from; emit lengthChanged(); if (gone()) return; }
    }
  }
  if (l != m_length) { m_length = l; emit lengthChanged(); if (gone()) return; }
  if (p != m_playing || ld != m_loading) { m_playing = p; m_loading = ld; emit stateChanged(); if (gone()) return; }
  // once playing, libVLC's own subtitle choice is replaced by ours (off, or the image subtitle that was chosen)
  if (st == 3 && !m_spuApplied) { m_spuApplied = true; if (m_audioChosen != -2) vlc.audio_set_track(mp, m_audioChosen); if (!m_keepSpu) { vlc.video_set_spu(mp, m_spu); vlc.video_set_spu_delay(mp, m_spuDelay); } }
  if (m_dvd) { const int t = vlc.get_title(mp); if (t != m_title) { m_title = t; emit titleChanged(); if (gone()) return; } }
  if (st != m_state) {
    m_state = st;
    if (st == 6) { m_time = m_length; emit timeChanged(); if (gone()) return; emit ended(); if (gone()) return; }
    if (st == 7) { m_error = m_loginRefused ? tr("This server needs a username and password") : tr("Cannot play this file"); emit errorChanged(); if (gone()) return; emit failed(); if (gone()) return; }
  }
  checkPicture(); if (gone()) return;
  // the picture's visible size (decoders add padding rows): the frames show only that part
  unsigned vw = 0, vh = 0;
  if (vlc.video_get_size(mp, 0, &vw, &vh) == 0 && vw && vh) {
    // #167: a stream that went to another quality: the size of the frames that come now (cut to the first quality's
    // size, only the top left corner of the picture showed)
    // (worked out where libVLC asks for the frames' format: no libVLC calls here, the decoder needs the same locks)
    QSize frame; { std::lock_guard<std::mutex> g(m_lock); if (m_fresh) frame = m_fmtFit; }
    if (frame.isValid()) {
      if (frame != m_sizedFor) { m_sizedFor = frame; m_sar = 0; }
      if (std::abs(frame.width() - int(vw)) > 1 || std::abs(frame.height() - int(vh)) > 1) { vw = unsigned(frame.width()); vh = unsigned(frame.height()); }
    }
    // DVD and broadcast video have non-square pixels (720×576 shown as 4:3 or 16:9): read the track's pixel aspect
    if (m_sar == 0) {
      m_sar = 1;
      if (libvlc_media_t *m = vlc.mp_get_media(mp)) {
        media_track **t = nullptr; const unsigned n = vlc.media_tracks_get(m, &t);
        bool first = true;
        for (unsigned i = 0; i < n; i++) if (t[i]->type == 1 && t[i]->detail) {   // libvlc_track_video
          const auto *v = static_cast<video_track *>(t[i]->detail);
          if (first) {   // #78: a 360° video (libvlc_video_projection_equirectangular) and the view it starts at
            first = false;
            const int p = v->projection == 1 ? 1 : 0;
            m_pose = { double(v->yaw), double(v->pitch), double(v->fov) };
            if (p != m_projection) { m_projection = p; emit projectionChanged(); if (gone()) { vlc.media_tracks_release(t, n); vlc.media_release(m); return; } }
          }
          if (v->sar_num && v->sar_den && v->width == vw) { m_sar = double(v->sar_num) / v->sar_den; break; }
        }
        if (t) vlc.media_tracks_release(t, n);
        vlc.media_release(m);   // get_media added a reference
      }
    }
    const QSize shown(qRound(vw * m_sar), int(vh));
    if (m_videoSize != shown || m_frameSize != QSize(int(vw), int(vh))) { m_videoSize = shown; m_frameSize = QSize(int(vw), int(vh)); emit videoSizeChanged(); if (gone()) return; }
    std::lock_guard<std::mutex> g(m_lock);
    if (m_format.isValid() && m_format.viewport().size() != QSize(int(vw), int(vh))) m_format.setViewport(QRect(0, 0, int(vw), int(vh)));
  }
}
// ---- audio effects ----
// the media player's child object of this type ("audio output", "video output", "input"), held; NULL if none yet
void *VlcPlayer::holdChild(const char *want) const {
  if (!m_mp || !coreOk()) return nullptr;
  vlc_list_t *l = core.list_children(m_mp); void *a = nullptr;
  if (!l) return nullptr;
  for (int i = 0; i < l->i_count; i++) {
    void *o = l->p_values[i].p_address;
    const char *type = *(const char **)o;                          // vlc_object_t starts with its type name
    if (!a && type && !strcmp(type, want)) { core.obj_hold(o); a = o; }
    core.obj_release(o);
  }
  core.free_(l->p_values); core.free_(l);
  return a;
}
// the filter list and the filters' settings on o (the media player before playback, or its audio output while
// playing, which then rebuilds its filters right away)
void VlcPlayer::applyFx(void *o) const {
  if (!o || !coreOk()) return;
  for (const auto &p : fxParams) {
    vlc_value_t v{};
    if (p.second.first == VAR_FLOAT) v.f_float = float(p.second.second);
    else if (p.second.first == VAR_BOOL) v.b_bool = p.second.second != 0;
    else v.i_int = int64_t(p.second.second);
    setVar(o, p.first.constData(), p.second.first, v);
  }
  QByteArray f = QByteArray(eq ? "equalizer" : "") + (eq && !fxFilters.isEmpty() ? ":" : "") + fxFilters;
  vlc_value_t v{}; v.psz_string = f.data(); setVar(o, "audio-filter", VAR_STRING, v);
}
void VlcPlayer::setEqualizer(const QVariant &bands) {
  if (!load()) return;
  const QVariantList b = bands.toList();
  if (b.isEmpty()) { if (eq) { vlc.eq_release(eq); eq = nullptr; } }
  else {
    if (!eq) eq = vlc.eq_new();
    for (int i = 0; i < 11 && i < b.size(); i++) { const float d = b[i].toFloat(); if (i == 0) vlc.eq_set_preamp(eq, d); else vlc.eq_set_amp(eq, d, unsigned(i - 1)); }
  }
  if (m_mp) {   // set_equalizer resets the filter list
    vlc.mp_set_equalizer(MP(m_mp), eq); applyFx(m_mp);
    if (void *a = holdChild("audio output")) { applyFx(a); core.obj_release(a); }
  }
}
bool VlcPlayer::setAudioFx(const QString &filters, const QVariantList &params) {
  if (!load()) return false;
  fxFilters = filters.toUtf8(); fxParams.clear();
  for (const QVariant &p : params) {
    const QVariantList x = p.toList(); if (x.size() < 3) continue;
    const QString t = x[1].toString();
    fxParams << qMakePair(x[0].toString().toUtf8(), qMakePair(t == "f" ? int(VAR_FLOAT) : t == "b" ? int(VAR_BOOL) : int(VAR_INTEGER), x[2].toDouble()));
  }
  if (m_mp) { applyFx(m_mp); if (void *a = holdChild("audio output")) { applyFx(a); core.obj_release(a); } }
  return coreOk();
}
// The stereo mode: VLC resets it to the audio output's first value (inherited from the libVLC instance) whenever a
// decoder starts, so it is set on the instance for the next files and on the running output to switch now
void VlcPlayer::applyStereo() const {
  if (!inst || !coreOk()) return;
  vlc_value_t m{}; m.i_int = stereoMode;
  setVar(*(void **)inst, "stereo-mode", VAR_INTEGER, m);           // libvlc_instance_t starts with its libvlc_int_t
  if (void *a = holdChild("audio output")) { setVar(a, "stereo-mode", VAR_INTEGER, m); core.obj_release(a); }
}
void VlcPlayer::setStereo(bool downmix) { stereoMode = downmix ? 1 : 0; applyStereo(); }
double VlcPlayer::audioDelayNow() const { return double(audioDelayUs) / 1000; }
void VlcPlayer::setAudioDelay(double ms) {
  const int64_t us = int64_t(ms * 1000); if (us == audioDelayUs) return;
  // #181: the picture stands still while it waits for sound that comes seconds earlier: that is no decoder that stopped
  if (m_mp) m_heldUntil = qMax(m_heldUntil, steadyNs() / 1'000'000 + qAbs(us - audioDelayUs) / 1000 + 2000);
  audioDelayUs = us;
  if (m_mp) vlc.audio_set_delay(MP(m_mp), audioDelayUs);
}
// #181: after a change of seconds libVLC lets the picture or the sound wait that long (on a slow computer much longer), and
// gives a time that is as far off meanwhile. Opened again where it was, with the delay from the start, it is right at once
void VlcPlayer::changeAudioDelay(double ms, const QStringList &options) {
  const int64_t us = int64_t(ms * 1000);
  if (qAbs(us - audioDelayUs) <= 1'000'000 || !m_mp || (m_state != 3 && m_state != 4) || m_length <= 0 || m_frames.load() == 0 || m_keepSpu) return setAudioDelay(ms);
  audioDelayUs = us;
  if (m_state == 4) { m_delayLater = true; m_delayOpts = options; return; }   // (paused: the picture stays, and on play it starts again)
  reopen(options);
}

// ---- DVD menus ----
QString VlcPlayer::logFile() const { std::lock_guard<std::mutex> g(logLock); return logPath; }
void VlcPlayer::setLogFile(const QString &f) { { std::lock_guard<std::mutex> g(logLock); logPath = f; logEverything = m_logAll; } emit logChanged(); }
void VlcPlayer::setLogAll(bool a) { m_logAll = a; { std::lock_guard<std::mutex> g(logLock); logEverything = a; } emit logChanged(); }
void VlcPlayer::navigate(int mode) { if (m_mp) vlc.navigate(MP(m_mp), unsigned(mode)); }
// the disc's menu, like VLC's Menu button (the title menu, else the root menu)
bool VlcPlayer::dvdMenu() {
  void *in = core.var_Trigger ? holdChild("input") : nullptr; if (!in) return false;
  const int r = core.var_Trigger(in, "menu-title"); core.obj_release(in);
  return r == 0;
}
QVariantList VlcPlayer::titles() const {
  QVariantList out;
  if (!m_mp) return out;
  title_desc **t = nullptr; const int n = vlc.get_titles(MP(m_mp), &t);
  for (int i = 0; i < n; i++)
    out << QVariantMap{ { "duration", double(t[i]->duration) }, { "name", QString::fromUtf8(t[i]->name ? t[i]->name : "") }, { "menu", bool(t[i]->flags & 1) }, { "interactive", bool(t[i]->flags & 2) } };
  if (n > 0) vlc.titles_release(t, unsigned(n));
  return out;
}
void VlcPlayer::setTitle(int i) { if (m_mp) vlc.set_title(MP(m_mp), i); }
// libVLC takes these from its own video window; here our window is it, so they are set the same way (on every video
// output: VLC can keep a spare one)
int VlcPlayer::dvdMouse(int x, int y, bool click) {
  if (!m_mp || !coreOk()) return 0;
  vlc_value_t c{}; c.c.x = x; c.c.y = y;
  vlc_list_t *l = core.list_children(m_mp); int n = 0;
  if (!l) return 0;
  for (int i = 0; i < l->i_count; i++) {
    void *o = l->p_values[i].p_address; const char *type = *(const char **)o;
    if (type && !strcmp(type, "video output")) { core.var_SetChecked(o, "mouse-moved", VAR_COORDS, c); if (click) core.var_SetChecked(o, "mouse-clicked", VAR_COORDS, c); n++; }
    core.obj_release(o);
  }
  core.free_(l->p_values); core.free_(l);
  return n;
}
// ---- recording ----
bool VlcPlayer::record(bool on, const QString &folder) {
  if (!m_mp || !coreOk()) return false;
  QByteArray dir = QDir::toNativeSeparators(folder).toUtf8();
  if (on && !dir.isEmpty()) { vlc_value_t d{}; d.psz_string = dir.data(); setVar(m_mp, "input-record-path", VAR_STRING, d); }
  void *in = holdChild("input"); if (!in) return false;
  vlc_value_t b{}; b.b_bool = on;
  const int r = core.var_SetChecked(in, "record", VAR_BOOL, b); core.obj_release(in);
  if (r == 0 && m_recording != on) { m_recording = on; emit recordingChanged(); }
  return r == 0;
}

// testing (#145): VLCR_FRAMESTATS=<file>: for each frame shown, how much of it is flat mid-gray (Y, U and V near 128:
// what FFmpeg puts where a reference frame is missing), with the time, so frames right after a seek can be checked
static void frameStats(const QVideoFrame &in) {
  static const QString path = qEnvironmentVariable("VLCR_FRAMESTATS");
  if (path.isEmpty()) return;
  static QElapsedTimer clock; if (!clock.isValid()) clock.start();
  QVideoFrame fr(in);
  if (fr.pixelFormat() != QVideoFrameFormat::Format_YUV420P || !fr.map(QVideoFrame::ReadOnly)) return;   // (8-bit, three planes only)
  const int w = fr.width(), h = fr.height();
  const uchar *Y = fr.bits(0), *U = fr.bits(1), *V = fr.bits(2);
  const int ys = fr.bytesPerLine(0), us = fr.bytesPerLine(1), vs = fr.bytesPerLine(2);
  qint64 n = 0, gray = 0;
  for (int y = 0; y < h; y += 4)
    for (int x = 0; x < w; x += 4) {
      const int yy = Y[y * ys + x], uu = U[(y / 2) * us + x / 2], vv = V[(y / 2) * vs + x / 2];
      n++; if (qAbs(yy - 128) <= 3 && qAbs(uu - 128) <= 3 && qAbs(vv - 128) <= 3) gray++;
    }
  fr.unmap();
  QFile f(path); if (f.open(QIODevice::Append | QIODevice::Text)) f.write(QString("%1 %2\n").arg(clock.elapsed()).arg(n ? double(gray) / n : 0, 0, 'f', 4).toUtf8());
}

// testing (#140): VLCR_PACING=<file>: when libVLC gave each frame, when it was handed over and which frame each
// finished window picture showed, to see how evenly frames land on the screen's refreshes. The window then makes a
// picture at every refresh, unless VLCR_PACING_IDLE is set too (then: only when something changed, as normally).
static std::atomic<int> g_paceSeq{0};
static QElapsedTimer g_paceClock;
static std::mutex g_paceLock;
static QByteArray g_pace;
static void paceNote(const char *what, int seq) {
  std::lock_guard<std::mutex> g(g_paceLock);
  g_pace += QByteArray(what) + ' ' + QByteArray::number(g_paceClock.nsecsElapsed() / 1000) + ' ' + QByteArray::number(seq) + '\n';
}
void pacingHook(QQuickWindow *w) {
  const QString path = qEnvironmentVariable("VLCR_PACING");
  if (path.isEmpty()) return;
  g_paceClock.start();
  VSync::setTrace([](qint64) { paceNote("vb", 0); });
  auto seen = std::make_shared<std::atomic<int>>(0);
  QObject::connect(w, &QQuickWindow::afterSynchronizing, w, [seen]() { seen->store(g_paceSeq.load()); }, Qt::DirectConnection);
  QObject::connect(w, &QQuickWindow::frameSwapped, w, [seen]() { paceNote("swap", seen->load()); }, Qt::DirectConnection);
  if (!qEnvironmentVariableIsSet("VLCR_PACING_IDLE"))
    QObject::connect(w, &QQuickWindow::frameSwapped, w, [w]() { w->update(); }, Qt::QueuedConnection);
  QObject::connect(qApp, &QCoreApplication::aboutToQuit, [path]() {
    QFile f(path); std::lock_guard<std::mutex> g(g_paceLock);
    if (f.open(QIODevice::WriteOnly)) f.write(g_pace);
  });
}

void VlcPlayer::show(const QVideoFrame &fr) {
  if (g_paceClock.isValid()) paceNote("show", ++g_paceSeq);
  System::mark("first frame");   // #142 (the first time only)
  m_last = fr;
  frameStats(fr);   // (testing)
  sampleBars(fr);   // #137
  if (m_sink) m_sink->setVideoFrame(fr);
  if (m_extra) m_extra->setVideoFrame(fr);
}

static QSize g_fmtIn, g_fmtLines;   // (testing: the size libVLC asked for, see onFormat)
static QByteArray g_chromaIn;      // (testing, #164: what the decoder gives)
// ---- #137: black bars inside the picture ----
// A row (or column) is a bar when nearly all of it is black (Y at most 32 on the video range 16…235). A frame that is
// black almost everywhere (a fade, a dark scene) tells nothing and is skipped. The bars are what frames from at least
// three moments, a second apart, agree on: the smallest bar on each side. Later frames can only make the bars smaller
// (a bright scene that reaches further), so a dark opening scene does not cut the picture for good.
namespace {
QRect contentOf(const QVideoFrame &in) {
  QVideoFrame fr(in);
  if (!fr.map(QVideoFrame::ReadOnly)) return {};
  const uchar *y = fr.bits(0); const int stride = fr.bytesPerLine(0), W = fr.width(), H = fr.height();
  const int px = fr.pixelFormat() == QVideoFrameFormat::Format_P010 ? 2 : 1, hi = px - 1;   // (#164 P010: 16 bits, the high byte last)
  auto dark = [&](int x0, int y0, int dx, int dy, int n) {
    int bright = 0, seen = 0;
    for (int i = 0; i < n; i += 2, seen++) if (y[(y0 + dy * i) * stride + (x0 + dx * i) * px + hi] > 32) bright++;
    return bright * 100 <= seen;                      // at most 1 % not black
  };
  int t = 0, b = H - 1, l = 0, r = W - 1;
  while (t < H / 2 && dark(0, t, 1, 0, W)) t++;
  while (b > H / 2 && dark(0, b, 1, 0, W)) b--;
  while (l < W / 2 && dark(l, t, 0, 1, b - t + 1)) l++;
  while (r > W / 2 && dark(r, t, 0, 1, b - t + 1)) r--;
  fr.unmap();
  // black nearly everywhere (a fade), or only a small part shows (a logo or a title on black): no answer. Real bars
  // always leave more than half (a 2.39:1 film in 16:9 keeps 74 % of the height, 4:3 in 16:9 75 % of the width)
  const QRect c(QPoint(l, t), QPoint(r, b));
  if (c.width() * 2 < W || c.height() * 2 < H) return {};
  return c;
}
}
void VlcPlayer::resetBars() {
  m_barSamples.clear(); m_lastBarSample = -1;
  if (!m_bars.isNull()) { m_bars = QRect(); emit autoCropChanged(); }
}
void VlcPlayer::setAutoCropOn(bool on) {
  if (on == m_cropOn) return;
  m_cropOn = on; resetBars(); emit autoCropChanged();
}
QVariantMap VlcPlayer::autoCrop() const {
  // The frames libVLC draws can be another size than the picture (640 × 386 for a 640 × 360 video): the bars are found
  // in the frame and given in the picture's pixels (frameSize), like Video → Crop. Bars of less than 1 % are noise or an
  // encoder's edge; even numbers, like the picture.
  const QSize f = m_barsFrame, p = m_frameSize.isValid() ? m_frameSize : m_barsFrame;
  if (m_bars.isNull() || !f.isValid() || !p.isValid()) return { { "t", 0 }, { "b", 0 }, { "l", 0 }, { "r", 0 } };
  auto side = [](int px, int of, int to) { if (px * 100 < of) return 0; return qRound(double(px) * to / of) & ~1; };
  return { { "t", side(m_bars.top(), f.height(), p.height()) }, { "b", side(f.height() - 1 - m_bars.bottom(), f.height(), p.height()) },
           { "l", side(m_bars.left(), f.width(), p.width()) }, { "r", side(f.width() - 1 - m_bars.right(), f.width(), p.width()) } };
}
// #171: what the statistics panel shows: libVLC's counts (decoded, shown and lost frames, damaged data, the input's rate)
// and Vela's (frames libVLC handed over, those that went to the window and those left out), the frames' format and size,
// and whether the screen's refreshes are known. The panel works out the rates from two of these a second apart.
QVariantMap VlcPlayer::stats() const {
  QVariantMap m{ { "fromVlc", m_frames.load() }, { "toWindow", m_toWindow.load() }, { "skipped", m_skipped.load() },
                 { "chroma", QString::fromLatin1(g_chromaIn).trimmed() }, { "frame", QString("%1 × %2").arg(m_frameSize.width()).arg(m_frameSize.height()) } };
  qint64 last = 0, vp = 0;
  if (VSync::grid(&last, &vp) && vp > 0 && !qEnvironmentVariableIsSet("VLCR_NO_PACE")) m["hz"] = 1e9 / double(vp);
  auto *mp = MP(m_mp);
  if (!mp) return m;
  if (libvlc_media_t *md = vlc.mp_get_media(mp)) {
    media_stats s{};
    if (vlc.media_get_stats(md, &s)) {
      m["decoded"] = s.decoded_video; m["displayed"] = s.displayed_pictures; m["lost"] = s.lost_pictures;
      m["corrupted"] = s.demux_corrupted; m["discontinuity"] = s.demux_discontinuity; m["lostAudio"] = s.lost_abuffers; m["playedAudio"] = s.played_abuffers;
      m["inputKbps"] = double(s.input_bitrate) * 8000.0; m["readBytes"] = s.read_bytes;   // (libVLC's rate: bytes per millisecond)
    }
    media_track **t = nullptr; const unsigned n = vlc.media_tracks_get(md, &t);
    for (unsigned i = 0; i < n; i++) if (t[i]->type == 1 && t[i]->detail) {
      const auto *v = static_cast<video_track *>(t[i]->detail);
      char cc[5] = {}; std::memcpy(cc, &t[i]->codec, 4);
      m["codec"] = QString::fromLatin1(cc).trimmed();
      if (v->fr_den) m["fps"] = double(v->fr_num) / v->fr_den;
      break;
    }
    if (t) vlc.media_tracks_release(t, n);
    vlc.media_release(md);
  }
  return m;
}

QVariantMap VlcPlayer::testBars() const {
  const QRect c = m_last.isValid() ? contentOf(m_last) : QRect();
  QVariantMap m{ { "valid", !c.isNull() }, { "t", c.top() }, { "l", c.left() }, { "w", c.width() }, { "h", c.height() } };
  m["asked"] = QString("%1x%2 lines %3 pitch %4").arg(g_fmtIn.width()).arg(g_fmtIn.height()).arg(g_fmtLines.width()).arg(g_fmtLines.height());
  m["chroma"] = QString::fromLatin1(g_chromaIn);
  const QRect shownPart = m_last.isValid() ? m_last.surfaceFormat().viewport() : m_format.viewport();   // (the frame on screen's own)
  m["viewport"] = QString("%1x%2").arg(shownPart.width()).arg(shownPart.height());
  QVideoFrame fr(m_last);
  if (fr.isValid() && fr.map(QVideoFrame::ReadOnly)) {   // (the raw picture: its format, line length and some Y values)
    m["fmt"] = int(fr.pixelFormat()); m["size"] = QString("%1x%2").arg(fr.width()).arg(fr.height());
    m["stride"] = fr.bytesPerLine(0); m["planes"] = fr.planeCount();
    QStringList col, row; const uchar *y = fr.bits(0); const int st = fr.bytesPerLine(0);
    for (int yy : { 0, 20, 43, 46, 100, 180, 300, 313, 316, 340, 359 }) if (yy < fr.height()) col << QString::number(y[yy * st + fr.width() / 2]);
    for (int xx : { 0, 40, 79, 82, 200, 320, 500, 557, 560, 600, 639 }) if (xx < fr.width()) row << QString::number(y[(fr.height() / 2) * st + xx]);
    m["col"] = col.join(","); m["row"] = row.join(",");
    fr.unmap();
  }
  return m;
}
void VlcPlayer::sampleBars(const QVideoFrame &fr) {
  if (!m_cropOn || !fr.isValid()) return;
  if (m_lastBarSample >= 0 && qAbs(m_time - m_lastBarSample) < 1000) return;   // one frame a second (of playing time)
  m_lastBarSample = m_time;
  const QRect c = contentOf(fr);
  if (c.isNull()) return;
  if (fr.size() != m_barsFrame) { m_barSamples.clear(); m_barsFrame = fr.size(); }
  m_barSamples << c;
  if (m_barSamples.size() < 3) return;
  QRect u = m_barSamples.first();
  for (const QRect &s : std::as_const(m_barSamples)) u = u.united(s);
  if (m_barSamples.size() > 30) m_barSamples.removeFirst();
  if (u != m_bars) { m_bars = u; emit autoCropChanged(); }
}

// ---- video: libVLC writes I420 (or P010, #164) into a picture of its own; a frame that shares the picture goes to the sink ----
namespace {
class PictureBuffer : public QAbstractVideoBuffer {
public:
  PictureBuffer(std::shared_ptr<VlcPlayer::Picture> p, const QVideoFrameFormat &f) : m_p(std::move(p)), m_f(f) {}
  MapData map(QVideoFrame::MapMode) override {
    MapData m; m.planeCount = m_f.planeCount();
    uchar *at = reinterpret_cast<uchar *>(m_p->data.data());
    for (int i = 0; i < m.planeCount; i++) { m.bytesPerLine[i] = m_p->stride[i]; m.data[i] = at; m.dataSize[i] = m_p->stride[i] * m_p->lines[i]; at += m.dataSize[i]; }
    return m;
  }
  QVideoFrameFormat format() const override { return m_f; }
private:
  std::shared_ptr<VlcPlayer::Picture> m_p;
  QVideoFrameFormat m_f;
};
}
unsigned VlcPlayer::onFormat(void **opaque, char *chroma, unsigned *w, unsigned *h, unsigned *pitches, unsigned *lines) {
  auto *self = static_cast<VlcPlayer *>(*opaque);
  g_fmtIn = QSize(int(*w), int(*h)); g_fmtLines = QSize(int(lines[0]), int(pitches[0]));   // (testing: what libVLC asks)
  g_chromaIn = QByteArray(chroma, 4);
  // libVLC offers the decoder's size, a few rows (and columns) bigger than the picture (640 × 386 for 640 × 360), and
  // then stretches the picture to whatever size is answered: the frames are asked at the picture's own size (the video
  // track's), so nothing is stretched and no rows are cut off below
  if (auto *mp = MP(self->m_mp)) { const QSize s = trackOf(mp, QSize(int(*w), int(*h))); if (s.isValid()) { *w = unsigned(s.width()); *h = unsigned(s.height()); } }
  const QSize shown{int(*w), int(*h)};   // (#167: the picture's size, for poll())
  const unsigned W = (*w + 1) & ~1u, H = (*h + 1) & ~1u;
  // #164: 10-bit video (HDR, nearly always) stays 10-bit, as P010: libVLC copies it from the graphics card as it is
  // (or, decoded on the processor, only interleaves the colour). Asked as I420, libVLC turned every frame into 8 bits on
  // the processor with swscale, which for 4K at 60 frames a second is too slow: frames were dropped (a stutter that VLC,
  // which draws straight on the graphics card, does not have). DX10 / DXA0: the D3D11 / DXVA2 decoders' 10-bit pictures.
  const QByteArray in(chroma, 4);
  const bool ten = in == "DX10" || in == "DXA0" || in == "P010" || in == "I0AL";
  std::memcpy(chroma, ten ? "P010" : "I420", 4); *w = W; *h = H;
  QVideoFrameFormat f(QSize(int(W), int(H)), ten ? QVideoFrameFormat::Format_P010 : QVideoFrameFormat::Format_YUV420P);
  f.setColorSpace(H > 576 ? QVideoFrameFormat::ColorSpace_BT709 : QVideoFrameFormat::ColorSpace_BT601);
  f.setColorRange(QVideoFrameFormat::ColorRange_Video);
  { std::lock_guard<std::mutex> g(self->m_lock); applyHdr(f, self->m_hdr); }   // #154
  QVideoFrame probe(f);                                   // Qt decides the line sizes: libVLC writes with the same
  if (!probe.map(QVideoFrame::WriteOnly)) return 0;
  const int planes = f.planeCount();
  for (int i = 0; i < 3; i++) pitches[i] = i < planes ? unsigned(probe.bytesPerLine(i)) : 0;
  probe.unmap();
  lines[0] = H; lines[1] = H / 2; lines[2] = planes > 2 ? H / 2 : 0;
  std::lock_guard<std::mutex> g(self->m_lock);
  self->m_format = f; self->m_fresh = true; self->m_fmtFit = shown;
  for (int i = 0; i < 3; i++) { self->m_stride[i] = int(pitches[i]); self->m_lines[i] = int(lines[i]); }
  return 1;
}
void VlcPlayer::onCleanup(void *) {}
void *VlcPlayer::onLock(void *opaque, void **planes) {
  auto *self = static_cast<VlcPlayer *>(opaque);
  std::lock_guard<std::mutex> g(self->m_lock);
  const int s = self->m_next; self->m_next = (s + 1) % SLOTS;
  self->m_slots[s].reset();
  qsizetype bytes = 0;
  for (int i = 0; i < 3; i++) bytes += qsizetype(self->m_stride[i]) * self->m_lines[i];
  std::shared_ptr<Picture> p;
  for (auto it = self->m_pool.begin(); it != self->m_pool.end();) {
    if (it->use_count() > 1) { ++it; continue; }                       // libVLC or a frame still has it
    if ((*it)->data.size() != bytes) { it = self->m_pool.erase(it); continue; }   // from another video size
    if (!p) p = *it;
    ++it;
  }
  if (!p) {
    p = std::make_shared<Picture>();
    p->data = QByteArray(bytes, Qt::Uninitialized);
    self->m_pool.push_back(p);
  }
  p->size = self->m_format.frameSize(); p->fit = self->m_fmtFit;
  for (int i = 0; i < 3; i++) { p->stride[i] = self->m_stride[i]; p->lines[i] = self->m_lines[i]; }
  uchar *at = reinterpret_cast<uchar *>(p->data.data());
  for (int i = 0; i < 3; i++) { planes[i] = at; at += qsizetype(p->stride[i]) * p->lines[i]; }
  self->m_slots[s] = p;
  return reinterpret_cast<void *>(intptr_t(s));
}
void VlcPlayer::onUnlock(void *, void *, void *const *) {}

void VlcPlayer::setPaceWindow(QWindow *w) {
  if (m_paceWin == w) return;
  QObject::disconnect(m_paceConn); QObject::disconnect(m_swapConn); QObject::disconnect(m_syncConn); m_drawing = false; m_handed = 0;
  m_paceWin = w; VSync::follow(w);
  // (each picture the window makes takes the frames that are due)
  if (auto *q = qobject_cast<QQuickWindow *>(w)) {
    m_paceConn = connect(q, &QQuickWindow::afterAnimating, this, [this]() { deliver(true); });
    m_swapConn = connect(q, &QQuickWindow::frameSwapped, this, [this]() { onSwap(); }, Qt::DirectConnection);
    m_syncConn = connect(q, &QQuickWindow::afterSynchronizing, this, [this]() { onSynced(); }, Qt::DirectConnection);
  }
  emit paceWindowChanged();
}

// #140: libVLC calls for each frame at its time, but up to a few ms off either way, and a window that draws only
// when something changes puts a new frame out 0.3 to 7 ms after it gets it. A film's frames and the screen's
// refreshes drift apart only slowly (24 fps on 144 Hz: 6 refreshes a frame), so a frame near the edge of a refresh
// landed on one side now and on the other the next: 5 refreshes, then 7, which makes pans judder (VLC and mpv time
// frames to the refreshes too). So, while frames come in and the screen's refreshes are known (VSync):
// - the window draws a picture at every refresh (it starts right after one, and shows on the next);
// - libVLC's calls are smoothed over many frames (a jump: a seek, a pause, another frame rate, starts again), and
//   each frame belongs to a refresh 4.5 ms plus one to two refreshes after its smoothed time: it is here by then;
// - each picture takes the frames whose refresh it is for (deliver), the newest of them shows.
// Without the refreshes (not on Windows, or not known yet), or with the window hidden, frames show as they come.
qint64 VlcPlayer::pace() {
  VSync::touch();
  if (qEnvironmentVariableIsSet("VLCR_NO_PACE")) return 0;   // (testing)
  const qint64 now = steadyNs(), d = now - m_arrive; m_arrive = now;
  const qint64 guess = m_ideal + m_period, err = now - guess;
  if (!m_ideal || d <= 2'000'000 || d >= 250'000'000 || (m_steady > 8 && qAbs(err) > 12'000'000)) {
    m_ideal = now; m_steady = 0; m_target = 0; if (d <= 2'000'000 || d >= 250'000'000) m_period = 0;
    return 0;
  }
  if (++m_steady <= 24 || !m_period) {                     // (the first frames: the interval)
    m_period = m_period ? m_period + (d - m_period) / qMin(m_steady, 8) : d;
    m_ideal = now;
    return 0;
  }
  m_ideal = guess + err / 32; m_period += err / 512;
  qint64 last, vp;
  if (!VSync::grid(&last, &vp)) { m_target = 0; return 0; }
  // (the frame keeps the cadence: as many refreshes after the last frame as its time is after that one's, while it
  // stays in the window. Only then a new one: otherwise a frame right at the edge of a refresh would go to one side
  // now and to the other the next, as the smoothed time still moves a little)
  const qint64 lo = vp + 4'000'000, hi = 2 * vp + 5'000'000;
  if (m_target) {
    const qint64 n = (m_ideal - m_prevIdeal + vp / 2) / vp, c = m_target + n * vp, lead = c - m_ideal;
    if (n >= 1 && lead >= lo && lead <= hi) { m_prevIdeal = m_ideal; m_target = c; return c; }
  }
  const qint64 want = m_ideal + vp + 4'500'000;
  m_prevIdeal = m_ideal;
  m_target = last + (want > last ? (want - last + vp - 1) / vp : 0) * vp;
  return m_target;
}

// (GUI thread) wanted: as a picture starts (the window's afterAnimating), or as a frame arrives
void VlcPlayer::deliver(bool picture) {
  auto *w = qobject_cast<QQuickWindow *>(m_paceWin.data());
  if (w && w->handle()) VSync::follow(w);   // (once it exists: see VSync::follow)
  qint64 last = 0, vp = 0;
  static const bool noPace = qEnvironmentVariableIsSet("VLCR_NO_PACE");   // (testing: as where the refreshes aren't known, Linux and macOS)
  const bool paced = w && w->isExposed() && !noPace && VSync::grid(&last, &vp);
  const qint64 now = steadyNs();
  // (the picture made now shows on the next refresh. Frames are matched to it with half a refresh to spare: their
  // refresh was worked out from an earlier measure of the refreshes)
  const qint64 next = paced ? last + ((now + 300'000 - last) / vp + 1) * vp : 0;
  std::shared_ptr<Picture> p; QVideoFrameFormat f; bool waiting = false;
  {
    std::lock_guard<std::mutex> g(m_lock);
    int took = 0; const int had = int(m_due.size());
    if (paced || !w) {
      // (#171: a frame never waits longer than a quarter of a second, whatever was worked out for it: should the refreshes
      // be measured wrong, or the window stop drawing at each of them, the picture goes on instead of standing still)
      while (!m_due.empty() && (!paced || !m_due.front().target || (picture && m_due.front().target <= next + vp / 2) || now - m_due.front().at > 250'000'000)) { p = m_due.front().p; m_due.pop_front(); took++; }
    } else {
      // #171: where the screen's refreshes aren't known (Linux, macOS): one frame for each picture the window makes, the
      // next one once a picture has taken it. Taking the newest of all that had come skipped one each time two came between
      // two refreshes, which with a video about as fast as the screen (60 fps at 60 Hz) is every few seconds. (More
      // than three waiting: behind, the oldest go; a window that makes no picture in 100 ms no longer holds frames back.)
      const qint64 h = m_handed.load();
      if (!m_due.empty() && (!h || now - h > 100'000'000)) {
        while (m_due.size() > 3) { m_due.pop_front(); took++; }
        p = m_due.front().p; m_due.pop_front(); took++;
      }
    }
    if (took > 1) m_skipped += took - 1;   // (#171: for the statistics)
    waiting = !m_due.empty();
    if (g_paceClock.isValid() && had) { char b[120]; snprintf(b, sizeof b, "deliver pic=%d had=%d took=%d paced=%d", int(picture), had, took, int(paced)); paceNote(b, 0); }
    f = m_format;
  }
  if (p && m_mp && p->size == f.frameSize()) {
    // #167: the part of the frame that is the picture, the frame's own: poll() sets it on the format up to 50 ms later, so
    // at a stream's switch to another quality a frame showed with the other quality's part for a moment
    const QSize v = f.viewport().size();
    if (p->fit.isValid() && (std::abs(p->fit.width() - v.width()) > 1 || std::abs(p->fit.height() - v.height()) > 1)) f.setViewport(QRect(QPoint(), p->fit));
    if (!paced) m_handed = now;
    m_toWindow++;
    show(QVideoFrame(std::make_unique<PictureBuffer>(p, f)));
  }
  if (waiting && !m_drawing.load() && w) w->update();     // (start drawing at every refresh: see onSwap)
}

// (render thread) a picture is out: while frames come in and their refreshes are known, the next one right away.
// Such a picture is made right after a refresh and shows on the next, so each frame lands on its own refresh. (A
// window that draws only when asked puts a picture out 0.3 to 7 ms later, which at 144 Hz is up to a refresh. This
// costs some processor time: at 144 Hz about 7 % of one core more while a video plays.)
// (render thread) #171: the picture being made has taken the frame handed to the window: the next one may go, for the
// picture after it (asked for now, so it comes at the next refresh)
void VlcPlayer::onSynced() {
  if (!m_handed.exchange(0)) return;
  bool more; { std::lock_guard<std::mutex> g(m_lock); more = !m_due.empty(); }
  if (auto *w = qobject_cast<QQuickWindow *>(m_paceWin.data()); w && more) QMetaObject::invokeMethod(w, [w]() { w->update(); }, Qt::QueuedConnection);
}
void VlcPlayer::onSwap() {
  auto *w = qobject_cast<QQuickWindow *>(m_paceWin.data());
  qint64 last, vp;
  const bool on = w && steadyNs() - m_arrive < 300'000'000 && m_target && VSync::grid(&last, &vp);
  m_drawing = on;
  if (on) QMetaObject::invokeMethod(w, [w]() { w->update(); }, Qt::QueuedConnection);
}
void VlcPlayer::onDisplay(void *opaque, void *picture) {
  auto *self = static_cast<VlcPlayer *>(opaque);
  self->m_frames++;
  if (g_paceClock.isValid()) paceNote("vlc", self->m_frames);
  const qint64 target = self->pace();                 // #140
  if (g_paceClock.isValid() && target) paceNote("tgt", int((target - steadyNs()) / 1000));
  {
    std::lock_guard<std::mutex> g(self->m_lock);
    self->m_due.push_back({ self->m_slots[intptr_t(picture)], target, steadyNs() });
    while (self->m_due.size() > 4) self->m_due.pop_front();   // (a busy interface: the oldest are left out)
    if (self->m_posted) return;                // the interface has not looked yet: it sees this one too
    self->m_posted = true;
  }
  QMetaObject::invokeMethod(self, [self]() {
    { std::lock_guard<std::mutex> g(self->m_lock); self->m_posted = false; }
    self->deliver(false);
  }, Qt::QueuedConnection);
}

void VlcPlayer::note(const QString &line) {
  qInfo().noquote() << "Vela Player:" << line;
  writeLog(2, line);
}

void VlcPlayer::log(const QString &line) {
  QFile f(qEnvironmentVariable("VLCR_LOG")); if (f.fileName().isEmpty() || !f.open(QIODevice::Append | QIODevice::Text)) return;
  f.write((line + QLatin1Char('\n')).toUtf8());
}
