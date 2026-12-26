#include "audio_files.h"

#include <stdio.h>
#include <string.h>
#include "ff.h"
#include "pico/critical_section.h"

namespace {
constexpr uint32_t kMusicRingFrames = 8192u;
constexpr uint32_t kMusicRingMask = kMusicRingFrames - 1u;
constexpr uint32_t kMusicInitialFrames = 4096u;
constexpr uint32_t kMusicServiceFrames = 768u;

FIL music_file{};
bool music_file_open = false;
bool music_stream_error = false;
bool music_at_start = true;
bool music_seek_pending = false;
uint32_t music_data_offset = 0;
uint32_t music_data_bytes = 0;
uint32_t music_file_position = 0;
int16_t music_ring[kMusicRingFrames]{};
uint32_t music_read_index = 0;
uint32_t music_write_index = 0;
uint32_t music_count = 0;
critical_section_t music_ring_critical_section{};
bool music_ring_critical_section_ready = false;

int16_t fly_data[AUDIO_FILES_FLY_MAX_FRAMES]{};
int16_t approach_data[AUDIO_FILES_APPROACH_MAX_FRAMES]{};
int16_t attack_data[AUDIO_FILES_ATTACK_MAX_FRAMES]{};
uint32_t fly_frames = 0;
uint32_t approach_frames = 0;
uint32_t attack_frames = 0;

uint16_t le16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8u));
}
uint32_t le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
        (static_cast<uint32_t>(p[1]) << 8u) |
        (static_cast<uint32_t>(p[2]) << 16u) |
        (static_cast<uint32_t>(p[3]) << 24u);
}
bool read_exact(FIL* file, void* data, UINT bytes) {
    UINT got = 0;
    return f_read(file, data, bytes, &got) == FR_OK && got == bytes;
}
bool parse_wav(FIL* file, uint32_t& data_offset, uint32_t& data_size) {
    uint8_t header[12]{};
    if (!read_exact(file, header, sizeof(header)) ||
        memcmp(header, "RIFF", 4) != 0 || memcmp(header + 8, "WAVE", 4) != 0)
        return false;

    bool format_ok = false;
    bool data_found = false;
    while (f_tell(file) + 8u <= f_size(file)) {
        uint8_t chunk[8]{};
        if (!read_exact(file, chunk, sizeof(chunk))) return false;
        const uint32_t size = le32(chunk + 4);
        const uint32_t payload = static_cast<uint32_t>(f_tell(file));
        if (payload > static_cast<uint32_t>(f_size(file)) ||
            size > static_cast<uint32_t>(f_size(file)) - payload)
            return false;

        if (memcmp(chunk, "fmt ", 4) == 0) {
            uint8_t fmt[16]{};
            if (size < sizeof(fmt) || !read_exact(file, fmt, sizeof(fmt))) return false;
            format_ok = le16(fmt) == 1u && le16(fmt + 2) == 1u &&
                        le32(fmt + 4) == 32000u && le32(fmt + 8) == 64000u &&
                        le16(fmt + 12) == 2u && le16(fmt + 14) == 16u;
        } else if (memcmp(chunk, "data", 4) == 0) {
            data_offset = payload;
            data_size = size & ~1u;
            data_found = data_size >= 1024u;
        }

        const uint32_t next = payload + size + (size & 1u);
        if (f_lseek(file, next) != FR_OK) return false;
        if (format_ok && data_found) return true;
    }
    return false;
}
bool load_effect(const char* path, int16_t* output, uint32_t capacity, uint32_t& frames) {
    FIL file{};
    frames = 0;
    if (f_open(&file, path, FA_READ) != FR_OK) return false;

    uint32_t offset = 0, bytes = 0;
    bool ok = parse_wav(&file, offset, bytes);
    const uint32_t source_frames = bytes / 2u;
    const uint32_t output_frames = (source_frames + 1u) / 2u;
    ok = ok && output_frames <= capacity &&
         f_lseek(&file, offset) == FR_OK;

    int16_t input[256]{};
    uint32_t remaining = source_frames;
    while (ok && remaining != 0u) {
        uint32_t chunk_frames = remaining > 256u ? 256u : remaining;
        UINT got = 0;
        const UINT chunk_bytes = static_cast<UINT>(chunk_frames * sizeof(int16_t));
        ok = f_read(&file, input, chunk_bytes, &got) == FR_OK && got == chunk_bytes;
        if (!ok) break;

        for (uint32_t i = 0; i < chunk_frames; i += 2u) {
            const int32_t first = input[i];
            const int32_t second = (i + 1u < chunk_frames) ? input[i + 1u] : first;
            output[frames++] = static_cast<int16_t>((first + second) / 2);
        }
        remaining -= chunk_frames;
    }

    (void)f_close(&file);
    return ok && frames != 0u;
}
void make_path(char* out, size_t capacity, const char* directory, const char* name) {
    (void)snprintf(out, capacity, "%s/%s", directory, name);
}

