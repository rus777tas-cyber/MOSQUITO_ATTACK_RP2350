#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void mosquito_setup_init(void);
void mosquito_setup_button(uint32_t events);
int mosquito_setup_is_open(void);
void mosquito_setup_draw_line(uint16_t *line, int y);
#ifdef __cplusplus
}
#endif
