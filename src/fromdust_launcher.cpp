#include "fromdust_launcher.h"

#include "fromdust_code.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace fromdust_launcher {
namespace {

// The file a waiting launcher looks for when the game has closed; empty without one.
fs::path RequestFile() {
  const wchar_t* value = _wgetenv(L"RECOMP_HUB_RETURN");
  return value ? fs::path(value) : fs::path();
}

fs::path Program() {
  const fs::path program = fromdust_code::GameFolder() / "launcher.exe";
  std::error_code ec;
  return fs::is_regular_file(program, ec) ? program : fs::path();
}

bool Start(const fs::path& program, const wchar_t* arguments) {
  std::wstring command = L"\"" + program.wstring() + L"\"" + arguments;
  STARTUPINFOW startup{sizeof(startup)};
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                      program.parent_path().c_str(), &startup, &process))
    return false;
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return true;
}

}  // namespace

bool Available() { return !RequestFile().empty() || !Program().empty(); }

bool Open() {
  if (const fs::path request = RequestFile(); !request.empty()) {
    std::ofstream file(request, std::ios::binary | std::ios::trunc);
    file << "open\n";
    file.close();
    if (file) return true;
  }
  const fs::path program = Program();
  return !program.empty() && Start(program, L" --show-hub");
}

bool OpenInsteadOfGame() {
  for (const wchar_t* name : {L"RECOMPLAUNCHER", L"RECOMP_HUB_RETURN", L"FROMDUST_NO_LAUNCHER"}) {
    const wchar_t* value = _wgetenv(name);
    if (value && *value) return false;
  }
  // Without --show-hub: the launcher's own "Skip the launcher" choice starts the game at once.
  const fs::path program = Program();
  return !program.empty() && Start(program, L"");
}

void ForgetWaiting() {
  _wputenv_s(L"RECOMP_HUB_RETURN", L"");
  _wputenv_s(L"FROMDUST_NO_LAUNCHER", L"1");
}

}  // namespace fromdust_launcher