// Called only on the main core, outside draw_line(). The ring metadata is
// shared with the DVI/audio core, so publish each bounded SD read atomically.
uint32_t fill_music_ring(uint32_t requested_frames) {
    if (!music_file_open || music_stream_error || music_data_bytes < 2u) return 0;
    if (music_seek_pending) {
        if (f_lseek(&music_file, music_data_offset) != FR_OK) {
            music_stream_error = true;
            return 0;
        }
        music_seek_pending = false;
    }

    int16_t chunk[256]{};
    uint32_t filled = 0;
    while (filled < requested_frames) {
        if (music_file_position >= music_data_bytes) {
            if (f_lseek(&music_file, music_data_offset) != FR_OK) {
                music_stream_error = true;
                break;
            }
            music_file_position = 0;
        }

        critical_section_enter_blocking(&music_ring_critical_section);
        const uint32_t count = music_count;
        const uint32_t write_index = music_write_index;
        const uint32_t free_frames = kMusicRingFrames - count;
        const uint32_t ring_contiguous = kMusicRingFrames - write_index;
        critical_section_exit(&music_ring_critical_section);

        const uint32_t file_frames = (music_data_bytes - music_file_position) / 2u;
        uint32_t chunk_frames = requested_frames - filled;
        if (chunk_frames > 256u) chunk_frames = 256u;
        if (chunk_frames > free_frames) chunk_frames = free_frames;
        if (chunk_frames > ring_contiguous) chunk_frames = ring_contiguous;
        if (chunk_frames > file_frames) chunk_frames = file_frames;
        if (chunk_frames == 0u) break;

        const UINT bytes = static_cast<UINT>(chunk_frames * sizeof(int16_t));
        UINT got = 0;
        const FRESULT result = f_read(&music_file, chunk, bytes, &got);
        if (result != FR_OK || got != bytes || (got & 1u) != 0u) {
            music_stream_error = true;
            break;
        }

        const uint32_t frames = got / sizeof(int16_t);
        critical_section_enter_blocking(&music_ring_critical_section);
        memcpy(music_ring + write_index, chunk, got);
        music_write_index = (write_index + frames) & kMusicRingMask;
        music_count += frames;
        critical_section_exit(&music_ring_critical_section);

        music_file_position += got;
        filled += frames;
    }
    return filled;
}
void reset_music_ring(bool prime) {
    critical_section_enter_blocking(&music_ring_critical_section);
    music_read_index = 0;
    music_write_index = 0;
    music_count = 0;
    music_at_start = true;
    critical_section_exit(&music_ring_critical_section);

    music_file_position = 0;
    music_stream_error = false;
    music_seek_pending = music_file_open;
    if (prime && !music_stream_error)
        (void)fill_music_ring(kMusicInitialFrames);
}
}

