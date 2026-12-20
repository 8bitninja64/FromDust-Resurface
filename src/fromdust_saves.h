// Save slots and backups (files; src/fromdust_saves.cpp does the work, the menus use this header).
//
// The game's save is two folders under app.user_root: the profile with the overall progress, and
// one file per map. The active slot always lies there, where the game looks for it:
//   slots/<n>/...                    the slots that are not active
//   slots/active.txt                 the active slot (slot 1 without it)
//   backups/slot<n>/<date>-<time>/   copies of slot n, unchanged files hard linked between them
//   backups/slot<n>/restore.txt      the backup to put back at the next start
#pragma once

#include <rex/path_settings.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fromdust_saves {

namespace fs = std::filesystem;

inline constexpr int kSlots = 5;
inline constexpr const char* kParts[] = {"58410A91/profile", "B13EBABEBABEBABE/58410A91"};

inline fs::path Root() { return REX_PATHS().user_root.Get(); }
inline fs::path SlotFolder(int slot) { return Root() / "slots" / std::to_string(slot); }
inline fs::path BackupFolder(int slot) { return Root() / "backups" / ("slot" + std::to_string(slot)); }

inline int ActiveSlot() {
  std::ifstream file(Root() / "slots" / "active.txt");
  int slot = 1;
  return file >> slot && slot >= 1 && slot <= kSlots ? slot : 1;
}

// Backups of a slot, newest first.
inline std::vector<std::string> Backups(int slot) {
  std::vector<std::string> names;
  std::error_code ec;
  for (fs::directory_iterator it(BackupFolder(slot), ec), end; !ec && it != end; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (name.size() == 15 && name[8] == '-' && it->is_directory(ec)) names.push_back(name);
  }
  std::sort(names.rbegin(), names.rend());
  return names;
}

struct MapInfo {
  int maps = 0;    // saved maps
  int latest = 0;  // the one saved last, 1 to 13
};

// The map files in a save: the live one, a slot or a backup.
inline MapInfo Maps(const fs::path& save) {
  MapInfo info;
  fs::file_time_type newest{};
  std::error_code ec;
  for (fs::recursive_directory_iterator it(save / kParts[1], ec), end; !ec && it != end; it.increment(ec)) {
    int map = 0;
    if (std::sscanf(it->path().filename().string().c_str(), "MAP_%d.SAV", &map) != 1) continue;
    const auto time = it->last_write_time(ec);
    ++info.maps;
    if (!info.latest || time > newest) info.latest = map + 1, newest = time;
  }
  return info;
}

inline std::string Describe(const MapInfo& info) {
  if (!info.maps) return "empty";
  return "map " + std::to_string(info.latest) + ", " + std::to_string(info.maps) + (info.maps == 1 ? " map" : " maps");
}

// "20261220-014357" (UTC, so that they sort when the clocks go back) as local time, "Dec 19 20:43".
inline std::string When(const std::string& name) {
  static constexpr const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  std::tm utc{}, local{};
  if (std::sscanf(name.c_str(), "%4d%2d%2d-%2d%2d%2d", &utc.tm_year, &utc.tm_mon, &utc.tm_mday, &utc.tm_hour, &utc.tm_min,
                  &utc.tm_sec) != 6)
    return name;
  utc.tm_year -= 1900;
  utc.tm_mon -= 1;
#ifdef _WIN32
  const std::time_t time = _mkgmtime(&utc);
  if (localtime_s(&local, &time)) return name;
#else
  const std::time_t time = timegm(&utc);
  if (!localtime_r(&time, &local)) return name;
#endif
  char text[32];
  std::snprintf(text, sizeof(text), "%s %d %02d:%02d", kMonths[local.tm_mon], local.tm_mday, local.tm_hour, local.tm_min);
  return text;
}

// Puts this backup back at the next start.
inline bool AskForRestore(int slot, const std::string& name) {
  std::ofstream file(BackupFolder(slot) / "restore.txt", std::ios::trunc);
  file << name << '\n';
  return bool(file.flush());
}

}  // namespace fromdust_saves

// Before the title starts: backs up, changes the slot, restores a backup. Then watches the save.
void StartFromdustSaves();
// After the title has stopped: the last backup.
void StopFromdustSaves();
