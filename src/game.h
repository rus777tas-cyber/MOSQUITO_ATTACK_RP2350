
#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include <stdbool.h>

#define GAME_WIDTH  320
#define GAME_HEIGHT 240

typedef bool (*game_asset_row_reader_t)(uint32_t asset_id, uint16_t row,
                                         uint16_t *pixels, uint16_t width);

void game_set_asset_row_reader(game_asset_row_reader_t reader);
void game_set_runtime_settings(uint32_t duration_seconds, uint32_t ticket_divider);
void game_init(void);
void game_start_demo(void);
void game_start_play(void);
bool game_is_over(void);
void game_mouse_input(int16_t dx, int16_t dy, uint8_t left_pressed);
void game_update(void);
void game_draw(uint16_t *framebuffer);
void game_draw_line(uint16_t *framebuffer, int y);
void game_draw_partial(uint16_t *framebuffer);

#endif