extern "C" void audio_files_close(void) {
    if (music_file_open) (void)f_close(&music_file);
    music_file_open = false;
    music_stream_error = false;
    music_seek_pending = false;
    music_data_offset = music_data_bytes = music_file_position = 0;
    if (music_ring_critical_section_ready) {
        critical_section_enter_blocking(&music_ring_critical_section);
        music_at_start = true;
        music_read_index = music_write_index = music_count = 0;
        critical_section_exit(&music_ring_critical_section);
    } else {
        music_at_start = true;
        music_read_index = music_write_index = music_count = 0;
    }
    fly_frames = approach_frames = attack_frames = 0;
}

extern "C" bool audio_files_open(const char* directory) {
    if (!music_ring_critical_section_ready) {
        critical_section_init(&music_ring_critical_section);
        music_ring_critical_section_ready = true;
    }
    audio_files_close();
    if (!directory || !directory[0]) return false;
    DIR directory_handle{};
    if (f_opendir(&directory_handle, directory) != FR_OK) return false;
    (void)f_closedir(&directory_handle);

    char path[112]{};
    make_path(path, sizeof(path), directory, "fly.wav");
    (void)load_effect(path, fly_data, AUDIO_FILES_FLY_MAX_FRAMES, fly_frames);
    make_path(path, sizeof(path), directory, "approach.wav");
    (void)load_effect(path, approach_data, AUDIO_FILES_APPROACH_MAX_FRAMES, approach_frames);
    make_path(path, sizeof(path), directory, "attack.wav");
    (void)load_effect(path, attack_data, AUDIO_FILES_ATTACK_MAX_FRAMES, attack_frames);

    make_path(path, sizeof(path), directory, "music.wav");
    if (f_open(&music_file, path, FA_READ) == FR_OK) {
        uint32_t offset = 0, bytes = 0;
        if (parse_wav(&music_file, offset, bytes)) {
            music_data_offset = offset;
            music_data_bytes = bytes;
            music_file_position = 0;
            music_file_open = true;
            reset_music_ring(true);
        } else {
            (void)f_close(&music_file);
        }
    }
    return true;
}

extern "C" void audio_files_service(void) {
    if (!music_file_open || music_stream_error) return;
    critical_section_enter_blocking(&music_ring_critical_section);
    const uint32_t free_frames = kMusicRingFrames - music_count;
    critical_section_exit(&music_ring_critical_section);
    if (free_frames >= kMusicServiceFrames)
        (void)fill_music_ring(kMusicServiceFrames);
}

extern "C" void audio_files_restart_music(void) {
    if (!music_file_open) return;
    critical_section_enter_blocking(&music_ring_critical_section);
    const bool already_at_start = music_at_start;
    critical_section_exit(&music_ring_critical_section);
    if (!already_at_start) reset_music_ring(false);
}
extern "C" bool audio_files_has_music(void) {
    if (!music_file_open || music_stream_error) return false;
    critical_section_enter_blocking(&music_ring_critical_section);
    const bool available = music_count != 0u;
    critical_section_exit(&music_ring_critical_section);
    return available;
}
extern "C" int16_t audio_files_music_sample(void) {
    if (!music_file_open) return 0;
    critical_section_enter_blocking(&music_ring_critical_section);
    if (music_count == 0u) {
        critical_section_exit(&music_ring_critical_section);
        return 0;
    }
    music_at_start = false;
    const int16_t sample = music_ring[music_read_index];
    music_read_index = (music_read_index + 1u) & kMusicRingMask;
    --music_count;
    critical_section_exit(&music_ring_critical_section);
    return sample;
}
extern "C" const int16_t* audio_files_fly(uint32_t* frames) {
    if (frames) *frames = fly_frames;
    return fly_frames ? fly_data : nullptr;
}
extern "C" const int16_t* audio_files_approach(uint32_t* frames) {
    if (frames) *frames = approach_frames;
    return approach_frames ? approach_data : nullptr;
}
extern "C" const int16_t* audio_files_attack(uint32_t* frames) {
    if (frames) *frames = attack_frames;
    return attack_frames ? attack_data : nullptr;
}
