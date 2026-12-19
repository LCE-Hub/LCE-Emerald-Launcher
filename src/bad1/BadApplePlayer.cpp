#include "bad1/BadApplePlayer.hpp"
#include "Core/Log.hpp"
#include <algorithm>
namespace emerald::badapple {
Player::~Player() {
  if (texture_ != nullptr) {
    SDL_DestroyTexture(texture_);
    texture_ = nullptr;
  }
}

bool Player::start(SDL_Renderer *renderer, const std::filesystem::path &path) {
  stop(renderer);
  looped_ = false;
  try {
    decoder_ = std::make_unique<bad1::Decoder>(path);
    const auto &info = decoder_->info();
    width_ = info.width;
    height_ = info.height;
    frame_count_ = info.frame_count;
    frame_ms_ = 1000.0 * static_cast<double>(info.fps_den) /
                static_cast<double>(info.fps_num);
    texture_ = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                 SDL_TEXTUREACCESS_STREAMING,
                                 static_cast<int>(width_),
                                 static_cast<int>(height_));
    if (texture_ == nullptr) {
      core::error(std::string{"badapple: SDL_CreateTexture failed: "} +
                  SDL_GetError());
      decoder_.reset();
      return false;
    }
    SDL_SetTextureScaleMode(texture_, SDL_SCALEMODE_NEAREST);
    pixels_.assign(static_cast<size_t>(width_) * height_, 0xFF000000u);
    frame_ = 0;
    if (!decode_frame(0)) {
      stop(renderer);
      return false;
    }
    next_frame_at_ =
        std::chrono::steady_clock::now() +
        std::chrono::microseconds(static_cast<int64_t>(frame_ms_ * 1000.0));
    active_ = true;
    return true;
  } catch (const std::exception &ex) {
    core::error(std::string{"badapple: "} + ex.what());
    stop(renderer);
    return false;
  }
}

void Player::stop(SDL_Renderer *renderer) {
  (void)renderer;
  if (texture_ != nullptr) {
    SDL_DestroyTexture(texture_);
    texture_ = nullptr;
  }
  decoder_.reset();
  gray_.clear();
  pixels_.clear();
  frame_ = 0;
  frame_count_ = 0;
  frame_ms_ = 0.0;
  width_ = 0;
  height_ = 0;
  active_ = false;
  looped_ = false;
}

bool Player::active() const { return active_; }
bool Player::decode_frame(uint32_t n) {
  if (!decoder_ || n >= frame_count_) {
    return false;
  }
  bool ok = false;
  if (n == 0) {
    ok = decoder_->seek(0, gray_);
  } else if (frame_ == n) {
    ok = decoder_->next(gray_);
  } else {
    ok = decoder_->seek(n, gray_);
  }
  if (!ok) {
    return false;
  }
  const size_t count = gray_.size();
  if (pixels_.size() != count) {
    pixels_.assign(count, 0xFF000000u);
  }
  for (size_t i = 0; i < count; ++i) {
    const uint32_t g = gray_[i];
    pixels_[i] = 0xFF000000u | (g << 16) | (g << 8) | g;
  }
  SDL_UpdateTexture(texture_, nullptr, pixels_.data(),
                    static_cast<int>(width_ * sizeof(uint32_t)));
  frame_ = n + 1;
  return true;
}

void Player::update() {
  if (!active_ || !decoder_) {
    return;
  }
  auto now = std::chrono::steady_clock::now();
  int steps = 0;
  while (now >= next_frame_at_ && steps < 4) {
    uint32_t next = (frame_ >= frame_count_) ? 0 : frame_;
    if (next == 0 && frame_ >= frame_count_) {
      looped_ = true;
    }
    if (!decode_frame(next)) {
      active_ = false;
      return;
    }
    next_frame_at_ +=
        std::chrono::microseconds(static_cast<int64_t>(frame_ms_ * 1000.0));
    ++steps;
    now = std::chrono::steady_clock::now();
  }
  if (now > next_frame_at_ + std::chrono::milliseconds(500)) {
    next_frame_at_ = now;
  }
}

bool Player::consume_looped() {
  if (!looped_) {
    return false;
  }
  looped_ = false;
  return true;
}

void Player::draw(SDL_Renderer *renderer) const {
  if (!active_ || texture_ == nullptr) {
    return;
  }
  int w = 1280;
  int h = 720;
  int out_w = 0;
  int out_h = 0;
  SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
  if (SDL_GetRenderLogicalPresentation(renderer, &out_w, &out_h, &mode) &&
      out_w > 0 && out_h > 0) {
    w = out_w;
    h = out_h;
  }
  SDL_FRect dst{0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h)};
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
  SDL_RenderClear(renderer);
  SDL_RenderTexture(renderer, texture_, nullptr, &dst);
}
} // namespace emerald::badapple
