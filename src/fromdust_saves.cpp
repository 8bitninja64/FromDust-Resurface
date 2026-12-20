// Save slots and automatic backups; layout in src/fromdust_saves.h.
//
// Everything that moves the save happens before the title starts, and always after a backup of what
// is there. While the game runs, a thread looks at the save files once a second and copies them
// when they have changed and then been still for a few seconds.
#include "fromdust_saves.h"

#include "fromdust_settings.h"

#include <ctime>
#include <map>
#include <stop_token>
#include <thread>

using namespace fromdust_saves;

namespace {

using Clock = std::chrono::steady_clock;

struct FileState {
  uintmax_t size;
  fs::file_time_type time;
  bool operator==(const FileState&) const = default;
};
using State = std::map<std::string, FileState>;  // by path inside the save

std::jthread g_watch;

void Report(const char* what, const std::error_code& ec) {
  std::fprintf(stderr, "saves: %s: %s\n", what, ec.message().c_str());
}

State Look(const fs::path& save) {
  State state;
  for (const char* part : kParts) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(save / part, ec), end; !ec && it != end; it.increment(ec)) {
      std::error_code file_ec;
      if (!it->is_regular_file(file_ec)) continue;
      const FileState file{it->file_size(file_ec), it->last_write_time(file_ec)};
      if (!file_ec) state[fs::relative(it->path(), save, file_ec).generic_string()] = file;
    }
  }
  return state;
}

// Copies the files of a save. Files that `linked` already has are hard linked from there (only
// between backups, which nobody writes to: the game writes its files in place).
bool Copy(const fs::path& from, const fs::path& to, const State& files, const fs::path& link_from, const State& linked) {
  std::error_code ec;
  for (const auto& [name, file] : files) {
    fs::create_directories((to / name).parent_path(), ec);
    if (ec) return Report("folder", ec), false;
    const auto same = linked.find(name);
    if (same != linked.end() && same->second == file) {
      fs::create_hard_link(link_from / name, to / name, ec);
      if (!ec) continue;
    }
    fs::copy_file(from / name, to / name, fs::copy_options::overwrite_existing, ec);
    if (ec) return Report("copy", ec), false;
    fs::last_write_time(to / name, file.time, ec);
  }
  return true;
}

// Keeps the 10 newest, then one per hour up to 24 more, then one per day up to 30 more.
void Thin(int slot, const std::string& made) {
  const std::vector<std::string> names = Backups(slot);
  std::string hour, day;
  int hours = 0, days = 0;
  for (size_t i = 0; i < names.size(); ++i) {
    const std::string this_hour = names[i].substr(0, 11), this_day = names[i].substr(0, 8);
    bool keep = i < 10 || names[i] == made;
    if (!keep && hours < 24 && this_hour != hour) keep = true, ++hours;
    if (!keep && days < 30 && this_day != day) keep = true, ++days;
    if (keep) {
      hour = this_hour;
      day = this_day;
      continue;
    }
    std::error_code ec;
    fs::remove_all(BackupFolder(slot) / names[i], ec);
  }
}

// Copies the live save unless the newest backup is the same. False: try again later.
bool BackUp(int slot) {
  const State live = Look(Root());
  if (live.empty()) return true;
  const std::vector<std::string> names = Backups(slot);
  const fs::path folder = BackupFolder(slot), newest = names.empty() ? fs::path() : folder / names.front();
  const State last = names.empty() ? State() : Look(newest);
  if (last == live) return true;

  std::time_t now = std::time(nullptr);
  std::string name;
  do {  // two in one second
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char text[32];
    std::strftime(text, sizeof(text), "%Y%m%d-%H%M%S", &utc);
    name = text;
    ++now;
  } while (std::find(names.begin(), names.end(), name) != names.end());

  const fs::path unfinished = folder / "unfinished";
  std::error_code ec;
  fs::remove_all(unfinished, ec);
  // The game may have written meanwhile: then this copy is not one state.
  if (!Copy(Root(), unfinished, live, newest, last) || Look(Root()) != live) {
    fs::remove_all(unfinished, ec);
    return false;
  }
  fs::rename(unfinished, folder / name, ec);
  if (ec) return Report("backup", ec), false;
  Thin(slot, name);
  return true;
}

