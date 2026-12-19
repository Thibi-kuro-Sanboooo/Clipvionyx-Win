#pragma once
#include "media.hpp"
#include "backup_generations.hpp"
namespace clipvionyx {
bool ocrAvailable(bool);
std::wstring recognize(const Image &, bool);
Image transform(const Image &, int, const std::wstring &);
std::wstring colorText(std::wstring);
bool dragOut(HWND, const Payload &);
bool startup(bool enable, bool modify);
struct BackupGeneration {std::wstring name; std::int64_t time; std::uint64_t bytes; bool available;};
std::vector<BackupGeneration> backupGenerations(const fs::path& base);
generations::Policy loadBackupPolicy(const fs::path& base);
void backupData(const fs::path &, bool, const std::wstring& selected={});
std::optional<Image> region(HWND, bool);
} // namespace clipvionyx
