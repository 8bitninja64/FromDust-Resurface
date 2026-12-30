#include "fromdust_code.h"

#include <rex/kernel/module.h>
#include <rex/kernel/recompiled_module.h>
#include <rex/platform/dynlib.h>
#include <rex/platform/file.h>
#include <rex/ppc/image.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>

namespace fs = std::filesystem;

namespace fromdust_code {
namespace {

// Raise it when the way the modules are made changes in a way the setup files do not show.
constexpr const char* kSetupVersion = "1";

// The simulators run with AVX2, no FMA, so that float results stay the same: their vector loops
// limit the frame rate (docs/REXGLUE_TRIAL.md).
constexpr Module kModules[] = {
    {"default.xex", "default.xex", "fromdust_default", "default", "-DFROMDUST_MODULE_DEFAULT",
     "A56A942EEEBF3351286884F03E6BD67F307C8D5B"},
    {"galileokernel.xex", "galileokernel.xex", "fromdust_galileokernel", "galileokernel", "",
     "C4FC4769862F43DD6F6DCAF8BE4CC6F8C5473B21"},
    {"galileotexture.xex", "galileotexture.xex", "fromdust_galileotexture", "galileotexture", "",
     "963DA9B32E089AE201860701CE2BDC90001CB3F1"},
    {"galileosimulatorwater.xex", "galileosimulatorwater.xex", "fromdust_galileosimulatorwater",
     "galileosimulatorwater", "-mavx2",
     "1AA142A731E3CA03EEBAD28864690054E51CCA07"},
    {"galileosimulatorwater_9_9.xex", "galileosimulatorwater_9_9.xex", "fromdust_galileosimulatorwater_9_9",
     "galileosimulatorwater_9_9", "-mavx2",
     "C5E8F045D828E3C593F44C0579D6FA175F1FE859"},
    {"galileopathfind_9_9.xex", "galileopathfind_9_9.xex", "fromdust_galileopathfind_9_9", "galileopathfind_9_9", "",
     "EFF4F1B30C5ECF5BA1237F3DD7AA30025FFD3F39"},
    {"ainative/bin/dll/dustai.x360.f.xex", "dustai.x360.f.xex", "fromdust_dustai_x360_f", "dustai_x360_f",
     "-DFROMDUST_MODULE_DUSTAI",
     "318560054D13185274B18AC69F3FBDA49BBF9B8B"},
};

void RegisterModules(rex::kernel::IModuleRegistry& modules) {
  // The SDK looks for "<folder of the program>/<name>.dll" (on Linux <folder>/lib<name>.so, with
  // patches/rexglue-sdk-0.15.0-linux.patch) and reads the name in the ANSI code page: relative to the program, the folder the player chose is not part of it.
  std::error_code ec;
  const std::filesystem::path folder = fs::relative(CodeFolder(), GameFolder(), ec);
  static std::string libraries[std::size(kModules)];
  for (size_t i = 1; i < std::size(kModules); ++i) {
    libraries[i] = (folder / kModules[i].library).generic_string();
    modules.RegisterRecompiledModule(kModules[i].pe_name, kModules[i].guest_path, libraries[i].c_str());
  }
}

}  // namespace

std::span<const Module> Modules() { return kModules; }

fs::path GameFolder() {
  static const fs::path folder = rex::platform::GetExecutableFolder();
  return folder;
}
fs::path DataFolder() { return GameFolder() / "user"; }
fs::path CodeFolder() {
  static const fs::path chosen = EnvironmentPath("FROMDUST_CODE");
  return chosen.empty() ? DataFolder() / "code" : chosen;
}
fs::path SetupFolder() { return GameFolder() / "setup"; }

fs::path ModuleFile(const Module& module) {
#ifdef _WIN32
  return CodeFolder() / (std::string(module.library) + ".dll");
#else
  return CodeFolder() / ("lib" + std::string(module.library) + ".so");
#endif
}

fs::path EnvironmentPath(const char* name) {
#ifdef _WIN32
  const wchar_t* value = _wgetenv(fs::path(name).c_str());
#else
  const char* value = std::getenv(name);
#endif
  return value ? fs::path(value) : fs::path();
}

std::string CodeId() {
  uint64_t hash = 14695981039346656037ull;  // FNV-1a
  const auto add = [&](const char* data, size_t size) {
    for (size_t i = 0; i < size; ++i) hash = (hash ^ uint8_t(data[i])) * 1099511628211ull;
  };
  for (const char* p = kSetupVersion; *p; ++p) add(p, 1);
  // The SDK's headers and Zig are pinned in setup-id.txt (tools/setup_files.ps1).
  for (const char* name : {"setup-id.txt", "fromdust_manifest.toml", "fromdust_links.h", "module/module_glue.cpp",
#ifdef _WIN32
                           "module/rexkernel.def", "module/rexppc.def", "module/rexbase.def"
#endif
       }) {
    std::ifstream file(SetupFolder() / name, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    add(name, strlen(name));
    add(text.data(), text.size());
  }
  char text[17];
  std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(hash));
  return text;
}

bool Ready() {
  std::ifstream file(CodeFolder() / "ready.txt");
  std::string id;
  if (!(file >> id) || id != CodeId()) return false;
  std::error_code ec;
  for (const Module& module : kModules)
    if (!fs::is_regular_file(ModuleFile(module), ec)) return false;
  return true;
}

rex::kernel::RecompiledModule* Load(std::string& error) {
  static std::optional<rex::kernel::RecompiledModule> code;
  static rex::ppc::PPCImage image;
  if (code) return &*code;
  static rex::platform::DynamicLibrary library;  // stays loaded
  if (!library.Load(ModuleFile(kModules[0]), rex::platform::SymbolResolution::kImmediate)) {
    error = "The game's code could not be loaded: " + library.GetLastError();
    return nullptr;
  }
  auto* get_image = library.GetSymbol<const rex::ppc::PPCImage* (*)()>("ReXGetModuleImage");
  if (!get_image) {
    error = "The game's code is damaged.";
    return nullptr;
  }
  image = *get_image();
  image.register_modules = RegisterModules;
  code.emplace("fromdust", image);
  return &*code;
}

}  // namespace fromdust_code
