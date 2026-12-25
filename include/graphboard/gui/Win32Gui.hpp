#pragma once

#include "graphboard/app/Application.hpp"

namespace graphboard {

#ifdef _WIN32
// Launches the native Windows multi-pane (2/3/4 resizable split panes) GUI.
// Closing the window triggers Application::gracefulShutdown().
int runWin32Gui(Application& app);
#endif

} // namespace graphboard
