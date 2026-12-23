#include "Core/Log.hpp"
#include "Core/Paths.hpp"
#include "Migration/WebviewStorage.hpp"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <leveldb/db.h>
#include <leveldb/options.h>
#include <system_error>
namespace emerald::migration {
namespace {
void append_utf8(std::string &output, char32_t codepoint) {
  if (codepoint <= 0x7F) {
    output.push_back(static_cast<char>(codepoint));
  } else if (codepoint <= 0x7FF) {
    output.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
    output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  } else if (codepoint <= 0xFFFF) {
    output.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
    output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
    output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  } else {
    output.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
    output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
    output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
    output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  }
}

std::string decode_utf16le_bytes(const std::uint8_t *data, std::size_t size) {
  std::string output;
  for (std::size_t i = 0; i + 1 < size; i += 2) {
    const std::uint16_t unit = static_cast<std::uint16_t>(data[i]) |
                               (static_cast<std::uint16_t>(data[i + 1]) << 8U);
    if (unit == 0) {
      break;
    }
    if (unit >= 0xD800 && unit <= 0xDBFF && i + 3 < size) {
      const std::uint16_t next = static_cast<std::uint16_t>(data[i + 2]) |
                                 (static_cast<std::uint16_t>(data[i + 3]) << 8U);
      if (next >= 0xDC00 && next <= 0xDFFF) {
        const std::uint32_t codepoint =
            0x10000U + ((static_cast<std::uint32_t>(unit) - 0xD800U) << 10U) +
            (static_cast<std::uint32_t>(next) - 0xDC00U);
        append_utf8(output, static_cast<char32_t>(codepoint));
        i += 2;
        continue;
      }
    }
    append_utf8(output, static_cast<char32_t>(unit));
  }
  return output;
}

std::string decode_chrome_string(const std::string &raw) {
  if (raw.empty()) {
    return {};
  }
  const auto *data = reinterpret_cast<const std::uint8_t *>(raw.data());
  const std::size_t size = raw.size();
  if (data[0] == 0x00) {
    return decode_utf16le_bytes(data + 1, size - 1);
  }
  if (data[0] == 0x01) {
    return std::string(raw.data() + 1, raw.size() - 1);
  }
  return {};
}

std::filesystem::path copy_to_temp(const std::filesystem::path &source) {
  std::error_code error;
  const std::filesystem::path temp =
      std::filesystem::temp_directory_path() / "emerald-leveldb-migration";
  std::filesystem::remove_all(temp, error);
  std::filesystem::create_directories(temp, error);
  for (const auto &entry : std::filesystem::directory_iterator(source, error)) {
    if (error || !entry.is_regular_file(error)) {
      continue;
    }
    std::filesystem::copy_file(entry.path(), temp / entry.path().filename(),
                               std::filesystem::copy_options::overwrite_existing,
                               error);
    error.clear();
  }
  return temp;
}

void read_from_db(const std::filesystem::path &path,
                  std::vector<StorageEntry> &entries) {
  leveldb::DB *db = nullptr;
  leveldb::Options options;
  options.create_if_missing = false;
  leveldb::Status status = leveldb::DB::Open(options, path.string(), &db);
  if (!status.ok()) {
    core::warn("migration: failed to open leveldb: " + status.ToString());
    return;
  }

  leveldb::Iterator *it = db->NewIterator(leveldb::ReadOptions());
  for (it->SeekToFirst(); it->Valid(); it->Next()) {
    const std::string key = it->key().ToString();
    const std::string value = it->value().ToString();
    if (key.rfind("META:", 0) == 0) {
      continue;
    }
    if (key.empty() || key[0] != '_') {
      continue;
    }
    const std::size_t sep = key.find('\0', 1);
    if (sep == std::string::npos || sep + 1 >= key.size()) {
      continue;
    }
    const std::string script_key = decode_chrome_string(key.substr(sep + 1));
    if (script_key.empty()) {
      continue;
    }
    const bool keep = script_key == "i18nextLng" || script_key == "discord-rpc" ||
                      script_key.rfind("lce-", 0) == 0;
    if (!keep) {
      continue;
    }
    const std::string decoded = decode_chrome_string(value);
    if (decoded.empty()) {
      continue;
    }
    auto existing = std::find_if(entries.begin(), entries.end(),
                                 [&](const StorageEntry &entry) { return entry.key == script_key; });
    if (existing == entries.end()) {
      entries.push_back(StorageEntry{script_key, decoded});
    } else {
      existing->raw = decoded;
    }
  }
  if (!it->status().ok()) {
    core::warn("migration: leveldb iteration error: " + it->status().ToString());
  }
  delete it;
  delete db;
}
}

std::vector<std::filesystem::path> launcher_storage_files() {
  std::vector<std::filesystem::path> files;
  const std::filesystem::path directory = core::app_data_dir() / "EBWebView" /
                                          "Default" / "Local Storage" /
                                          "leveldb";
  std::error_code error;
  if (std::filesystem::is_directory(directory, error)) {
    files.push_back(directory);
  }
  return files;
}

std::vector<StorageEntry> read_launcher_local_storage() {
  std::vector<StorageEntry> entries;
  const std::filesystem::path directory = core::app_data_dir() / "EBWebView" /
                                          "Default" / "Local Storage" /
                                          "leveldb";
  std::error_code error;
  if (!std::filesystem::is_directory(directory, error)) {
    return entries;
  }

  read_from_db(directory, entries);
  if (!entries.empty()) {
    return entries;
  }

  const std::filesystem::path temp = copy_to_temp(directory);
  if (!temp.empty() && std::filesystem::is_directory(temp, error)) {
    read_from_db(temp, entries);
    std::filesystem::remove_all(temp, error);
  }
  return entries;
}

} // namespace emerald::migration
