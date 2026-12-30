#include "fromdust_launcher.h"

#include "fromdust_code.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace fromdust_launcher {
namespace {

// The file a waiting launcher looks for when the game has closed; empty without one.
fs::path RequestFile() { return fromdust_code::EnvironmentPath("RECOMP_HUB_RETURN"); }

fs::path Program() {
#ifdef _WIN32
  const fs::path program = fromdust_code::GameFolder() / "launcher.exe";
#else
  const fs::path program = fromdust_code::GameFolder() / "launcher";
#endif
  std::error_code ec;
  return fs::is_regular_file(program, ec) ? program : fs::path();
}

void SetEnvironment(const char* name, const char* value) {
#ifdef _WIN32
  _putenv_s(name, value);
#else
  setenv(name, value, 1);
#endif
}

bool Start(const fs::path& program, const char* argument) {
#ifdef _WIN32
  std::wstring command = L"\"" + program.wstring() + L"\"";
  if (*argument) command += L" " + fs::path(argument).wstring();
  STARTUPINFOW startup{sizeof(startup)};
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                      program.parent_path().c_str(), &startup, &process))
    return false;
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return true;
#else
  const std::string folder = program.parent_path().string();
  const pid_t child = fork();
  if (child == 0) {
    setsid();  // it outlives the game
    signal(SIGCHLD, SIG_DFL);
    if (chdir(folder.c_str()) == 0) execl(program.c_str(), program.c_str(), *argument ? argument : nullptr, nullptr);
    _exit(127);
  }
  if (child < 0) return false;
  // A system without one of the launcher's libraries (ALSA, fontconfig) ends it at once: the game goes on without it.
  for (int i = 0; i < 25; ++i) {
    int status = 0;
    if (waitpid(child, &status, WNOHANG) == child) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    usleep(20000);
  }
  return true;
#endif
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
  return !program.empty() && Start(program, "--show-hub");
}

bool OpenInsteadOfGame() {
  for (const char* name : {"RECOMPLAUNCHER", "RECOMP_HUB_RETURN", "FROMDUST_NO_LAUNCHER"})
    if (!fromdust_code::EnvironmentPath(name).empty()) return false;
  // Without --show-hub: the launcher's own "Skip the launcher" choice starts the game at once.
  const fs::path program = Program();
  return !program.empty() && Start(program, "");
}

void ForgetWaiting() {
  SetEnvironment("RECOMP_HUB_RETURN", "");
  SetEnvironment("FROMDUST_NO_LAUNCHER", "1");
}

}  // namespace fromdust_launcher
