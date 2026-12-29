// The one-time setup: makes the game modules from the player's own copy (docs/LAUNCHER.md).
#pragma once

#include <filesystem>

namespace fromdust_setup {

// The game in what the player chose: the Xbox 360 package itself, a folder that holds it, or a
// folder with the extracted game (Default.xex). Empty when it is none of them.
std::filesystem::path FindGame(const std::filesystem::path& chosen);

// The game used last, for a start without the launcher.
std::filesystem::path RememberedGame();
void RememberGame(const std::filesystem::path& game);

// --prepare: translates and compiles the game's code, writes <code folder>/ready.txt. Prints the
// launcher's progress lines. Returns the exit code.
int Prepare(const std::filesystem::path& chosen);

}  // namespace fromdust_setup
