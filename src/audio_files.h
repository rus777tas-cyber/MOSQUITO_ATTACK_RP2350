#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AUDIO_FILES_FLY_MAX_FRAMES 24576u       // 1.536 s at 16 kHz
#define AUDIO_FILES_APPROACH_MAX_FRAMES 20480u  // 1.280 s at 16 kHz
#define AUDIO_FILES_ATTACK_MAX_FRAMES 8192u    // 0.512 s at 16 kHz

bool audio_files_open(const char* directory);
void audio_files_close(void);
void audio_files_service(void);
void audio_files_restart_music(void);
bool audio_files_has_music(void);
int16_t audio_files_music_sample(void);
const int16_t* audio_files_fly(uint32_t* frames);
const int16_t* audio_files_approach(uint32_t* frames);
const int16_t* audio_files_attack(uint32_t* frames);

#ifdef __cplusplus
}
#endif
