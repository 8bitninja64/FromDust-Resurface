// Makes the game modules on the player's PC. Nothing of the game is in a release: the player's own
// package is read, its seven executables are translated to C++ (rexglue codegen) and compiled with the
// Zig that the release brings, so no other tool is needed. Everything runs in <code folder>/work,
// which is deleted when the modules are done. A run that was stopped goes on where it was: Zig keeps
// what it has compiled.
#include "fromdust_setup.h"

#include "fromdust_code.h"
#include "fromdust_launcher_art.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using fromdust_code::Module;

namespace fromdust_setup {
namespace {

constexpr uint32_t kTitleId = 0x58410A91;
constexpr uint32_t kArcadeTitle = 0x000D0000;

std::string Utf8(const fs::path& path) {
  const std::u8string text = path.generic_u8string();
  return std::string(text.begin(), text.end());
}
fs::path Path(const std::string& text) { return std::u8string(text.begin(), text.end()); }

// --- What the launcher reads

std::mutex g_print;
void Progress(double done, const std::string& text) {
  std::lock_guard lock(g_print);
  std::printf("progress %.3f %s\n", std::clamp(done, 0.0, 1.0), text.c_str());
  std::fflush(stdout);
}
void Say(const std::string& text) {
  std::lock_guard lock(g_print);
  std::printf("%s\n", text.c_str());
  std::fflush(stdout);
}
int Fail(const std::string& text) {
  Say("error: " + text);
  return 1;
}
int WrongInput(const std::string& text) {
  Say("wrong-input game " + text);
  return 2;
}

// --- Programs

void SetVariable(const char* name, const fs::path& value) {
#ifdef _WIN32
  SetEnvironmentVariableW(fs::path(name).c_str(), value.c_str());
#else
  setenv(name, value.c_str(), 1);
#endif
}

// Hands a program's output on, one line at a time.
struct Lines {
  const std::function<void(const std::string&)>& line;
  std::string pending;
  void Add(const char* data, size_t size) {
    pending.append(data, size);
    for (size_t end; (end = pending.find('\n')) != std::string::npos; pending.erase(0, end + 1)) {
      std::string text = pending.substr(0, end);
      if (!text.empty() && text.back() == '\r') text.pop_back();
      line(text);
    }
  }
  void End() {
    if (!pending.empty()) line(pending);
  }
};

#ifdef _WIN32
struct Handle {
  HANDLE value = nullptr;
  Handle() = default;
  explicit Handle(HANDLE h) : value(h == INVALID_HANDLE_VALUE ? nullptr : h) {}
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  ~Handle() { Close(); }
  void Close() {
    if (value) CloseHandle(value);
    value = nullptr;
  }
};

// Every program started here ends with this one, also when the player cancels.
HANDLE Job() {
  static const HANDLE job = [] {
    HANDLE made = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(made, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    return made;
  }();
  return job;
}

std::wstring Quoted(const std::wstring& argument) {
  if (!argument.empty() && argument.find_first_of(L" \t\"") == std::wstring::npos) return argument;
  std::wstring text = L"\"";
  size_t slashes = 0;
  for (const wchar_t c : argument) {
    if (c == L'"') text.append(slashes + 1, L'\\');
    slashes = c == L'\\' ? slashes + 1 : 0;
    text += c;
  }
  text.append(slashes, L'\\');
  return text + L"\"";
}

// Runs a program in `folder` with its output going to `line`, one line at a time. Returns its exit
// code, or -1 when it could not start.
int Run(const fs::path& program, const std::vector<std::string>& arguments, const fs::path& folder,
        const std::function<void(const std::string&)>& line, const fs::path& input = {}) {
  std::wstring command = Quoted(program.wstring());
  for (const std::string& argument : arguments) command += L" " + Quoted(Path(argument).wstring());

  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  Handle read, write;
  if (!CreatePipe(&read.value, &write.value, &inherit, 0)) return -1;
  SetHandleInformation(read.value, HANDLE_FLAG_INHERIT, 0);
  Handle in(CreateFileW(input.empty() ? L"NUL" : input.c_str(), GENERIC_READ, FILE_SHARE_READ, &inherit, OPEN_EXISTING, 0,
                        nullptr));
  if (!in.value) return -1;

  // Only these two handles: a compiler started at the same time must not hold this one's pipe.
  HANDLE handles[] = {in.value, write.value};
  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<char> storage(size);
  auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
  if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size)) return -1;
  UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles), nullptr, nullptr);
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof(startup);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = in.value;
  startup.StartupInfo.hStdOutput = write.value;
  startup.StartupInfo.hStdError = write.value;
  startup.lpAttributeList = attributes;
  PROCESS_INFORMATION process{};
  const BOOL started = CreateProcessW(
      program.c_str(), command.data(), nullptr, nullptr, TRUE,
      CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS | EXTENDED_STARTUPINFO_PRESENT, nullptr,
      folder.c_str(), &startup.StartupInfo, &process);
  DeleteProcThreadAttributeList(attributes);
  write.Close();
  if (!started) return -1;
  const Handle own_process(process.hProcess), own_thread(process.hThread);
  AssignProcessToJobObject(Job(), process.hProcess);
  ResumeThread(process.hThread);

  Lines lines{line, {}};
  std::array<char, 4096> buffer;
  DWORD got = 0;
  while (ReadFile(read.value, buffer.data(), DWORD(buffer.size()), &got, nullptr) && got) lines.Add(buffer.data(), got);
  lines.End();
  WaitForSingleObject(process.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(process.hProcess, &code);
  return int(code);
}
#else
// The programs stay in this one's process group, which the launcher ends when the player cancels.
int Run(const fs::path& program, const std::vector<std::string>& arguments, const fs::path& folder,
        const std::function<void(const std::string&)>& line, const fs::path& input = {}) {
  std::vector<char*> list = {const_cast<char*>(program.c_str())};
  for (const std::string& argument : arguments) list.push_back(const_cast<char*>(argument.c_str()));
  list.push_back(nullptr);
  const int in = open(input.empty() ? "/dev/null" : input.c_str(), O_RDONLY | O_CLOEXEC);
  int ends[2];
  if (in < 0 || pipe2(ends, O_CLOEXEC) != 0) {
    if (in >= 0) close(in);
    return -1;
  }
  const pid_t child = fork();
  if (child == 0) {
    dup2(in, 0);
    dup2(ends[1], 1);
    dup2(ends[1], 2);
    setpriority(PRIO_PROCESS, 0, 10);
    if (chdir(folder.c_str()) == 0) execvp(list[0], list.data());
    _exit(127);
  }
  close(in);
  close(ends[1]);
  Lines lines{line, {}};
  std::array<char, 4096> buffer;
  for (ssize_t got; child > 0 && ((got = read(ends[0], buffer.data(), buffer.size())) > 0 || (got < 0 && errno == EINTR));)
    if (got > 0) lines.Add(buffer.data(), size_t(got));
  close(ends[0]);
  lines.End();
  if (child < 0) return -1;
  int status = 0;
  while (waitpid(child, &status, 0) < 0)
    if (errno != EINTR) return -1;
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
#endif

// --- The player's copy

uint32_t Big32(const unsigned char* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

bool IsPackage(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  std::array<unsigned char, 0x364> head{};
  if (!file.read(reinterpret_cast<char*>(head.data()), std::streamsize(head.size()))) return false;
  const std::string_view magic(reinterpret_cast<const char*>(head.data()), 4);
  return (magic == "LIVE" || magic == "PIRS" || magic == "CON ") && Big32(&head[0x344]) == kArcadeTitle &&
         Big32(&head[0x360]) == kTitleId;
}

std::string Read(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}
bool Write(const fs::path& path, const std::string& text) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file << text;
  file.close();
  return bool(file);
}

// The digest codegen wrote for an executable, "{0xA5, 0x6A, ...}" as "A56A...".
std::string Digest(const std::string& code) {
  std::string digest;
  size_t at = code.find(".section_digest = {");
  const size_t end = code.find('}', at);
  if (at == std::string::npos || end == std::string::npos) return digest;
  while ((at = code.find("0x", at)) < end) digest += code.substr(at + 2, 2), at += 4;
  return digest;
}

// --- The steps

// Each compiler needs up to about 1.2 GB; one more than there is room for makes the PC swap.
unsigned Jobs() {
  uint64_t free_memory = 0;
#ifdef _WIN32
  MEMORYSTATUSEX memory{sizeof(memory)};
  GlobalMemoryStatusEx(&memory);
  free_memory = memory.ullAvailPhys;
#else
  std::ifstream file("/proc/meminfo");
  for (std::string text; std::getline(file, text);)
    if (unsigned long long kilobytes; std::sscanf(text.c_str(), "MemAvailable: %llu", &kilobytes) == 1) free_memory = kilobytes << 10;
#endif
  const auto room = unsigned(free_memory / (1200ull << 20));
  const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
  return std::clamp(std::min(cores > 4 ? cores - 1 : cores, room), 1u, 32u);
}

struct Task {
  const Module* module;
  std::string source, object;  // relative to the work folder, or a full path
  uintmax_t size;
};

#ifdef _WIN32
const std::vector<std::string> kTarget = {"-target", "x86_64-windows-gnu"};
constexpr const char* kZig = "zig.exe";
constexpr const char* kZigArchive = "zig.zip";
constexpr const char* kTranslator = "rexglue.exe";
#else
// An old glibc, so that the modules run wherever the program does.
const std::vector<std::string> kTarget = {"-target", "x86_64-linux-gnu.2.31", "-fPIC", "-fvisibility=hidden"};
constexpr const char* kZig = "zig";
constexpr const char* kZigArchive = "zig.tar.xz";
constexpr const char* kTranslator = "rexglue";
#endif

std::vector<std::string> CompileArguments(const Module& module, const std::string& setup) {
  std::vector<std::string> arguments = {"c++"};
  arguments.insert(arguments.end(), kTarget.begin(), kTarget.end());
  // -msse4.1 and REX_PHYSICAL_OFFSET_IN_CODE as the SDK was built (rexglue_target.cmake).
  for (const char* flag : {"-std=gnu++23", "-O2", "-g0", "-DNDEBUG", "-DNOMINMAX", "-DWIN32_LEAN_AND_MEAN",
                           "-DREX_PHYSICAL_OFFSET_IN_CODE=0", "-msse4.1", "-fno-sanitize=all", "-Wno-everything"})
    arguments.push_back(flag);
  if (*module.flags) arguments.push_back(module.flags);
  arguments.push_back("-I" + setup + "/module/include");
  arguments.push_back("-I" + setup + "/include");
  arguments.push_back(std::string("-Igenerated/") + module.folder);
  return arguments;
}

}  // namespace

