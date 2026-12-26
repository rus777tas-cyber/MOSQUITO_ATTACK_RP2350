#include "audio.h"
#include "game_engine/audio.h"
#include "game_engine/gpak.h"
#include "audio_files.h"

#include <string.h>
#if defined(GAME_ENGINE_USB_HOST_ENABLED)
#include "rp2350_diag.h"
#define AUDIO_LOG rp2350_diag_printf
#else
#include <cstdio>
#define AUDIO_LOG std::printf
#endif

#define AUDIO_SAMPLE_RATE GAME_ENGINE_AUDIO_SAMPLE_RATE
#define AUDIO_BUFFER_SIZE GAME_ENGINE_AUDIO_BLOCK_FRAMES
#define AUDIO_GAIN_STEP 160
#define AUDIO_SCANLINE_RATE 14400u
#define AUDIO_MOSQUITO_COUNT 6u
#define AUDIO_MAX_DISTANCE 220
#define PCM_FLY_ID 0x1001u
#define PCM_APPROACH_ID 0x1002u
#define PCM_ATTACK_ID 0x1003u
#define PCM_LENGTH 256u

static int16_t mosquito_fly_pcm_data[PCM_LENGTH];
static int16_t mosquito_approach_pcm_data[PCM_LENGTH];
static int16_t mosquito_attack_pcm_data[PCM_LENGTH];
static bool external_audio_directory;

static uint32_t tone_phase;
static uint32_t tone_phase_step;
static uint32_t tone_samples_remaining;

typedef struct {
    float x;
    float y;
    uint8_t active;
    uint8_t attacking;
    uint32_t phase;
    uint32_t attack_phase;
    uint32_t playback_step;
    int32_t gain;
    int32_t target_gain;
} MosquitoSound;

static MosquitoSound mosquito_sounds[AUDIO_MOSQUITO_COUNT];
static const int16_t* loop_pcm[AUDIO_MOSQUITO_COUNT];
static int32_t gains[AUDIO_MOSQUITO_COUNT];
static uint32_t steps[AUDIO_MOSQUITO_COUNT];
static uint32_t fly_step = 65536u;
static uint32_t approach_step = 65536u;
static uint32_t attack_step = 65536u;
static int16_t mix_buffer[AUDIO_BUFFER_SIZE];
static const int16_t* fly_pcm = mosquito_fly_pcm_data;
static const int16_t* approach_pcm = mosquito_approach_pcm_data;
static const int16_t* attack_pcm = mosquito_attack_pcm_data;
static uint32_t fly_frames = PCM_LENGTH;
static uint32_t approach_frames = PCM_LENGTH;
static uint32_t attack_frames = PCM_LENGTH;
static uint32_t loop_frames[AUDIO_MOSQUITO_COUNT] = {
    PCM_LENGTH, PCM_LENGTH, PCM_LENGTH, PCM_LENGTH, PCM_LENGTH, PCM_LENGTH
};
static int16_t music_buffer[AUDIO_BUFFER_SIZE];
static uint16_t mix_index;
static uint32_t music_phase;
static uint32_t music_phase_step;
static uint32_t music_samples_remaining;
static uint8_t music_note_index;
static uint32_t sample_accumulator;

static const uint16_t music_notes[] = {
    262, 330, 392, 330, 294, 349, 440, 349,
    262, 330, 392, 523, 440, 392, 330, 294
};

static int16_t music_next_sample(void) {
    if (external_audio_directory) return audio_files_music_sample();

    constexpr uint32_t note_samples = AUDIO_SAMPLE_RATE * 3u / 20u;
    if (music_samples_remaining == 0) {
        const uint16_t frequency = music_notes[music_note_index];
        music_note_index = static_cast<uint8_t>(
            (music_note_index + 1u) % (sizeof(music_notes) / sizeof(music_notes[0])));
        music_phase_step = static_cast<uint32_t>(
            (static_cast<uint64_t>(frequency) << 32u) / AUDIO_SAMPLE_RATE);
        music_samples_remaining = note_samples;
    }

    const uint16_t phase = static_cast<uint16_t>(music_phase >> 16u);
    const int32_t triangle = phase < 32768u
        ? static_cast<int32_t>(phase) * 2 - 32768
        : 98303 - static_cast<int32_t>(phase) * 2;
    music_phase += music_phase_step;
    --music_samples_remaining;
    return static_cast<int16_t>(triangle * 2200 / 32768);
}

