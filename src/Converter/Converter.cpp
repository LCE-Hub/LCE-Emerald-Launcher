#include "Converter/Converter.hpp"
namespace emerald::converter {
ConvertResult convert_world(const std::filesystem::path &source,
                            const std::filesystem::path &destination,
                            const WorldConverter &converter) {
  return converter.convert(source, destination);
}
} // namespace emerald::converter
