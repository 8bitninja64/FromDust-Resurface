#pragma once

#include <stop_token>

// Runs on a thread of its own; returns at once when the picture is there. `find_window` gives the HWND.
void MakeLauncherPicture(std::stop_token stop, void* (*find_window)());
