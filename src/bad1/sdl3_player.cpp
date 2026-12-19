#include "bad1.hpp"
#include <SDL3/SDL.h>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <vector>
int main(int argc, char** argv) { //neo: a standalone bad1 player for trying out the bad1 files before committing it into the app
    if (argc != 2) {
        std::cerr << "usage: bad1_sdl3_player FILE.bad1\n";
        return 2;
    }
    try {
        bad1::Decoder dec(argv[1]);
        const auto info = dec.info();
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            std::cerr << "SDL_Init: " << SDL_GetError() << "\n";
            return 1;
        }

        SDL_Window* win = SDL_CreateWindow("BAD1 player", int(info.width), int(info.height), SDL_WINDOW_RESIZABLE);
        if (!win) {
            std::cerr << "SDL_CreateWindow: " << SDL_GetError() << "\n";
            SDL_Quit();
            return 1;
        }

        SDL_Renderer* ren = SDL_CreateRenderer(win, nullptr);
        if (!ren) {
            std::cerr << "SDL_CreateRenderer: " << SDL_GetError() << "\n";
            SDL_DestroyWindow(win);
            SDL_Quit();
            return 1;
        }
        SDL_SetRenderVSync(ren, 1);
        SDL_Texture* tex = SDL_CreateTexture(
            ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
            int(info.width), int(info.height));
        if (!tex) {
            std::cerr << "SDL_CreateTexture: " << SDL_GetError() << "\n";
            SDL_DestroyRenderer(ren);
            SDL_DestroyWindow(win);
            SDL_Quit();
            return 1;
        }
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        std::vector<uint8_t> gray;
        std::vector<uint32_t> pixels(size_t(info.width) * info.height);
        bool running = true;
        bool paused = false;
        bool need_present = true;
        uint32_t frame = 0;
        const double frame_ms = 1000.0 * info.fps_den / info.fps_num;
        auto next_frame_at = std::chrono::steady_clock::now();
        auto upload_gray = [&]() {
            const size_t n = gray.size();
            for (size_t p = 0; p < n; ++p) {
                const uint32_t g = gray[p];
                pixels[p] = 0xFF000000u | (g << 16) | (g << 8) | g; // ARGB8888
            }
            SDL_UpdateTexture(tex, nullptr, pixels.data(), int(info.width * sizeof(uint32_t)));
        };

        auto decode_frame = [&](uint32_t n) -> bool {
            if (n >= info.frame_count) return false;
            bool ok = false;
            if (n == 0) {
                ok = dec.seek(0, gray);
            } else if (frame == n) {
                ok = dec.next(gray);
            } else {
                ok = dec.seek(n, gray);
            }
            if (!ok) return false;
            upload_gray();
            frame = n + 1;
            return true;
        };

        if (!decode_frame(0)) {
            std::cerr << "BAD1: could not decode first frame\n";
            SDL_DestroyTexture(tex);
            SDL_DestroyRenderer(ren);
            SDL_DestroyWindow(win);
            SDL_Quit();
            return 1;
        }
        next_frame_at = std::chrono::steady_clock::now() + std::chrono::microseconds(int64_t(frame_ms * 1000.0));
        while (running) {
            int timeout_ms = 0;
            if (paused) {
                timeout_ms = -1;
            } else {
                auto now = std::chrono::steady_clock::now();
                if (now < next_frame_at) {
                    timeout_ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(next_frame_at - now).count());
                }
                if (timeout_ms < 0) timeout_ms = 0;
            }

            SDL_Event e;
            const bool has_event = (timeout_ms < 0)
                ? SDL_WaitEvent(&e)
                : (timeout_ms > 0 ? SDL_WaitEventTimeout(&e, timeout_ms) : SDL_PollEvent(&e));
            if (has_event) {
                do {
                    if (e.type == SDL_EVENT_QUIT) {
                        running = false;
                    } else if (e.type == SDL_EVENT_KEY_DOWN) {
                        if (e.key.key == SDLK_SPACE) {
                            paused = !paused;
                            if (!paused) {
                                next_frame_at = std::chrono::steady_clock::now();
                            }
                        } else if (e.key.key == SDLK_ESCAPE) {
                            running = false;
                        }
                    } else if (e.type == SDL_EVENT_WINDOW_EXPOSED || e.type == SDL_EVENT_WINDOW_RESIZED) {
                        need_present = true;
                    }
                } while (SDL_PollEvent(&e));
            }
            if (!running) break;
            if (!paused) {
                auto now = std::chrono::steady_clock::now();
                int steps = 0;
                while (now >= next_frame_at && steps < 4) {
                    uint32_t next = (frame >= info.frame_count) ? 0 : frame;
                    if (!decode_frame(next)) {
                        running = false;
                        break;
                    }
                    next_frame_at += std::chrono::microseconds(int64_t(frame_ms * 1000.0));
                    need_present = true;
                    ++steps;
                    now = std::chrono::steady_clock::now();
                }
                if (now > next_frame_at + std::chrono::milliseconds(500)) {
                    next_frame_at = now;
                }
            }

            if (need_present) {
                SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
                SDL_RenderClear(ren);
                SDL_RenderTexture(ren, tex, nullptr, nullptr);
                SDL_RenderPresent(ren);
                need_present = false;
            }
        }

        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "BAD1: " << ex.what() << "\n";
        SDL_Quit();
        return 1;
    }
}
