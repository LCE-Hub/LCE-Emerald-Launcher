#include "Converter/Ps3Converter.hpp"
#include "Converter/ConsoleWorld.hpp"
#include <je2be/ps3/converter.hpp>
namespace emerald::converter {
ConvertResult Ps3Converter::convert(const std::filesystem::path &source,
                                    const std::filesystem::path &destination) const {
  return convert(source, destination, nullptr);
}

ConvertResult Ps3Converter::convert(const std::filesystem::path &source,
                                    const std::filesystem::path &destination,
                                    ConversionProgress *progress) const {
  return consoleworld::convert_world(source, destination,
                               [](const auto &input, const auto &output,
                                  unsigned int concurrency,
                                  const je2be::lce::Options &options,
                                  je2be::lce::Progress *je2beProgress) {
                                 return je2be::ps3::Converter::Run(
                                     input, output, concurrency, options, je2beProgress);
                               },
                               progress);
}

const char *Ps3Converter::name() const { return "PS3"; }
} // namespace emerald::converter