fs::path FindGame(const fs::path& chosen) {
  std::error_code ec;
  if (chosen.empty()) return {};
  if (fs::is_regular_file(chosen, ec)) {
    if (IsPackage(chosen)) return chosen;
    std::string name = Utf8(chosen.filename());
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return name == "default.xex" ? FindGame(chosen.parent_path()) : fs::path();
  }
  if (fs::is_regular_file(chosen / "Default.xex", ec) && fs::is_regular_file(chosen / "AInative/bin/dll/dustai.x360.f.xex", ec))
    return chosen;
  // The package's name is a long number without an extension, a few folders deep on an Xbox drive.
  int looked = 0;
  for (fs::recursive_directory_iterator it(chosen, fs::directory_options::skip_permission_denied, ec), end;
       !ec && it != end && ++looked < 20000; it.increment(ec)) {
    if (it.depth() >= 5) it.disable_recursion_pending();
    std::error_code file_ec;
    if (it->is_regular_file(file_ec) && it->file_size(file_ec) > (100u << 20) && IsPackage(it->path())) return it->path();
  }
  return {};
}

fs::path RememberedGame() {
  const std::string text = Read(fromdust_code::DataFolder() / "game.txt");
  const std::string line = text.substr(0, text.find_first_of("\r\n"));
  return line.empty() ? fs::path() : FindGame(Path(line));
}
void RememberGame(const fs::path& game) {
  std::error_code ec;
  fs::create_directories(fromdust_code::DataFolder(), ec);
  Write(fromdust_code::DataFolder() / "game.txt", Utf8(game) + "\n");
}

