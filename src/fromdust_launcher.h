// The launcher beside the game (launcher.exe, on Linux launcher: an unmodified Recomp Hub release; docs/LAUNCHER.md).
// The game never needs it.
#pragma once

namespace fromdust_launcher {

// There is a launcher to go back to.
bool Available();
// Asks for the launcher; the caller then closes the game. False when it cannot be opened.
bool Open();
// Started on its own (a double click on FromDust.exe): opens the launcher instead of the game.
bool OpenInsteadOfGame();
// Before the game starts itself again: the launcher waits only for the program it started.
void ForgetWaiting();

}  // namespace fromdust_launcher
