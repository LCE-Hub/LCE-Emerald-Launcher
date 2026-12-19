#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace emerald::platform {
enum class BridgeAction {
  Play,
  OpenContainer,
  OpenSettings,
  SwitchProton,
  InstallDriver,
  SetAudioBackend,
};

bool android_bridge_start(const std::filesystem::path &instance_path,
                          BridgeAction action,
                          const std::vector<std::string> &extra_args = {});
bool android_open_directory(const std::filesystem::path &path);
void android_prepare_runtime_files();
std::uint32_t deeplink_event_type();
void queue_deeplink(std::string_view url);
std::vector<std::string> take_deeplinks();
bool android_pick_folder();
std::optional<std::string> take_folder_pick();
std::optional<std::vector<std::uint8_t>> read_uri_bytes(std::string_view uri);
std::optional<std::filesystem::path> materialize_uri_to_temp_file(
    std::string_view uri, const std::filesystem::path &temp_dir,
    std::string_view filename_hint);
} // namespace emerald::platform
