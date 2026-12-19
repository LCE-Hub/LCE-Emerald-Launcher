#include "Converter/X360Converter.hpp"
#include "Converter/ConsoleWorld.hpp"
#include <je2be/xbox360/converter.hpp>
namespace emerald::converter {
ConvertResult X360Converter::convert(const std::filesystem::path &source,
                                     const std::filesystem::path &destination) const {
  return convert(source, destination, nullptr);
}

ConvertResult X360Converter::convert(const std::filesystem::path &source,
                                     const std::filesystem::path &destination,
                                     ConversionProgress *progress) const {
  return consoleworld::convert_world(source, destination,
                               [](const auto &input, const auto &output,
                                  unsigned int concurrency,
                                  const je2be::lce::Options &options,
                                  je2be::lce::Progress *je2beProgress) {
                                 return je2be::xbox360::Converter::Run(
                                     input, output, concurrency, options, je2beProgress);
                               },
                               progress);
}

const char *X360Converter::name() const { return "Xbox 360"; }
} // namespace emerald::converter
