#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"

#include "ticket_dispenser.h"
#ifdef GAME_ENGINE_USB_HOST_ENABLED
#include "rp2350_diag.h"
#define printf rp2350_diag_printf
#endif

#define TICKET_ENABLE_PIN       14
#define TICKET_PULSE_PIN        15
#define TICKET_CONTINUE_PIN      5

#define TICKET_TIMEOUT_MS     2000u
#define RESULT_DISPLAY_HOLD_MS 1500u
#define BUTTON_DEBOUNCE_MS      30u

typedef enum
{
    DISPENSER_IDLE = 0,
    DISPENSER_RUNNING,
    DISPENSER_FAULT,
    DISPENSER_DONE
} dispenser_state_t;

static volatile uint32_t pulse_count;
static volatile uint32_t last_pulse_ms;
static volatile bool pulse_counting_enabled;
static bool motor_active_high = true;
static volatile bool sensor_active_high = true;

static volatile uint32_t target_count;
static dispenser_state_t dispenser_state = DISPENSER_IDLE;

static bool button_latched;
static bool button_debounce_active;
static uint32_t button_low_since_ms;

static uint32_t now_ms(void)
{
    return (uint32_t)to_ms_since_boot(get_absolute_time());
}

// Raw GPIO IRQ handler: coexist with the MAX3421E GPIO callback.
static void ticket_gpio_irq(void)
{
    uint32_t events = gpio_get_irq_event_mask(TICKET_PULSE_PIN);

    uint32_t edge = sensor_active_high ? GPIO_IRQ_EDGE_RISE : GPIO_IRQ_EDGE_FALL;
    if (events & edge)
    {
        gpio_acknowledge_irq(TICKET_PULSE_PIN, edge);

        bool active_level = gpio_get(TICKET_PULSE_PIN) == (sensor_active_high ? 1 : 0);
        if (active_level && pulse_counting_enabled && pulse_count < target_count)
        {
            pulse_count++;
            last_pulse_ms = now_ms();
        }
    }
}

static void dispenser_enable(bool enabled)
{
    pulse_counting_enabled = enabled;
    gpio_put(TICKET_ENABLE_PIN, enabled ? (motor_active_high ? 1 : 0) : (motor_active_high ? 0 : 1));
}

void ticket_dispenser_init(void)
{
    sensor_active_high = true;
    motor_active_high = true;

    gpio_init(TICKET_ENABLE_PIN);
    gpio_set_dir(TICKET_ENABLE_PIN, GPIO_OUT);
    gpio_put(TICKET_ENABLE_PIN, motor_active_high ? 0 : 1);

    gpio_init(TICKET_PULSE_PIN);
    gpio_set_dir(TICKET_PULSE_PIN, GPIO_IN);
    if (sensor_active_high)
        gpio_pull_down(TICKET_PULSE_PIN);
    else
        gpio_pull_up(TICKET_PULSE_PIN);

    gpio_init(TICKET_CONTINUE_PIN);
    gpio_set_dir(TICKET_CONTINUE_PIN, GPIO_IN);
    gpio_pull_up(TICKET_CONTINUE_PIN);

    pulse_count = 0;
    target_count = 0;
    pulse_counting_enabled = false;

    button_latched = false;
    button_debounce_active = false;

    // Do not replace the global callback installed by MAX3421E on GP20.
    gpio_add_raw_irq_handler(TICKET_PULSE_PIN, ticket_gpio_irq);
    gpio_set_irq_enabled(TICKET_PULSE_PIN,
                         sensor_active_high ? GPIO_IRQ_EDGE_RISE : GPIO_IRQ_EDGE_FALL,
                         true);

    printf("[TICKET] GPIO ready: ENABLE=GP14, PULSE=GP15, CONTINUE=GP5\n");
}

void ticket_dispenser_set_polarity(bool motor_high, bool sensor_high)
{
    gpio_set_irq_enabled(TICKET_PULSE_PIN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, false);
    gpio_acknowledge_irq(TICKET_PULSE_PIN, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL);

    motor_active_high = motor_high;
    sensor_active_high = sensor_high;

    if (sensor_active_high)
        gpio_pull_down(TICKET_PULSE_PIN);
    else
        gpio_pull_up(TICKET_PULSE_PIN);

    gpio_set_irq_enabled(TICKET_PULSE_PIN,
                         sensor_active_high ? GPIO_IRQ_EDGE_RISE : GPIO_IRQ_EDGE_FALL,
                         true);

    bool enabled = pulse_counting_enabled;
    gpio_put(TICKET_ENABLE_PIN,
             enabled ? (motor_active_high ? 1 : 0) : (motor_active_high ? 0 : 1));
}

void ticket_dispenser_start(uint32_t ticket_count)
{
    dispenser_enable(false);

    pulse_count = 0;
    target_count = ticket_count;
    last_pulse_ms = now_ms();
    dispenser_state = DISPENSER_IDLE;

    if (target_count == 0)
    {
        dispenser_state = DISPENSER_DONE;
        printf("[TICKET] No tickets to dispense.\n");
        return;
    }

    last_pulse_ms = now_ms();
    dispenser_state = DISPENSER_RUNNING;
    dispenser_enable(true);

    printf("[TICKET] Start: target=%lu, timeout=%u ms\n",
           (unsigned long)target_count, TICKET_TIMEOUT_MS);
}

void ticket_dispenser_task(void)
{
    uint32_t now = now_ms();

    // Debounced active-low CONTINUE button.
    bool button_pressed = (gpio_get(TICKET_CONTINUE_PIN) == 0);

    if (!button_pressed)
    {
        button_latched = false;
        button_debounce_active = false;
    }
    else if (!button_latched)
    {
        if (!button_debounce_active)
        {
            button_debounce_active = true;
            button_low_since_ms = now;
        }
        else if ((uint32_t)(now - button_low_since_ms) >= BUTTON_DEBOUNCE_MS)
        {
            button_latched = true;

            if (dispenser_state == DISPENSER_FAULT &&
                pulse_count < target_count)
            {
                last_pulse_ms = now;
                dispenser_state = DISPENSER_RUNNING;
                dispenser_enable(true);

                printf("[TICKET] Continue: %lu/%lu\n",
                       (unsigned long)pulse_count,
                       (unsigned long)target_count);
            }
        }
    }

    if (dispenser_state != DISPENSER_RUNNING)
        return;

    // Check the count before the timeout, including the final pulse.
    uint32_t counted = pulse_count;

    if (counted >= target_count)
    {
        dispenser_enable(false);
        last_pulse_ms = now;
        dispenser_state = DISPENSER_DONE;

        printf("[TICKET] Complete: %lu/%lu tickets. ENABLE=LOW\n",
               (unsigned long)counted,
               (unsigned long)target_count);
        return;
    }

    if ((uint32_t)(now - last_pulse_ms) >= TICKET_TIMEOUT_MS)
    {
        dispenser_enable(false);
        dispenser_state = DISPENSER_FAULT;

        printf("[TICKET] FAULT: pulse timeout. Count=%lu/%lu. Press CONTINUE.\n",
               (unsigned long)counted,
               (unsigned long)target_count);
    }
}

bool ticket_dispenser_is_done(void)
{
    return dispenser_state == DISPENSER_DONE &&
           (uint32_t)(now_ms() - last_pulse_ms) >= RESULT_DISPLAY_HOLD_MS;
}

bool ticket_dispenser_has_fault(void)
{
    return dispenser_state == DISPENSER_FAULT;
}
