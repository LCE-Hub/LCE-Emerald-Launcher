#include "Core/EmbeddedAssets.hpp"
#include "Core/Fs.hpp"
#include <string>
namespace emerald::core::embedded {
std::string_view build_id() { return detail::kBuildId; }
bool is_extracted(const std::filesystem::path &root) {
  const std::optional<std::string> marker = read_file(root / ".complete");
  return marker.has_value() && *marker == std::string(build_id());
}

bool extract_to(const std::filesystem::path &root) {
  for (unsigned long long i = 0; i < detail::kFileCount; ++i) {
    const RawFile &file = detail::kFiles[i];
    const char *ptr = file.size == 0
                          ? ""
                          : reinterpret_cast<const char *>(file.data);
    const std::string_view contents(ptr, static_cast<std::size_t>(file.size));
    if (!write_file(root / file.path, contents)) {
      return false;
    }
  }
  return write_file(root / ".complete", build_id());
}
} // namespace emerald::core::embedded
