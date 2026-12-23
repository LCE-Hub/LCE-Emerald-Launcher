#pragma once
#include "Converter/Converter.hpp"
#include "Converter/JavaConverter.hpp"
#include <je2be/lce/options.hpp>
#include <je2be/lce/progress.hpp>
#include <je2be/status.hpp>
#include <mcfile/file.hpp>
#include <algorithm>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>
namespace emerald::converter::consoleworld {
class TempDirectory {
public:
  explicit TempDirectory(std::filesystem::path path) : path_(std::move(path)) {}
  ~TempDirectory() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }
  TempDirectory(const TempDirectory &) = delete;
  TempDirectory &operator=(const TempDirectory &) = delete;
  const std::filesystem::path &path() const { return path_; }

private:
  std::filesystem::path path_;
};

class ProgressAdapter final : public je2be::lce::Progress {
public:
  explicit ProgressAdapter(converter::ConversionProgress *progress) : progress_(progress) {}
  bool report(je2be::Rational<std::uint64_t> const &value) override {
    if (progress_) {
      progress_->report(std::clamp(value.toD() * 0.8, 0.0, 1.0));
    }
    return true;
  }

private:
  converter::ConversionProgress *progress_;
};

class JavaProgressAdapter final : public converter::ConversionProgress {
public:
  explicit JavaProgressAdapter(converter::ConversionProgress *progress) : progress_(progress) {}
  void report(double fraction) override {
    if (progress_) {
      progress_->report(std::clamp(0.8 + std::clamp(fraction, 0.0, 1.0) * 0.2, 0.0, 1.0));
    }
  }

private:
  converter::ConversionProgress *progress_;
};

inline std::string world_name(const std::filesystem::path &source) {
  std::string name = source.filename().string();
  for (char &character : name) {
    const bool allowed =
        (character >= 'a' && character <= 'z') ||
        (character >= 'A' && character <= 'Z') ||
        (character >= '0' && character <= '9') || character == '_' ||
        character == '-' || character == ' ';
    if (!allowed) {
      character = '_';
    }
  }
  if (name.size() > 64) {
    name.resize(64);
  }
  return name.empty() ? std::string("ImportedWorld") : name;
}

inline std::string status_error(const je2be::Status &status) {
  if (const auto error = status.error()) {
    if (!error->fWhat.empty()) {
      return error->fWhat;
    }
    if (!error->fTrace.empty()) {
      const auto &where = error->fTrace.front();
      return "Conversion failed at " + where.fFile + ":" + std::to_string(where.fLine);
    }
  }
  return "Conversion failed";
}

template <typename Run>
ConvertResult convert_world(const std::filesystem::path &source,
                            const std::filesystem::path &destination,
                            Run &&run,
                            converter::ConversionProgress *progress = nullptr) {
  if (source.empty()) {
    return {.ok = false, .error = "No source path provided"};
  }
  if (destination.empty()) {
    return {.ok = false, .error = "No destination path provided"};
  }
  std::error_code ec;
  if (!std::filesystem::exists(source, ec)) {
    return {.ok = false, .error = "Source path does not exist"};
  }
  auto temp = mcfile::File::CreateTempDir(std::filesystem::temp_directory_path());
  if (!temp) {
    return {.ok = false, .error = "Failed to create temporary directory"};
  }
  TempDirectory guard(*temp);
  auto java_world = guard.path() / "java";
  std::filesystem::create_directories(java_world, ec);
  if (ec) {
    return {.ok = false, .error = "Failed to create temporary world directory"};
  }
  je2be::lce::Options options;
  options.fTempDirectory = guard.path();
  options.fSkipEmptyRegions = true;
  options.fSkipPostProcess = true;
  ProgressAdapter adapter(progress);
  auto status = run(source, java_world,
                    std::max(1u, std::thread::hardware_concurrency()), options,
                    progress ? static_cast<je2be::lce::Progress *>(&adapter)
                             : nullptr);
  if (!status.ok()) {
    return {.ok = false, .error = status_error(status)};
  }
  JavaProgressAdapter javaAdapter(progress);
  return JavaConverter{}.convert(
      java_world, destination / world_name(source) / "saveData.ms",
      progress ? static_cast<converter::ConversionProgress *>(&javaAdapter)
               : nullptr);
}
} // namespace emerald::converter::consoleworld
