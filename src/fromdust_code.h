// The game modules: made on the player's PC (src/fromdust_setup.cpp), loaded here.
#pragma once

#include <filesystem>
#include <span>
#include <string>

namespace rex::kernel {
class RecompiledModule;
}

namespace fromdust_code {

struct Module {
  const char* guest_path;  // as the game loads it; also the path inside the package
  const char* pe_name;
  const char* library;  // file name without .dll
  const char* folder;   // of the generated code
  const char* flags;    // extra compiler flags
  const char* digest;   // of the executable the hooks are written for
};
// The first one is the game's own executable.
std::span<const Module> Modules();

std::filesystem::path GameFolder();   // where the program is
std::filesystem::path DataFolder();   // <game folder>/user
std::filesystem::path CodeFolder();   // <data folder>/code
std::filesystem::path SetupFolder();  // <game folder>/setup: what the setup compiles with

// Names the setup files this program ships with: modules made with others are made again.
std::string CodeId();
// The modules are there and match this program.
bool Ready();
// Loads the game's executable. Null, with the reason, when it cannot.
rex::kernel::RecompiledModule* Load(std::string& error);

}  // namespace fromdust_code
