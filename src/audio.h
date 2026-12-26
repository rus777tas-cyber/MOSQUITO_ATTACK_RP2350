#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool audio_load_assets(void* package_assets);
bool audio_set_directory(const char* directory);
void audio_update(void);
void audio_play_tone(uint16_t frequency_hz, uint16_t duration_ms);
void audio_stop(void);
void audio_set_volume(uint8_t volume);
void audio_mosquito_start(void);
void audio_mosquito_stop(void);
void audio_set_mosquito_position(uint8_t index, float x, float y, uint8_t active);
void audio_mosquito_attack(uint8_t index);

#ifdef __cplusplus
}
#endif

#endif
