#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
namespace fs = std::filesystem;
namespace {
struct Asset {
  std::string logical_path;
  std::vector<unsigned char> bytes;
};

std::string escape(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  for (const char ch : text) {
    if (ch == '\\' || ch == '"') {
      out.push_back('\\');
    }
    out.push_back(ch);
  }
  return out;
}

std::uint64_t fnv1a(std::uint64_t hash, const unsigned char *data,
                    std::size_t size) {
  for (std::size_t i = 0; i < size; ++i) {
    hash ^= data[i];
    hash *= 1099511628211ULL;
  }
  return hash;
}

bool read_bytes(const fs::path &path, std::vector<unsigned char> &out) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    return false;
  }
  stream.seekg(0, std::ios::end);
  const std::streamoff size = stream.tellg();
  stream.seekg(0, std::ios::beg);
  if (size > 0) {
    out.resize(static_cast<std::size_t>(size));
    stream.read(reinterpret_cast<char *>(out.data()), size);
  }
  return static_cast<bool>(stream) || stream.eof();
}

std::vector<Asset> collect(const std::string &root_name, const fs::path &dir) {
  std::vector<Asset> assets;
  std::error_code error;
  if (!fs::is_directory(dir)) {
    return assets;
  }
  for (const fs::directory_entry &entry :
       fs::recursive_directory_iterator(dir, error)) {
    if (error || !entry.is_regular_file()) {
      continue;
    }
    const fs::path relative = fs::relative(entry.path(), dir, error);
    if (error) {
      continue;
    }
    Asset asset;
    asset.logical_path = root_name + "/" + relative.generic_string();
    if (!read_bytes(entry.path(), asset.bytes)) {
      std::cerr << "embed: failed to read " << entry.path() << "\n";
      std::exit(1);
    }
    assets.push_back(std::move(asset));
  }
  return assets;
}
} // namespace

int main(int argc, char **argv) {
  if (argc < 2 || ((argc - 2) % 2) != 0) {
    std::cerr << "usage: embed_assets <output.cpp> [<root> <dir>]...\n";
    return 2;
  }
  const fs::path output = argv[1];
  std::vector<Asset> assets;
  for (int i = 2; i + 1 < argc; i += 2) {
    std::vector<Asset> found = collect(argv[i], argv[i + 1]);
    assets.insert(assets.end(), std::make_move_iterator(found.begin()),
                  std::make_move_iterator(found.end()));
  }
  std::sort(assets.begin(), assets.end(), [](const Asset &a, const Asset &b) {
    return a.logical_path < b.logical_path;
  });

  std::uint64_t hash = 1469598103934665603ULL;
  for (const Asset &asset : assets) {
    hash = fnv1a(
        hash,
        reinterpret_cast<const unsigned char *>(asset.logical_path.data()),
        asset.logical_path.size());
    hash = fnv1a(hash, asset.bytes.data(), asset.bytes.size());
  }
  char build_id[17];
  std::snprintf(build_id, sizeof(build_id), "%016llx",
                static_cast<unsigned long long>(hash));

  std::ofstream out(output, std::ios::binary | std::ios::trunc);
  if (!out) {
    std::cerr << "embed: cannot write " << output << "\n";
    return 1;
  }

  out << "//autogen\n";
  out << "#include \"Core/EmbeddedAssets.hpp\"\n\n";
  out << "namespace emerald::core::embedded::detail {\n\n";
  out << "const char kBuildId[] = \"" << build_id << "\";\n\n";
  for (std::size_t index = 0; index < assets.size(); ++index) {
    const Asset &asset = assets[index];
    out << "static const unsigned char d" << index << "[] = {";
    if (!asset.bytes.empty()) {
      out << "\n";
      for (std::size_t i = 0; i < asset.bytes.size(); ++i) {
        if (i % 16 == 0) {
          out << " ";
        }
        out << "0x" << std::hex << std::setw(2) << std::setfill('0')
            << static_cast<unsigned int>(asset.bytes[i]) << std::dec;
        if (i + 1 != asset.bytes.size()) {
          out << ",";
        }
        if (i % 16 == 15 || i + 1 == asset.bytes.size()) {
          out << "\n";
        }
      }
    }
    out << "};\n";
  }

  out << "const unsigned long long kFileCount = " << assets.size() << ";\n\n";
  out << "const RawFile kFiles[] = {\n";
  for (std::size_t index = 0; index < assets.size(); ++index) {
    const Asset &asset = assets[index];
    out << "  {\"" << escape(asset.logical_path) << "\", ";
    if (asset.bytes.empty()) {
      out << "nullptr";
    } else {
      out << "d" << index;
    }
    out << ", " << asset.bytes.size() << "ull},\n";
  }
  out << "};\n\n} // namespace emerald::core::embedded::detail\n";
  out.close();
  std::cout << "embed: " << assets.size() << " files, build " << build_id
            << "\n";
  return 0;
}