namespace {
// Windows or a virus scanner can hold zig.exe for a moment after its last run.
void RemoveWork(const fs::path& work) {
  for (int i = 0; i < 20; ++i) {
    std::error_code ec;
    fs::remove_all(work, ec);
    if (!ec) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
  }
}
}  // namespace

int Prepare(const fs::path& chosen) {
  Progress(0, "Looking at your copy");
  const fs::path game = FindGame(chosen);
  if (game.empty())
    return WrongInput("From Dust for Xbox 360 was not found there. Choose the folder that holds the game's package.");
  // The launcher shows them as soon as this step is done. It works without them.
  if (!fromdust_art::Make(game)) Say("The launcher's pictures could not be made from this copy.");
  if (fromdust_code::Ready()) {
    RememberGame(game);
    RemoveWork(fromdust_code::CodeFolder() / "work");
    Progress(1, "The game code is ready");
    return 0;
  }

  const fs::path setup = fromdust_code::SetupFolder();
  const fs::path code = fromdust_code::CodeFolder();
  const fs::path work = code / "work";
  const std::string id = fromdust_code::CodeId();
  std::error_code ec;
  fs::remove(code / "ready.txt", ec);
  // What an older version left behind does not fit.
  if (Read(work / "id.txt") != id) fs::remove_all(work, ec);
  fs::create_directories(work, ec);
  if (ec || !Write(work / "id.txt", id)) return Fail("cannot write to " + Utf8(code));

  std::string last_error;
  const auto keep_errors = [&](const std::string& text) {
    if (!text.empty() && last_error.size() < 4000) last_error += text + "\n";
  };

  // 1. Zig, kept packed in the release: 20000 small files that only this needs.
  const fs::path zig = work / "zig" / kZig;
  if (!fs::is_regular_file(work / "zig" / "unpacked", ec)) {
    Progress(0.01, "Unpacking the compiler");
    fs::remove_all(work / "zig", ec);
    fs::create_directories(work / "zig", ec);
#ifdef _WIN32
    std::array<wchar_t, MAX_PATH> system{};
    GetSystemDirectoryW(system.data(), UINT(system.size()));
    const fs::path tar = fs::path(system.data()) / "tar.exe";
    const std::string unpack = "-xf";
#else
    const fs::path tar = "tar";  // every system has it, and xz
    const std::string unpack = "-xJf";
#endif
    // From standard input, so that tar never sees a path with letters it cannot read.
    if (Run(tar, {unpack, "-", "--strip-components", "1"}, work / "zig", keep_errors, setup / kZigArchive) != 0 ||
        !fs::is_regular_file(zig, ec))
      return Fail("the compiler could not be unpacked.\n" + last_error);
    Write(work / "zig" / "unpacked", "");
  }
  SetVariable("ZIG_GLOBAL_CACHE_DIR", work / "cache");
  SetVariable("ZIG_LOCAL_CACHE_DIR", work / "cache");
  // rexglue uses the program's own SDK libraries.
#ifdef _WIN32
  SetVariable("PATH", fs::path(fromdust_code::GameFolder()) += L";" + fromdust_code::EnvironmentPath("PATH").wstring());
#else
  SetVariable("LD_LIBRARY_PATH", fromdust_code::GameFolder());
#endif

  // 2. The game's code as C++.
  constexpr double kTranslate = 0.06, kCompile = 0.20, kLink = 0.95;
  std::string manifest = Read(setup / "fromdust_manifest.toml");
  const std::string placeholder = "\"@GAME@\"";
  if (const size_t at = manifest.find(placeholder); at != std::string::npos)
    manifest.replace(at, placeholder.size(), "\"" + Utf8(game) + "\"");
  else
    return Fail("setup/fromdust_manifest.toml is missing or damaged.");
  if (!Write(work / "fromdust_manifest.toml", manifest)) return Fail("cannot write to " + Utf8(work));
  Progress(kTranslate, "Translating the game code");
  size_t translated = 0;
  last_error.clear();
  const size_t count = fromdust_code::Modules().size();
  const int codegen = Run(setup / kTranslator, {"codegen", "fromdust_manifest.toml"}, work, [&](const std::string& text) {
    if (text.find("  done ") != std::string::npos && text.find(".xex") != std::string::npos)
      Progress(kTranslate + (kCompile - kTranslate) * double(++translated) / double(count), "Translating the game code");
    keep_errors(text);
  });
  if (codegen != 0) return Fail("the game code could not be translated (" + std::to_string(codegen) + ").\n" + last_error);
  for (const Module& module : fromdust_code::Modules())
    if (Digest(Read(work / "generated" / module.folder / "fromdust_init.cpp")) != module.digest)
      return WrongInput("This is another version of From Dust than the one this port is made for.");

  // 3. Compile. The headers of each module first, then all files, the biggest first.
  const std::string setup_text = Utf8(setup);
  std::vector<Task> headers, sources;
  for (const Module& module : fromdust_code::Modules()) {
    const std::string generated = std::string("generated/") + module.folder;
    const std::string objects = std::string("obj/") + module.folder;
    fs::create_directories(work / objects, ec);
    headers.push_back({&module, generated + "/fromdust_pch.h", objects + "/fromdust.pch", 0});
    for (const fs::directory_entry& file : fs::directory_iterator(work / generated, ec)) {
      const std::string name = Utf8(file.path().filename());
      if (file.path().extension() != ".cpp" || name == "module_registry.cpp") continue;
      sources.push_back({&module, generated + "/" + name, objects + "/" + name + ".o", file.file_size(ec)});
    }
    sources.push_back({&module, setup_text + "/module/module_glue.cpp", objects + "/module_glue.o", 100000});
  }
  std::sort(sources.begin(), sources.end(), [](const Task& a, const Task& b) { return a.size > b.size; });
  uintmax_t total = 0;
  for (const Task& task : sources) total += task.size;

  std::atomic<bool> failed{false};
  std::mutex error_mutex;
  const auto all = [&](size_t tasks, const std::function<bool(size_t, std::string&)>& run) {
    std::atomic<size_t> next{0};
    std::vector<std::thread> threads;
    for (unsigned i = 0, jobs = Jobs(); i < jobs; ++i)
      threads.emplace_back([&] {
        for (size_t at; !failed && (at = next++) < tasks;) {
          std::string output;
          if (run(at, output)) continue;
          std::lock_guard lock(error_mutex);
          if (!failed) last_error = output;
          failed = true;
        }
      });
    for (std::thread& thread : threads) thread.join();
    return !failed;
  };
  const auto collect = [](std::string& output) {
    return [&output](const std::string& text) {
      if (output.size() < 4000) output += text + "\n";
    };
  };
  Progress(kCompile, "Compiling the game code");
  std::atomic<uintmax_t> compiled{0};
  // The first link builds Zig's own C and C++ runtime, a minute on one core: done beside the compiling.
  Write(work / "runtime.cpp", "#include <string>\nextern \"C\" __attribute__((visibility(\"default\"))) int Runtime(const char* p) { return int(std::string(p).size()); }\n");
  std::thread runtime([&] {
    std::vector<std::string> arguments = {"c++"};
    arguments.insert(arguments.end(), kTarget.begin(), kTarget.end());
    arguments.insert(arguments.end(), {"-shared", "-s", "-o", "runtime.dll", "runtime.cpp"});
    Run(zig, arguments, work, [](const std::string&) {});  // a failure shows again in the real link
  });
  const bool done =
      all(headers.size(),
          [&](size_t at, std::string& output) {
            const Task& task = headers[at];
            auto arguments = CompileArguments(*task.module, setup_text);
            arguments.insert(arguments.end(), {"-x", "c++-header", task.source, "-o", task.object});
            return Run(zig, arguments, work, collect(output)) == 0;
          }) &&
      all(sources.size(), [&](size_t at, std::string& output) {
        const Task& task = sources[at];
        auto arguments = CompileArguments(*task.module, setup_text);
        arguments.insert(arguments.end(), {"-include-pch", std::string("obj/") + task.module->folder + "/fromdust.pch", "-c",
                                           task.source, "-o", task.object});
        if (Run(zig, arguments, work, collect(output)) != 0) return false;
        Progress(kCompile + (kLink - kCompile) * double(compiled += task.size) / double(total), "Compiling the game code");
        return true;
      });
  runtime.join();
  if (!done) return Fail("the game code could not be compiled.\n" + last_error);

  // 4. Link: on Windows against import libraries made from the exports of the SDK's libraries, on Linux
  // against the libraries themselves.
  Progress(kLink, "Finishing the game code");
  constexpr const char* kLibraries[] = {"rexkernel", "rexppc", "rexbase"};
#ifdef _WIN32
  const bool libraries = all(std::size(kLibraries), [&](size_t at, std::string& output) {
    const std::string name = kLibraries[at];
    return Run(zig, {"dlltool", "-m", "i386:x86-64", "-d", setup_text + "/module/" + name + ".def", "-l", "obj/lib" + name + ".a"},
               work, collect(output)) == 0;
  });
  const std::string library_folder = "obj/lib", library_end = ".a";
#else
  const bool libraries = true;
  const std::string library_folder = Utf8(fromdust_code::GameFolder()) + "/lib", library_end = ".so";
#endif
  fs::create_directories(work / "dll", ec);
  const bool linked = libraries && all(count, [&](size_t at, std::string& output) {
    const Module& module = fromdust_code::Modules()[at];
    std::vector<std::string> arguments = {"c++"};
    arguments.insert(arguments.end(), kTarget.begin(), kTarget.end());
    arguments.insert(arguments.end(), {"-shared", "-s", "-o", "dll/" + Utf8(fromdust_code::ModuleFile(module).filename())});
    for (const Task& task : sources)
      if (task.module == &module) arguments.push_back(task.object);
    for (const char* name : kLibraries) arguments.push_back(library_folder + name + library_end);
    return Run(zig, arguments, work, collect(output)) == 0;
  });
  if (!linked) return Fail("the game code could not be linked.\n" + last_error);
  for (const Module& module : fromdust_code::Modules()) {
    const fs::path file = fromdust_code::ModuleFile(module);
    fs::rename(work / "dll" / file.filename(), file, ec);
    if (ec) return Fail("cannot write " + Utf8(file.filename()) + ". Close the game and try again.");
  }
  if (!Write(code / "ready.txt", id + "\n")) return Fail("cannot write to " + Utf8(code));
  RememberGame(game);
  Progress(0.99, "Cleaning up");
  RemoveWork(work);
  Progress(1, "The game code is ready");
  return 0;
}

}  // namespace fromdust_setup
