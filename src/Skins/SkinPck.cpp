#include "Skins/SkinPck.hpp"
#include <algorithm>
#include <cstring>
namespace emerald::skins {
namespace {
void put_u32(std::vector<std::uint8_t> &out, std::uint64_t offset, bool little,
             std::uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    const int shift = little ? i * 8 : (3 - i) * 8;
    out[offset + static_cast<std::size_t>(i)] =
        static_cast<std::uint8_t>((value >> shift) & 0xFFU);
  }
}

void put_u16_str(std::vector<std::uint8_t> &out, std::uint64_t offset,
                 bool little, const std::string &text) {
  for (std::size_t i = 0; i < text.size(); ++i) {
    const std::uint16_t unit = static_cast<std::uint8_t>(text[i]);
    if (little) {
      out[offset + i * 2] = static_cast<std::uint8_t>(unit & 0xFFU);
      out[offset + i * 2 + 1] = static_cast<std::uint8_t>((unit >> 8) & 0xFFU);
    } else {
      out[offset + i * 2] = static_cast<std::uint8_t>((unit >> 8) & 0xFFU);
      out[offset + i * 2 + 1] = static_cast<std::uint8_t>(unit & 0xFFU);
    }
  }
}

std::size_t length_of(const std::string &text) {
  return sizeof(std::uint32_t) + sizeof(std::uint32_t) + text.size() * 2 +
         sizeof(std::uint32_t);
}

bool read_u32(const std::vector<std::uint8_t> &data, std::size_t offset,
              bool little, std::uint32_t &value) {
  if (offset + 4 > data.size()) {
    return false;
  }
  value = 0;
  for (int i = 0; i < 4; ++i) {
    const int shift = little ? i * 8 : (3 - i) * 8;
    value |= static_cast<std::uint32_t>(data[offset + static_cast<std::size_t>(i)])
             << shift;
  }
  return true;
}

bool read_u16_str(const std::vector<std::uint8_t> &data, std::size_t offset,
                  std::size_t length, bool little, std::string &value) {
  if (offset + length * 2 > data.size()) {
    return false;
  }
  value.clear();
  value.reserve(length);
  for (std::size_t i = 0; i < length; ++i) {
    const std::uint8_t lo = data[offset + i * 2];
    const std::uint8_t hi = data[offset + i * 2 + 1];
    const std::uint16_t unit =
        little ? static_cast<std::uint16_t>(lo | (static_cast<std::uint16_t>(hi) << 8))
               : static_cast<std::uint16_t>(hi | (static_cast<std::uint16_t>(lo) << 8));
    value.push_back(static_cast<char>(unit <= 0xFF ? unit : '?'));
  }
  return true;
}
} // namespace

std::vector<std::uint8_t> serialize_pck(const PckFile &pck) {
  const bool little = pck.endianness == "little";
  std::uint64_t total_size = 4 + 4;
  std::vector<std::string> property_set;
  const auto push_unique_property = [&property_set](const std::string &key) {
    for (const std::string &existing : property_set) {
      if (existing == key) {
        return;
      }
    }
    property_set.push_back(key);
  };
  if (pck.xml_support) {
    push_unique_property("XMLVERSION");
  }
  for (const PckAsset &file : pck.files) {
    for (const PckProperty &property : file.properties) {
      push_unique_property(property.key);
    }
  }
  for (const std::string &property : property_set) {
    total_size += length_of(property);
  }
  if (pck.xml_support) {
    total_size += 4;
  }
  total_size += 4;
  for (const PckAsset &file : pck.files) {
    total_size += 4 + 4 + 4 + file.path.size() * 2 + 4;
  }
  for (const PckAsset &file : pck.files) {
    total_size += 4;
    for (const PckProperty &property : file.properties) {
      total_size += length_of(property.value);
    }
    total_size += file.data.size();
  }

  std::vector<std::uint8_t> buffer(total_size, 0);
  std::uint64_t offset = 0;
  put_u32(buffer, offset, little, pck.version);
  offset += 4;
  put_u32(buffer, offset, little,
          static_cast<std::uint32_t>(property_set.size()));
  offset += 4;
  for (std::size_t index = 0; index < property_set.size(); ++index) {
    put_u32(buffer, offset, little, static_cast<std::uint32_t>(index));
    offset += 4;
    const std::string &property = property_set[index];
    put_u32(buffer, offset, little, static_cast<std::uint32_t>(property.size()));
    offset += 4;
    put_u16_str(buffer, offset, little, property);
    offset += property.size() * 2;
    put_u32(buffer, offset, little, 0);
    offset += 4;
  }
  if (pck.xml_support) {
    put_u32(buffer, offset, little, 3);
    offset += 4;
  }
  put_u32(buffer, offset, little, static_cast<std::uint32_t>(pck.files.size()));
  offset += 4;
  for (const PckAsset &file : pck.files) {
    put_u32(buffer, offset, little, static_cast<std::uint32_t>(file.data.size()));
    offset += 4;
    put_u32(buffer, offset, little, static_cast<std::uint32_t>(file.type));
    offset += 4;
    put_u32(buffer, offset, little, static_cast<std::uint32_t>(file.path.size()));
    offset += 4;
    put_u16_str(buffer, offset, little, file.path);
    offset += file.path.size() * 2;
    put_u32(buffer, offset, little, 0);
    offset += 4;
  }
  for (const PckAsset &file : pck.files) {
    put_u32(buffer, offset, little,
            static_cast<std::uint32_t>(file.properties.size()));
    offset += 4;
    for (const PckProperty &property : file.properties) {
      for (std::size_t index = 0; index < property_set.size(); ++index) {
        if (property_set[index] == property.key) {
          put_u32(buffer, offset, little, static_cast<std::uint32_t>(index));
          break;
        }
      }
      offset += 4;
      const std::string &value = property.value;
      put_u32(buffer, offset, little, static_cast<std::uint32_t>(value.size()));
      offset += 4;
      put_u16_str(buffer, offset, little, value);
      offset += value.size() * 2;
      put_u32(buffer, offset, little, 0);
      offset += 4;
    }
    if (!file.data.empty()) {
      std::memcpy(buffer.data() + offset, file.data.data(), file.data.size());
    }
    offset += file.data.size();
  }
  return buffer;
}

