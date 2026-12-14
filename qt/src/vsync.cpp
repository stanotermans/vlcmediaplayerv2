// VSync (#140): see vsync.h
#include "vsync.h"
#include <QWindow>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <dxgi.h>
#endif

namespace {
qint64 nowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::atomic<qint64> g_last{0}, g_period{0}, g_touched{0};
std::atomic<quintptr> g_hwnd{0};
std::atomic<bool> g_running{false}, g_stop{false};
std::atomic<void (*)(qint64)> g_trace{nullptr};
std::mutex g_start;
std::thread g_thread;

#ifdef _WIN32
// the DXGI output (screen) a monitor handle is, or nullptr
IDXGIOutput *outputFor(HMONITOR mon) {
  IDXGIFactory1 *f = nullptr;
  if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&f)))) return nullptr;
  IDXGIOutput *found = nullptr;
  IDXGIAdapter1 *a = nullptr;
  for (UINT i = 0; !found && f->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; i++) {
    IDXGIOutput *o = nullptr;
    for (UINT j = 0; !found && a->EnumOutputs(j, &o) != DXGI_ERROR_NOT_FOUND; j++) {
      DXGI_OUTPUT_DESC d;
      if (SUCCEEDED(o->GetDesc(&d)) && d.Monitor == mon) found = o; else o->Release();
    }
    a->Release();
  }
  f->Release();
  return found;
}

void run() {
  IDXGIOutput *out = nullptr; HMONITOR mon = nullptr; int n = 0;
  qint64 last = 0, period = 0;
  while (!g_stop.load() && nowNs() - g_touched.load() < 2'000'000'000) {
    // (which screen the window is on, now and then: it can be moved to another one)
    if (!out || ++n % 64 == 0) {
      const HMONITOR m = MonitorFromWindow(reinterpret_cast<HWND>(g_hwnd.load()), MONITOR_DEFAULTTONEAREST);
      if (m != mon || !out) {
        if (out) out->Release();
        out = outputFor(m); mon = m; last = period = 0; g_last = 0; g_period = 0;
        if (!out) { std::this_thread::sleep_for(std::chrono::milliseconds(250)); continue; }
      }
    }
    if (FAILED(out->WaitForVBlank())) { out->Release(); out = nullptr; std::this_thread::sleep_for(std::chrono::milliseconds(16)); continue; }
    qint64 t = nowNs();
    if (auto fn = g_trace.load()) fn(t);
    if (last) {
      const qint64 d = t - last;
      if (!period) { if (d > 2'000'000 && d < 60'000'000) period = d; }
      else {
        const qint64 k = (d + period / 2) / period, off = d - k * period;
        if (k == 1 && qAbs(off) < period / 4) period += off / 32;   // (the interval, smoothed)
        else if (k < 1 || k > 30) period = 0;                       // (another refresh rate, or a long stop: again)
        // (the wait came back late: the refresh was still on the grid)
        if (period && k >= 1 && off > period / 8) t = last + k * period;
      }
    }
    last = t;
    g_period = period; g_last = t;
  }
  if (out) out->Release();
  g_last = 0; g_period = 0;
  g_running = false;
}
#endif
}

void VSync::follow(QWindow *w) {
#ifdef _WIN32
  g_hwnd = w && w->handle() ? quintptr(w->winId()) : 0;   // (only a window that exists: winId() would make it now, before
                                                             // it is placed, and it could open on another screen)
#else
  Q_UNUSED(w)
#endif
}

void VSync::touch() {
  g_touched = nowNs();
#ifdef _WIN32
  if (g_running.load() || !g_hwnd.load() || g_stop.load()) return;
  std::lock_guard<std::mutex> l(g_start);
  if (g_running.load() || g_stop.load()) return;   // (again: stop() may have run meanwhile; a thread still running at exit ends the program)
  if (g_thread.joinable()) g_thread.join();       // (the one that stopped)
  g_running = true;
  g_thread = std::thread(run);
#endif
}

bool VSync::grid(qint64 *last, qint64 *period) {
  const qint64 l = g_last.load(), p = g_period.load();
  if (!l || !p || nowNs() - l > 4 * p) return false;     // (not known, or not waiting now)
  *last = l; *period = p;
  return true;
}

void VSync::stop() {
  g_stop = true;
  std::lock_guard<std::mutex> l(g_start);
  if (g_thread.joinable()) g_thread.join();
}

void VSync::setTrace(void (*fn)(qint64)) { g_trace = fn; }
