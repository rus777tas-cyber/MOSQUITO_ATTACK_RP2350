#include "audio.h"

/* Silent backend for the first native-game bring-up.
 * The game API remains unchanged; RP2350 I2S audio is a separate follow-up.
 */
bool audio_init(void) { return true; }
void audio_update(void) {}
void audio_play_tone(uint16_t frequency_hz, uint16_t duration_ms) {
    (void)frequency_hz; (void)duration_ms;
}
void audio_stop(void) {}
void audio_set_volume(uint8_t volume) { (void)volume; }
void audio_mosquito_start(void) {}
void audio_mosquito_stop(void) {}
void audio_set_mosquito_position(uint8_t index, float x, float y, uint8_t active) {
    (void)index; (void)x; (void)y; (void)active;
}
void audio_mosquito_attack(uint8_t index) { (void)index; }
