// The game's pictures for the launcher and the F1 menu.
#pragma once

#include <filesystem>

namespace fromdust_art {

std::filesystem::path Folder();  // <data folder>/launcher
// Makes the pictures that are missing from the player's copy (as FindGame returns it). Without them
// the launcher and the menu keep a plain look, so a failure is only told by the return value.
bool Make(const std::filesystem::path& game);

}  // namespace fromdust_art
