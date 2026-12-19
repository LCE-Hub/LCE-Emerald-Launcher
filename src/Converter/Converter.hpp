#pragma once
#include <filesystem>
#include <string>
namespace emerald::converter {
struct ConvertResult {
  bool ok = false;
  std::string error;
};

class ConversionProgress {
public:
  virtual ~ConversionProgress() = default;
  virtual void report(double fraction) = 0;
};

class WorldConverter {
public:
  virtual ~WorldConverter() = default;
  virtual ConvertResult convert(const std::filesystem::path &source,
                                const std::filesystem::path &destination) const = 0;
  virtual ConvertResult convert(const std::filesystem::path &source,
                                const std::filesystem::path &destination,
                                ConversionProgress *progress) const {
    (void)progress;
    return convert(source, destination);
  }
  virtual const char *name() const = 0;
};

ConvertResult convert_world(const std::filesystem::path &source,
                            const std::filesystem::path &destination,
                            const WorldConverter &converter);

} // namespace emerald::converter
