#pragma once
#include "Converter/Converter.hpp"
namespace emerald::converter {
class JavaConverter : public WorldConverter {
public:
  ConvertResult convert(const std::filesystem::path &source,
                        const std::filesystem::path &destination) const override;
  const char *name() const override;
};

} // namespace emerald::converter
