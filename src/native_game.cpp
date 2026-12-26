#include "game_engine/native_game.h"
#include "game_engine/gpak.h"
#include "game_engine/audio.h"
#include "mosquito_setup.h"
#if defined(GAME_ENGINE_USB_HOST_ENABLED)
#include "rp2350_diag.h"
#endif
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>

extern "C" {
#include "game.h"
#include "audio.h"
#include "audio_files.h"
#include "ticket_dispenser.h"
}

namespace game_engine {
namespace {
constexpr std::uint32_t kGameId = 0x4D4F5351u;
constexpr std::array<std::uint32_t, 17> kIds{
    1, 10, 11, 12, 13, 14, 15, 16, 17, 20, 21, 22, 23, 24, 25, 26, 27
};
constexpr std::array<std::uint16_t, 17> kWidths{
    320, 90, 90, 90, 90, 90, 90, 90, 90, 24, 24, 24, 24, 24, 24, 24, 24
};
constexpr std::array<std::uint16_t, 17> kHeights{
    240, 95, 95, 95, 95, 95, 95, 95, 95, 28, 28, 28, 28, 28, 28, 28, 28
};

constexpr std::array<std::size_t, 17> make_offsets() {
    std::array<std::size_t, 17> offsets{};
    for (std::size_t i = 1; i < offsets.size(); ++i)
        offsets[i] = offsets[i - 1] +
                     static_cast<std::size_t>(kWidths[i - 1]) * kHeights[i - 1];
    return offsets;
}
constexpr auto kOffsets = make_offsets();
constexpr std::size_t kTotalPixels =
    kOffsets.back() + static_cast<std::size_t>(kWidths.back()) * kHeights.back();
static_assert(kTotalPixels == 150576, "Unexpected MOSQUITO_ATTACK asset footprint");

// Loaded once from microSD during bind_assets(); rendering reads only SRAM.
alignas(4) std::array<std::uint16_t, kTotalPixels> asset_pixels{};
std::array<SpriteInfo, kIds.size()> sprites{};

bool read_asset_row(std::uint32_t id, std::uint16_t row,
                    std::uint16_t* pixels, std::uint16_t width) {
    if (!pixels) return false;
    for (std::size_t i = 0; i < kIds.size(); ++i) {
        if (kIds[i] != id) continue;
        if (width != kWidths[i] || row >= kHeights[i]) return false;
        const auto offset = kOffsets[i] +
            static_cast<std::size_t>(row) * kWidths[i];
        std::memcpy(pixels, asset_pixels.data() + offset,
                    static_cast<std::size_t>(width) * sizeof(std::uint16_t));
        return true;
    }
    return false;
}

bool bind_assets(void* source) {
    auto* candidate = static_cast<Gpak*>(source);
    if (!candidate || !candidate->valid()) return false;

    // Validate the complete manifest before copying any pixel payloads.
    for (std::size_t i = 0; i < kIds.size(); ++i) {
        if (!candidate->find_sprite(kIds[i], sprites[i]) ||
            sprites[i].width != kWidths[i] ||
            sprites[i].height != kHeights[i]) {
            game_set_asset_row_reader(nullptr);
            return false;
        }
    }

    // All SD reads happen here, before the first DEMO frame.
    for (std::size_t i = 0; i < kIds.size(); ++i) {
        const auto count = static_cast<std::size_t>(kWidths[i]) * kHeights[i];
        if (!candidate->load_sprite(sprites[i], asset_pixels.data() + kOffsets[i],
                                    count)) {
            game_set_asset_row_reader(nullptr);
            return false;
        }
    }

    if (!audio_load_assets(candidate)) {
        game_set_asset_row_reader(nullptr);
        std::printf("[AUDIO] package PCM assets missing or invalid\r\n");
        return false;
    }
    std::printf("[AUDIO] optional package PCM assets checked\r\n");

    game_set_asset_row_reader(read_asset_row);
    std::printf("MOSQUITO assets: %u sprites cached in SRAM (%u bytes)\r\n",
                static_cast<unsigned>(kIds.size()),
                static_cast<unsigned>(kTotalPixels * sizeof(std::uint16_t)));
    return true;
}

bool bind_audio_directory(const char* directory) { return audio_set_directory(directory); }
void init() {
    game_init(); mosquito_setup_init(); audio_mosquito_start();
}
void start_demo() { game_start_demo(); audio_mosquito_start(); }
void start_play() { game_start_play(); audio_mosquito_start(); }
void update() { if (game_engine_audio_get_music_enabled()) audio_files_service(); if (!mosquito_setup_is_open()) { game_update(); ticket_dispenser_task(); } }
bool is_over() { return game_is_over(); }
bool tickets_done() { return ticket_dispenser_is_done(); }
void mouse_input(std::int16_t x, std::int16_t y, std::uint8_t b) {
    if (!mosquito_setup_is_open()) game_mouse_input(x, y, b);
}
void draw(std::uint16_t* framebuffer) { game_draw(framebuffer); }
void draw_line(std::uint16_t* line, std::int16_t y) { audio_update(); game_draw_line(line, y); mosquito_setup_draw_line(line, y); }
void set_settings(std::uint32_t duration, std::uint32_t divider) {
    if (duration && divider) game_set_runtime_settings(duration, divider);
}
void button_input(std::uint32_t events) { mosquito_setup_button(events); }
bool setup_is_open() { return mosquito_setup_is_open() != 0; }
} // namespace

const NativeGameApi* mosquito_attack_native_game() {
    static const NativeGameApi api{
        kGameId, "MOSQUITO_ATTACK", init, start_demo, start_play,
        is_over, tickets_done, mouse_input, update, draw,
        bind_assets, set_settings, draw_line, button_input, setup_is_open, bind_audio_directory
    };
    return &api;
}
} // namespace game_engine
