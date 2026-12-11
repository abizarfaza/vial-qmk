/* Host-driven CPU indicators.
 *
 * LED2 (C10): CPU activity.  Lit while the host reports meaningful CPU usage,
 *             held for 150 ms so short bursts stay visible.
 * LED3 (C11): Heartbeat, matching the Linux heartbeat LED trigger used by
 *             SBC status LEDs (e.g. Orange Pi Zero 3).  The period follows
 *             the host's 1-minute load average: 1260 ms at idle down towards
 *             300 ms under load, with the two pulses separated by period/4.
 *
 * Host indicators are off by default.  HOST_LEDS (QK_KB_3) toggles them; when
 * disabled, the keyboard's normal Mac/Win and Win Lock LED logic takes over.
 *
 * Both LEDs are software-PWM dimmed to 1/16 duty (6.25%, 62.5 Hz) so they are
 * not glaring.  LED1 (Caps Lock) is left entirely to QMK.
 *
 * The host daemon sends a CPU activity level in byte 25 and loadavg*16 in
 * byte 26 of the existing 32-byte AUDIO_VIZ report (flag bit 0x01).
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

void host_leds_init(void);
void host_leds_set_enabled(bool enabled);
void host_leds_report(uint8_t cpu, uint8_t load16);
void host_leds_clear(void);
void host_leds_task(void);
