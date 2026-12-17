#include "Converter/X360Converter.hpp"
namespace emerald::converter {
ConvertResult X360Converter::convert(const std::filesystem::path &,
                                     const std::filesystem::path &) const {
  return {.ok = false, .error = "WIP"};
}

const char *X360Converter::name() const { return "Xbox 360"; }
} // namespace emerald::converter
