#ifndef TICKET_DISPENSER_H
#define TICKET_DISPENSER_H

#include <stdint.h>
#include <stdbool.h>

void ticket_dispenser_init(void);
void ticket_dispenser_start(uint32_t ticket_count);
void ticket_dispenser_task(void);
bool ticket_dispenser_is_done(void);
bool ticket_dispenser_has_fault(void);
void ticket_dispenser_set_polarity(bool motor_active_high, bool sensor_active_high);

#endif
