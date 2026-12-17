#include "Converter/Ps3Converter.hpp"
namespace emerald::converter {
ConvertResult Ps3Converter::convert(const std::filesystem::path &,
                                    const std::filesystem::path &) const {
  return {.ok = false, .error = "WIP"};
}

const char *Ps3Converter::name() const { return "PS3"; }
} // namespace emerald::converter
