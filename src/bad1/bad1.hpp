#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
namespace bad1 {
struct Info { uint32_t width=0, height=0, fps_num=30, fps_den=1, frame_count=0, key_interval=120; };
class Encoder {
public:
    Encoder(const std::filesystem::path& output, Info info);
    void add_frame(const uint8_t* grayscale);
    void finish();
    uint64_t keyframe_payload_bytes() const { return keyframe_payload_bytes_; }
    uint64_t delta_payload_bytes() const { return delta_payload_bytes_; }
    ~Encoder();
private:
    std::ofstream out_;
    Info info_;
    std::vector<uint8_t> previous_;
    std::vector<uint64_t> key_offsets_;
    uint32_t written_=0;
    uint64_t keyframe_payload_bytes_=0;
    uint64_t delta_payload_bytes_=0;
    bool finished_=false;
};

class Decoder {
public:
    explicit Decoder(const std::filesystem::path& path);
    const Info& info() const { return info_; }
    bool seek(uint32_t n, std::vector<uint8_t>& grayscale);
    bool next(std::vector<uint8_t>& grayscale);
private:
    std::ifstream in_;
    Info info_;
    std::vector<uint64_t> key_offsets_;
    std::vector<uint8_t> packed_;
    uint32_t next_frame_=0;
    uint32_t decoded_frame_=UINT32_MAX;
    bool have_decoded_=false;
    bool decode_one(uint32_t frame);
    void decode_record(uint32_t frame);
    void unpack_grayscale(std::vector<uint8_t>& out) const;
};
}
