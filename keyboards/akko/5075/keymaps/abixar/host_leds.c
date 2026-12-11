/* Host-driven CPU indicators.
 *
 * LED2 (C10) shows CPU activity, like an activity LED.
 * LED3 (C11) shows the Linux heartbeat trigger pattern, driven by the host's
 * 1-minute load average so it behaves like an SBC status LED.
 *
 * LED1 (Caps Lock) is not touched.  Keyboard-level housekeeping writes the
 * normal Mac/Win and Win Lock states to LED2/LED3 every 1 ms, but keymap
 * housekeeping runs right after it, so these writes take precedence while
 * host indicators are enabled and the statistics are fresh.
 */

#include QMK_KEYBOARD_H
#include "host_leds.h"

#define HOST_STATS_TIMEOUT_MS 2000
#define HOST_LED_PWM_PERIOD_MS 16
#define HOST_LED_PWM_ON_MS 1 // 1/16 duty = 6.25% (62.5 Hz)
#define HOST_CPU_ACTIVITY_LEVEL 48 // 0-255; below this counts as idle
#define HOST_CPU_ACTIVITY_HOLD_MS 150

// Linux ledtrig-heartbeat: two pulses separated by period/4.
// period = 300 + 6720 / (5 * loadavg + 7), approximated with loadavg*16.
#define HOST_HEARTBEAT_BASE_MS 300
#define HOST_HEARTBEAT_PULSE_MS 70

static uint8_t  host_load16;
static uint32_t host_stats_last;
static bool     host_stats_seen;
static uint32_t cpu_active_last;
static bool     cpu_active_seen;
static bool     host_leds_enabled;

static uint32_t hb_next;
static uint16_t hb_period;
static uint8_t  hb_state;
static bool     hb_on;

void host_leds_init(void) {
    host_stats_seen   = false;
    cpu_active_seen   = false;
    host_leds_enabled = false;
    hb_state          = 0;
    hb_on             = false;
    hb_period         = 1260;
    hb_next           = timer_read32();
}

void host_leds_set_enabled(bool enabled) {
    host_leds_enabled = enabled;
    cpu_active_seen   = false;
    hb_state          = 0;
    hb_on             = false;
    hb_next           = timer_read32();
}

void host_leds_report(uint8_t cpu, uint8_t load16) {
    uint32_t now    = timer_read32();
    host_load16     = load16;
    host_stats_last = now;
    host_stats_seen = true;
    if (cpu >= HOST_CPU_ACTIVITY_LEVEL) {
        cpu_active_last = now;
        cpu_active_seen = true;
    }
}

void host_leds_clear(void) {
    host_stats_seen = false;
    cpu_active_seen = false;
    hb_state        = 0;
    hb_on           = false;
    hb_next         = timer_read32();
}

static bool host_stats_active(void) {
    return host_stats_seen && timer_elapsed32(host_stats_last) < HOST_STATS_TIMEOUT_MS;
}

static bool cpu_active(void) {
    return cpu_active_seen && timer_elapsed32(cpu_active_last) < HOST_CPU_ACTIVITY_HOLD_MS;
}

static uint16_t heartbeat_period_ms(void) {
    uint32_t denom = 5u * host_load16 + 112u;
    return (uint16_t)(HOST_HEARTBEAT_BASE_MS + (6720u * 16u) / denom);
}

static void heartbeat_advance(uint32_t now) {
    if ((int32_t)(now - hb_next) < 0) {
        return;
    }
    switch (hb_state) {
        case 0:
            hb_period = heartbeat_period_ms();
            hb_on     = true;
            hb_next   = now + HOST_HEARTBEAT_PULSE_MS;
            hb_state  = 1;
            break;
        case 1:
            hb_on    = false;
            hb_next  = now + (uint16_t)(hb_period / 4) - HOST_HEARTBEAT_PULSE_MS;
            hb_state = 2;
            break;
        case 2:
            hb_on   = true;
            hb_next = now + HOST_HEARTBEAT_PULSE_MS;
            hb_state = 3;
            break;
        default:
            hb_on    = false;
            hb_next  = now + hb_period - hb_period / 4 - HOST_HEARTBEAT_PULSE_MS;
            hb_state = 0;
            break;
    }
}

void host_leds_task(void) {
    if (!host_leds_enabled) {
        return; // keyboard housekeeping restores the normal mode LEDs
    }
    if (!host_stats_active()) {
        return;
    }

    uint32_t now = timer_read32();
    heartbeat_advance(now);

    bool pwm_on = (now % HOST_LED_PWM_PERIOD_MS) < HOST_LED_PWM_ON_MS;

    writePin(LED_MAC_OS_PIN, cpu_active() && pwm_on);
    writePin(LED_WIN_LOCK_PIN, hb_on && pwm_on);
}
