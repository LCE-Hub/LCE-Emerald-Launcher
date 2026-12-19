#pragma once
#include "Converter/Converter.hpp"
namespace emerald::converter {
class Ps3Converter : public WorldConverter {
public:
  ConvertResult convert(const std::filesystem::path &source,
                        const std::filesystem::path &destination) const override;
  ConvertResult convert(const std::filesystem::path &source,
                        const std::filesystem::path &destination,
                        ConversionProgress *progress) const override;
  const char *name() const override;
};

} // namespace emerald::converter
