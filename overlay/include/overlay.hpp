// SPDX-License-Identifier: GPL-3.0-or-later
// Feeds the renderer in ShellUI (overlay/src/renderer) with RKFG's readings.
#pragma once
#include "rkfg_web.hpp"
namespace rkfg::overlay {
#ifdef VK_EXAMPLE_PS5
void init();
void flips(Control& c); // latest display readings into c.display*
void tick(Control& c, double now); // from the main loop, after Display::tick()
void quit();
// The running game. False: cannot tell right now.
bool running(int& pid, std::string& title);
#else
inline void init() {}
inline void flips(Control& c) { c.displayFps = c.displayMs = c.displayLow = -1; }
inline void tick(Control&, double) {}
inline void quit() {}
inline bool running(int&, std::string&) { return false; }
#endif
}
