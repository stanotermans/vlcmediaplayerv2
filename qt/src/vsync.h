// VSync (#140): the refreshes of the screen the video window is on, as a grid on the steady clock, so frames can be
// handed to the window right after the refresh before the one they belong to. Windows: a thread waits for each
// refresh of that screen (DXGI); it runs only while video frames come in (VSync::touch), and stops 2 s after.
// Elsewhere there is no grid (frames are handed over as before).
#pragma once
#include <QtGlobal>
class QWindow;

namespace VSync {
  void follow(QWindow *w);                      // (GUI thread) the window the picture is on; nullptr: none
  void touch();                                 // (any thread) frames come in: keep (or start) waiting for refreshes
  bool grid(qint64 *last, qint64 *period);      // the last refresh and their interval (ns, std::chrono::steady_clock)
  void stop();                                  // (at the end) ends the thread
  void setTrace(void (*fn)(qint64 t));          // (testing) each refresh
}
