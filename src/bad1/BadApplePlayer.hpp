#pragma once
#include "bad1/bad1.hpp"
#include <SDL3/SDL.h>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>
namespace emerald::badapple {
class Player {
public:
  ~Player();
  bool start(SDL_Renderer *renderer, const std::filesystem::path &path);
  void stop(SDL_Renderer *renderer);
  bool active() const;
  void update();
  void draw(SDL_Renderer *renderer) const;
  bool consume_looped();

private:
  bool decode_frame(uint32_t n);
  std::unique_ptr<bad1::Decoder> decoder_;
  SDL_Texture *texture_ = nullptr;
  std::vector<uint8_t> gray_;
  std::vector<uint32_t> pixels_;
  uint32_t frame_ = 0;
  uint32_t frame_count_ = 0;
  double frame_ms_ = 0.0;
  std::chrono::steady_clock::time_point next_frame_at_{};
  uint32_t width_ = 0;
  uint32_t height_ = 0;
  bool active_ = false;
  bool looped_ = false;
};
} // namespace emerald::badapple