extern "C" {
bool audio_load_assets(void* package_assets) {
    game_engine::Gpak* assets = static_cast<game_engine::Gpak*>(package_assets);
    if (!assets) return false;
    memset(mosquito_fly_pcm_data, 0, sizeof(mosquito_fly_pcm_data));
    memset(mosquito_approach_pcm_data, 0, sizeof(mosquito_approach_pcm_data));
    memset(mosquito_attack_pcm_data, 0, sizeof(mosquito_attack_pcm_data));
    external_audio_directory = false;
    fly_step = approach_step = attack_step = 65536u;
    fly_pcm = mosquito_fly_pcm_data;
    approach_pcm = mosquito_approach_pcm_data;
    attack_pcm = mosquito_attack_pcm_data;
    fly_frames = approach_frames = attack_frames = PCM_LENGTH;

    game_engine::PcmInfo fly{}, approach{}, attack{};
    if (!assets->find_pcm(PCM_FLY_ID, fly) ||
        !assets->find_pcm(PCM_APPROACH_ID, approach) ||
        !assets->find_pcm(PCM_ATTACK_ID, attack)) {
        return true;
    }

    if (fly.sample_rate != AUDIO_SAMPLE_RATE || approach.sample_rate != AUDIO_SAMPLE_RATE ||
        attack.sample_rate != AUDIO_SAMPLE_RATE || fly.channels != 1 ||
        approach.channels != 1 || attack.channels != 1 ||
        fly.frame_count != PCM_LENGTH || approach.frame_count != PCM_LENGTH ||
        attack.frame_count != PCM_LENGTH) {
        return true;
    }

    if (!assets->load_pcm(fly, mosquito_fly_pcm_data, PCM_LENGTH) ||
        !assets->load_pcm(approach, mosquito_approach_pcm_data, PCM_LENGTH) ||
        !assets->load_pcm(attack, mosquito_attack_pcm_data, PCM_LENGTH)) {
        return true;
    }

    fly_pcm = mosquito_fly_pcm_data;
    approach_pcm = mosquito_approach_pcm_data;
    attack_pcm = mosquito_attack_pcm_data;
    fly_frames = approach_frames = attack_frames = PCM_LENGTH;
    return true;
}

bool audio_set_directory(const char* directory) {
    fly_pcm = mosquito_fly_pcm_data;
    approach_pcm = mosquito_approach_pcm_data;
    attack_pcm = mosquito_attack_pcm_data;
    fly_frames = approach_frames = attack_frames = PCM_LENGTH;
    fly_step = approach_step = attack_step = 65536u;

    const bool directory_open = audio_files_open(directory);
    external_audio_directory = directory_open && audio_files_has_music();

    uint32_t frames = 0;
    const int16_t* data = audio_files_fly(&frames);
    if (data) { fly_pcm = data; fly_frames = frames; fly_step = 32768u; }
    data = audio_files_approach(&frames);
    if (data) { approach_pcm = data; approach_frames = frames; approach_step = 32768u; }
    data = audio_files_attack(&frames);
    if (data) { attack_pcm = data; attack_frames = frames; attack_step = 32768u; }

    AUDIO_LOG("[AUDIO] SD dir=%s open=%u music=%u fly=%lu approach=%lu attack=%lu frames\r\n",
        directory ? directory : "(none)", directory_open ? 1u : 0u,
        external_audio_directory ? 1u : 0u,
        static_cast<unsigned long>(fly_step == 32768u ? fly_frames : 0u),
        static_cast<unsigned long>(approach_step == 32768u ? approach_frames : 0u),
        static_cast<unsigned long>(attack_step == 32768u ? attack_frames : 0u));
    return external_audio_directory;
}

static void prepare_audio_block(void) {
    for (int k = 0; k < (int)AUDIO_MOSQUITO_COUNT; ++k) {
        MosquitoSound* m = &mosquito_sounds[k];
        int dx = (int)m->x - 170;
        int dy = (int)m->y - 167;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        const int distance = dx > dy ? dx : dy;

        int32_t target = 0;
        if (m->active && distance < AUDIO_MAX_DISTANCE)
            target = (AUDIO_MAX_DISTANCE - distance) * 6000 / AUDIO_MAX_DISTANCE;
        if (m->attacking) target = 8500;
        m->target_gain = target;

        if (m->gain < m->target_gain) {
            m->gain += AUDIO_GAIN_STEP;
            if (m->gain > m->target_gain) m->gain = m->target_gain;
        } else if (m->gain > m->target_gain) {
            m->gain -= AUDIO_GAIN_STEP;
            if (m->gain < m->target_gain) m->gain = m->target_gain;
        }

        loop_pcm[k] = distance < 85 ? approach_pcm : fly_pcm;
        loop_frames[k] = distance < 85 ? approach_frames : fly_frames;
        if (loop_frames[k] == 0) loop_frames[k] = PCM_LENGTH;
        const uint32_t base_step = distance < 85 ? approach_step : fly_step;
        steps[k] = base_step + (uint32_t)k * (base_step == 32768u ? 900u : 1800u);
        gains[k] = m->gain;
    }
}

static int16_t mix_next_sample(void) {
    int32_t mixed_sample = 0;
    if (tone_samples_remaining) {
        const uint16_t p = (uint16_t)(tone_phase >> 16);
        const int32_t triangle = p < 32768u
            ? (int32_t)p * 2 - 32768
            : 98303 - (int32_t)p * 2;
        mixed_sample = triangle * 8000 / 32768;
        tone_phase += tone_phase_step;
        --tone_samples_remaining;
    } else {
        for (int k = 0; k < (int)AUDIO_MOSQUITO_COUNT; ++k) {
            MosquitoSound* m = &mosquito_sounds[k];
            if (gains[k] <= 0) continue;

            int32_t pcm_sample;
            if (m->attacking) {
                const uint32_t attack_index = m->attack_phase >> 16;
                if (attack_index < attack_frames) {
                    pcm_sample = attack_pcm[attack_index];
                    m->attack_phase += attack_step;
                } else {
                    m->attacking = 0;
                    const uint32_t index = (m->phase >> 16) % loop_frames[k];
                    pcm_sample = loop_pcm[k][index];
                    m->phase += steps[k];
                }
            } else {
                const uint32_t index = (m->phase >> 16) % loop_frames[k];
                pcm_sample = loop_pcm[k][index];
                m->phase += steps[k];
            }
            mixed_sample += (pcm_sample * gains[k]) >> 15;
        }
    }

    if (mixed_sample > 32767) mixed_sample = 32767;
    if (mixed_sample < -32768) mixed_sample = -32768;
    return (int16_t)mixed_sample;
}

void audio_update(void) {
    const bool music_enabled = game_engine_audio_get_music_enabled();
    const bool sfx_enabled = game_engine_audio_get_sfx_enabled();
    if (mix_index == 0) {
        if (!game_engine_audio_can_submit()) return;
        if (sfx_enabled) prepare_audio_block();
    }

    sample_accumulator += AUDIO_SAMPLE_RATE;
    while (sample_accumulator >= AUDIO_SCANLINE_RATE && mix_index < AUDIO_BUFFER_SIZE) {
        sample_accumulator -= AUDIO_SCANLINE_RATE;
        mix_buffer[mix_index] = sfx_enabled ? mix_next_sample() : 0;
        music_buffer[mix_index] = music_enabled ? music_next_sample() : 0;
        ++mix_index;
    }

    if (mix_index == AUDIO_BUFFER_SIZE) {
        (void)game_engine_audio_submit_mix_mono(
            music_buffer, mix_buffer, AUDIO_BUFFER_SIZE);
        mix_index = 0;
    }
}

void audio_play_tone(uint16_t frequency_hz, uint16_t duration_ms) {
    if (!frequency_hz || !duration_ms) {
        audio_stop();
        return;
    }
    tone_phase = 0;
    tone_phase_step = (uint32_t)(((uint64_t)frequency_hz << 32) / AUDIO_SAMPLE_RATE);
    tone_samples_remaining = AUDIO_SAMPLE_RATE * duration_ms / 1000u;
}

void audio_stop(void) {
    tone_samples_remaining = 0;
}

void audio_set_volume(uint8_t new_volume) {
    game_engine_audio_set_game_volume(new_volume);
}

void audio_mosquito_start(void) {
    audio_files_restart_music();
    music_phase = 0;
    music_phase_step = 0;
    music_samples_remaining = 0;
    music_note_index = 0;
    for (int i = 0; i < (int)AUDIO_MOSQUITO_COUNT; ++i) {
        MosquitoSound* m = &mosquito_sounds[i];
        m->phase = 0;
        m->attack_phase = 0;
        m->gain = 0;
        m->target_gain = 0;
        m->attacking = 0;
        m->playback_step = 65536u + (uint32_t)i * 1800u;
    }
}

void audio_mosquito_stop(void) {
    for (int i = 0; i < (int)AUDIO_MOSQUITO_COUNT; ++i) {
        mosquito_sounds[i].active = 0;
        mosquito_sounds[i].attacking = 0;
        mosquito_sounds[i].target_gain = 0;
    }
}

void audio_set_mosquito_position(uint8_t index, float x, float y, uint8_t active) {
    if (index >= AUDIO_MOSQUITO_COUNT) return;
    mosquito_sounds[index].x = x;
    mosquito_sounds[index].y = y;
    mosquito_sounds[index].active = active;
}

void audio_mosquito_attack(uint8_t index) {
    if (index >= AUDIO_MOSQUITO_COUNT) return;
    mosquito_sounds[index].attacking = 1;
    mosquito_sounds[index].attack_phase = 0;
}

}
