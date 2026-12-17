#pragma once
#include <filesystem>
#include <string>
namespace emerald::converter {
struct ConvertResult {
  bool ok = false;
  std::string error;
};

class WorldConverter {
public:
  virtual ~WorldConverter() = default;
  virtual ConvertResult convert(const std::filesystem::path &source,
                                const std::filesystem::path &destination) const = 0;
  virtual const char *name() const = 0;
};

ConvertResult convert_world(const std::filesystem::path &source,
                            const std::filesystem::path &destination,
                            const WorldConverter &converter);

} // namespace emerald::converter