std::optional<PckFile> parse_pck(const std::vector<std::uint8_t> &data) {
  if (data.size() < 8) {
    return std::nullopt;
  }
  std::size_t offset = 0;
  std::uint32_t version = 0;
  bool little = true;
  if (!read_u32(data, offset, true, version)) {
    return std::nullopt;
  }
  if (version > 3) {
    if (!read_u32(data, offset, false, version)) {
      return std::nullopt;
    }
    little = false;
  }
  offset += 4;
  if (version > 3) {
    return std::nullopt;
  }
  std::uint32_t property_count = 0;
  if (!read_u32(data, offset, little, property_count)) {
    return std::nullopt;
  }
  offset += 4;
  PckFile pck;
  pck.version = version;
  pck.endianness = little ? "little" : "big";
  for (std::uint32_t i = 0; i < property_count; ++i) {
    std::uint32_t property_index = 0;
    std::uint32_t string_length = 0;
    std::string property;
    if (!read_u32(data, offset, little, property_index) ||
        !read_u32(data, offset + 4, little, string_length)) {
      return std::nullopt;
    }
    offset += 8;
    if (!read_u16_str(data, offset, string_length, little, property)) {
      return std::nullopt;
    }
    offset += static_cast<std::size_t>(string_length) * 2;
    std::uint32_t terminator = 0;
    if (!read_u32(data, offset, little, terminator)) {
      return std::nullopt;
    }
    offset += 4;
    (void)property_index;
    (void)terminator;
    pck.properties.push_back(property);
  }
  pck.xml_support =
      std::find(pck.properties.begin(), pck.properties.end(), "XMLVERSION") !=
      pck.properties.end();
  if (pck.xml_support) {
    std::uint32_t xml_version = 0;
    if (!read_u32(data, offset, little, xml_version)) {
      return std::nullopt;
    }
    offset += 4;
    (void)xml_version;
  }
  std::uint32_t file_count = 0;
  if (!read_u32(data, offset, little, file_count)) {
    return std::nullopt;
  }
  offset += 4;
  struct FileInfo {
    std::uint32_t size = 0;
    std::uint32_t type = 0;
    std::string path;
  };
  std::vector<FileInfo> infos;
  infos.reserve(file_count);
  for (std::uint32_t i = 0; i < file_count; ++i) {
    FileInfo info;
    std::uint32_t path_length = 0;
    if (!read_u32(data, offset, little, info.size) ||
        !read_u32(data, offset + 4, little, info.type) ||
        !read_u32(data, offset + 8, little, path_length)) {
      return std::nullopt;
    }
    offset += 12;
    if (!read_u16_str(data, offset, path_length, little, info.path)) {
      return std::nullopt;
    }
    offset += static_cast<std::size_t>(path_length) * 2;
    std::uint32_t terminator = 0;
    if (!read_u32(data, offset, little, terminator)) {
      return std::nullopt;
    }
    offset += 4;
    (void)terminator;
    std::replace(info.path.begin(), info.path.end(), '\\', '/');
    infos.push_back(std::move(info));
  }
  for (std::size_t file_index = 0; file_index < infos.size(); ++file_index) {
    const FileInfo &info = infos[file_index];
    std::uint32_t asset_property_count = 0;
    if (!read_u32(data, offset, little, asset_property_count)) {
      return std::nullopt;
    }
    offset += 4;
    PckAsset asset;
    asset.id = std::to_string(file_index);
    asset.path = info.path;
    asset.type = static_cast<PckAssetType>(info.type);
    asset.size = info.size;
    for (std::uint32_t j = 0; j < asset_property_count; ++j) {
      std::uint32_t prop_index = 0;
      std::uint32_t value_length = 0;
      std::string value;
      if (!read_u32(data, offset, little, prop_index) ||
          !read_u32(data, offset + 4, little, value_length)) {
        return std::nullopt;
      }
      offset += 8;
      if (!read_u16_str(data, offset, value_length, little, value)) {
        return std::nullopt;
      }
      offset += static_cast<std::size_t>(value_length) * 2;
      std::uint32_t terminator = 0;
      if (!read_u32(data, offset, little, terminator)) {
        return std::nullopt;
      }
      offset += 4;
      (void)terminator;
      PckProperty property;
      if (prop_index < pck.properties.size()) {
        property.key = pck.properties[prop_index];
      } else {
        property.key = std::to_string(prop_index);
      }
      property.value = value;
      asset.properties.push_back(std::move(property));
    }
    if (offset + info.size > data.size()) {
      return std::nullopt;
    }
    asset.data.assign(data.begin() + static_cast<std::ptrdiff_t>(offset),
                      data.begin() + static_cast<std::ptrdiff_t>(offset + info.size));
    offset += info.size;
    pck.files.push_back(std::move(asset));
  }
  return pck;
}
} // namespace emerald::skins