bool Move(const fs::path& from, const fs::path& to) {
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  fs::rename(from, to, ec);
  if (ec) Report("move", ec);
  return !ec;
}

bool WriteActive(const std::string& text) {
  std::error_code ec;
  fs::create_directories(Root() / "slots", ec);
  std::ofstream file(Root() / "slots" / "active.txt", std::ios::trunc);
  file << text << '\n';
  return bool(file.flush());
}

// Moves the live save into its slot's folder and the new slot's here. active.txt names both while
// this runs ("1 3"), so a start after a crash continues: a part that is already in the old slot's
// folder (an empty folder when the slot had none) has been moved.
bool ChangeSlot(int from, int to) {
  if (!WriteActive(std::to_string(from) + " " + std::to_string(to))) return false;
  std::error_code ec;
  for (const char* part : kParts) {
    const fs::path live = Root() / part, away = SlotFolder(from) / part, next = SlotFolder(to) / part;
    if (!fs::exists(away, ec)) {
      if (fs::exists(live, ec)) {
        if (!Move(live, away)) return false;
      } else if (fs::create_directories(away, ec); ec) {
        return Report("folder", ec), false;
      }
    }
    if (!fs::exists(live, ec) && fs::exists(next, ec) && !Move(next, live)) return false;
  }
  if (!WriteActive(std::to_string(to))) return false;
  fs::remove_all(SlotFolder(to), ec);
  return true;
}

// Puts a backup in place of the live save, which has just been backed up.
void Restore(int slot) {
  const fs::path folder = BackupFolder(slot), request = folder / "restore.txt", ready = folder / "ready", old = folder / "old";
  std::string name;
  if (!(std::ifstream(request) >> name)) return;
  std::error_code ec;
  const State files = Look(folder / name);
  fs::remove_all(ready, ec);
  fs::remove_all(old, ec);
  bool done = !files.empty() && Copy(folder / name, ready, files, {}, {});
  for (const char* part : kParts) {
    if (!done) break;
    if (fs::exists(Root() / part, ec)) done = Move(Root() / part, old / part);
    if (done && fs::exists(ready / part, ec)) done = Move(ready / part, Root() / part);
  }
  if (!done) {  // what was there comes back
    std::fprintf(stderr, "saves: %s was not restored\n", name.c_str());
    for (const char* part : kParts) {
      if (!fs::exists(old / part, ec)) continue;
      fs::remove_all(Root() / part, ec);
      Move(old / part, Root() / part);
    }
  }
  fs::remove(request, ec);
  fs::remove_all(ready, ec);
  fs::remove_all(old, ec);
}

void Watch(std::stop_token stop, int slot) {
  State backed_up = Look(Root()), seen = backed_up;
  Clock::time_point changed = Clock::now();
  while (!stop.stop_requested()) {
    for (int i = 0; i < 10 && !stop.stop_requested(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (!GetFromdustSettings().auto_backup.Get()) continue;
    State now = Look(Root());
    if (now != seen) {
      seen = std::move(now);
      changed = Clock::now();
    } else if (seen != backed_up && Clock::now() - changed > std::chrono::seconds(3) && BackUp(slot)) {
      backed_up = seen;
    }
  }
}

}  // namespace

void StartFromdustSaves() {
  StopFromdustSaves();
  int slot = ActiveSlot(), next = 0;
  {  // a change of slot that was cut short
    std::ifstream file(Root() / "slots" / "active.txt");
    if (int from = 0; file >> from >> next && next >= 1 && next <= kSlots && !ChangeSlot(slot, next)) return;
    if (next) slot = next;
  }
  const int wanted = GetFromdustSettings().save_slot.Get();
  std::error_code ec;
  const bool restore = fs::exists(BackupFolder(slot) / "restore.txt", ec);
  const bool backed_up = !GetFromdustSettings().auto_backup.Get() && !restore ? true : BackUp(slot);
  if (restore && backed_up) Restore(slot);
  if (wanted != slot && ChangeSlot(slot, wanted)) slot = wanted;
  g_watch = std::jthread(Watch, slot);
}

void StopFromdustSaves() {
  if (!g_watch.joinable()) return;
  g_watch = {};
  if (GetFromdustSettings().auto_backup.Get()) BackUp(ActiveSlot());
}
