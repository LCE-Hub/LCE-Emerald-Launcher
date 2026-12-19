#pragma once
#include "Converter/Converter.hpp"
namespace emerald::converter {
class JavaConverter : public WorldConverter {
public:
  using WorldConverter::convert;
  ConvertResult convert(const std::filesystem::path &source,
                        const std::filesystem::path &destination) const override;
  ConvertResult convert(const std::filesystem::path &source,
                        const std::filesystem::path &destination,
                        ConversionProgress *progress) const override;
  const char *name() const override;
};

} // namespace emerald::converter
