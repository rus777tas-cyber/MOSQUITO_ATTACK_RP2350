#ifndef MOSQUITO_SPRITES_H
#define MOSQUITO_SPRITES_H

#include <stdint.h>

/* Brown mosquito sprite set extracted from the supplied sprite sheet. */
#define MOSQUITO_SPRITE_COUNT       4  /* Existing flight animation */
#define MOSQUITO_SPRITE_TOTAL       8  /* All available states */
#define MOSQUITO_SPRITE_WIDTH       24
#define MOSQUITO_SPRITE_HEIGHT      28
#define MOSQUITO_SPRITE_TRANSPARENT 0xF81F

/* Frames:
 * 0..3 - normal flight / wing animation
 * 4    - angry mosquito (attack pose)
 * 5    - fast dash
 * 6    - stunned
 * 7    - defeated
 *
 * MOSQUITO_SPRITE_COUNT remains 4 so the current game.c continues
 * to animate only the four flight frames until attack-state logic is added.
 */
extern const uint16_t mosquito_sprites[MOSQUITO_SPRITE_TOTAL]
                                      [MOSQUITO_SPRITE_HEIGHT]
                                      [MOSQUITO_SPRITE_WIDTH];

#endif /* MOSQUITO_SPRITES_H */
