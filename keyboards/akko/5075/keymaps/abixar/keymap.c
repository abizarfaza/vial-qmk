/* Copyright (C) 2023 jonylee@hfd
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include QMK_KEYBOARD_H
#include <lib/lib8tion/lib8tion.h>
#include "host_leds.h"

enum __layers {
    BASE,
    ALT,
};

enum side_glow_animations {
    SIDE_FOLLOW,
    SIDE_BREATHING,
    SIDE_RAINBOW_TTB,       // rainbow moving top to bottom
    SIDE_RAINBOW_BTT,       // rainbow moving bottom to top
    SIDE_RAINBOW_LD_RU,     // left strip down, right strip up
    SIDE_RAINBOW_LU_RD,     // left strip up, right strip down
    SIDE_CYCLE_ALL,         // all side LEDs change color together
    SIDE_CHEVRON_LTR,       // chevron, left strip leads
    SIDE_CHEVRON_RTL,       // chevron, right strip leads
    SIDE_MULTISPLASH,       // typing ripples, hue per ripple
    SIDE_SOLID_MULTISPLASH, // typing ripples, base hue
    AUDIO_VIZ_MODE,         // host-driven side VU + matrix wave
    SIDE_ANIM_COUNT,
};

enum custom_keycodes {
    SIDE_MODE = QK_KB_0,
    SIDE_PWR  = QK_KB_1,
    AUDIO_VIZ = QK_KB_2,
    HOST_LEDS = QK_KB_3,
};

typedef struct {
    uint8_t animation;
    uint8_t enabled;
    uint8_t prev_animation;
    uint8_t host_leds;
} side_glow_config_t;

static side_glow_config_t side_glow = {
    .animation      = SIDE_FOLLOW,
    .enabled        = 1,
    .prev_animation = SIDE_FOLLOW,
    .host_leds      = 0,
};

#define AUDIO_VIZ_CMD 0x55
#define AUDIO_VIZ_BANDS 22
#define AUDIO_VIZ_REPORT_SIZE 32
#define AUDIO_VIZ_TIMEOUT_MS 2000
#define AUDIO_VIZ_FLAG_END 0x80
#define AUDIO_VIZ_FLAG_STATS 0x01

// Side VU hue anchors (0-255). Green/yellow cover the lower ~70% of the
// level range; full red is reached at ~94%.
#define AUDIO_VIZ_VU_GREEN 85
#define AUDIO_VIZ_VU_YELLOW 43
#define AUDIO_VIZ_VU_RED_START 179 // ~70%
#define AUDIO_VIZ_VU_RED_FULL 240  // ~94%

// Host -> keyboard report: [0x55, overall, flags, band0..band21, 0...]

static uint8_t  audio_viz_bands[AUDIO_VIZ_BANDS];
static uint8_t  audio_viz_level;
static uint32_t audio_viz_last;
static bool     audio_viz_seen;

static bool audio_viz_active(void) {
    return audio_viz_seen && timer_elapsed32(audio_viz_last) < AUDIO_VIZ_TIMEOUT_MS;
}

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [BASE] = LAYOUT( /* Base */
        KC_ESC,  KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  KC_PSCR,          KC_MUTE,
        KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC,          KC_DEL,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS,          KC_PGUP,
        LT(1, KC_CAPS), KC_A, KC_S, KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT,          KC_ENT,           KC_PGDN,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH,          KC_RSFT, KC_UP,   KC_RGUI,
        KC_LCTL, KC_LGUI, KC_LALT,                   KC_SPC,                             KC_RALT, MO(1),   KC_RCTL,          KC_LEFT, KC_DOWN, KC_RGHT
    ),

    [ALT] = LAYOUT( /* Alt */
        QK_BOOT, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, QK_CLEAR_EEPROM,  AUDIO_VIZ,
        HOST_LEDS, _______, _______, _______, _______, _______, _______, KC_P7,   KC_P8,   KC_P9,   KC_PAST, _______, _______, KC_NUM,           KC_INS,
        _______, _______, RGB_HUI, _______, _______, _______, _______, KC_P4,   KC_P5,   KC_P6,   KC_PMNS, _______, SIDE_PWR, SIDE_MODE,          KC_HOME,
        _______, RGB_SAD, RGB_HUD, RGB_SAI, _______, _______, _______, KC_P1,   KC_P2,   KC_P3,   KC_PPLS, _______,          RGB_TOG,          KC_END,
        KC_MPRV, RGB_VAD, RGB_VAI, _______, _______, _______, _______, KC_P0,   KC_PDOT, KC_PENT, KC_PSLS,          KC_MNXT, RGB_SPI, _______,
        _______, _______, _______,                   KC_MPLY,                            _______, _______, _______,          RGB_RMOD, RGB_SPD, RGB_MOD
    ),
};

#if defined(ENCODER_MAP_ENABLE)
const uint16_t PROGMEM encoder_map[][NUM_ENCODERS][NUM_DIRECTIONS] = {
    [BASE] = { ENCODER_CCW_CW(KC_VOLD, KC_VOLU) },
    [ALT]  = { ENCODER_CCW_CW(KC_BRID, KC_BRIU) },
};
#endif

void raw_hid_receive_kb(uint8_t *data, uint8_t length) {
    if (length == AUDIO_VIZ_REPORT_SIZE && data[0] == AUDIO_VIZ_CMD) {
        if (data[2] & AUDIO_VIZ_FLAG_END) {
            audio_viz_seen = false;
            host_leds_clear();
            return;
        }
        audio_viz_level = data[1];
        for (uint8_t i = 0; i < AUDIO_VIZ_BANDS; i++) {
            audio_viz_bands[i] = data[3 + i];
        }
        if (data[2] & AUDIO_VIZ_FLAG_STATS) {
            host_leds_report(data[25], data[26]);
        }
        audio_viz_last = timer_read32();
        audio_viz_seen = true;
        return;
    }
    data[0] = 0xFF; // id_unhandled, matching the weak via.c default
}

// AUDIO_VIZ reports are one-way host->keyboard data; do not echo them, so
// Vial's raw HID request/response stream is not interleaved with audio data.
bool via_raw_hid_should_echo(uint8_t *data, uint8_t length) {
    return !(length == AUDIO_VIZ_REPORT_SIZE && data[0] == AUDIO_VIZ_CMD);
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    switch (keycode) {
        case SIDE_MODE:
            if (record->event.pressed) {
                side_glow.animation = (side_glow.animation + 1) % SIDE_ANIM_COUNT;
                eeconfig_update_kb_datablock(&side_glow, 0, sizeof(side_glow));
            }
            return false;
        case SIDE_PWR:
            if (record->event.pressed) {
                side_glow.enabled = !side_glow.enabled;
                eeconfig_update_kb_datablock(&side_glow, 0, sizeof(side_glow));
            }
            return false;
        case AUDIO_VIZ:
            if (record->event.pressed) {
                if (side_glow.animation == AUDIO_VIZ_MODE) {
                    side_glow.animation = side_glow.prev_animation;
                    if (side_glow.animation >= SIDE_ANIM_COUNT || side_glow.animation == AUDIO_VIZ_MODE) {
                        side_glow.animation = SIDE_FOLLOW;
                    }
                } else {
                    side_glow.prev_animation = side_glow.animation;
                    side_glow.animation      = AUDIO_VIZ_MODE;
                    side_glow.enabled        = 1;
                }
                eeconfig_update_kb_datablock(&side_glow, 0, sizeof(side_glow));
            }
            return false;
        case HOST_LEDS:
            if (record->event.pressed) {
                side_glow.host_leds = !side_glow.host_leds;
                host_leds_set_enabled(side_glow.host_leds);
                eeconfig_update_kb_datablock(&side_glow, 0, sizeof(side_glow));
            }
            return false;
    }
    return true;
}

void keyboard_post_init_user(void) {
    side_glow.animation      = SIDE_FOLLOW;
    side_glow.enabled        = 1;
    side_glow.prev_animation = SIDE_FOLLOW;
    if (eeconfig_is_kb_datablock_valid()) {
        eeconfig_read_kb_datablock(&side_glow, 0, sizeof(side_glow));
    }
    if (side_glow.animation >= SIDE_ANIM_COUNT) {
        side_glow.animation = SIDE_FOLLOW;
    }
    if (side_glow.prev_animation >= SIDE_ANIM_COUNT || side_glow.prev_animation == AUDIO_VIZ_MODE) {
        side_glow.prev_animation = SIDE_FOLLOW;
    }
    side_glow.enabled = side_glow.enabled ? 1 : 0;
    side_glow.host_leds = (side_glow.host_leds == 1) ? 1 : 0;
    host_leds_init();
    host_leds_set_enabled(side_glow.host_leds);
}

void housekeeping_task_user(void) {
    host_leds_task();
}

void eeconfig_init_kb_datablock(void) {
    side_glow.animation      = SIDE_FOLLOW;
    side_glow.enabled        = 1;
    side_glow.prev_animation = SIDE_FOLLOW;
    side_glow.host_leds      = 0;
    host_leds_set_enabled(false);
    eeconfig_update_kb_datablock(&side_glow, 0, sizeof(side_glow));
}

static uint8_t audio_viz_vu_hue(uint8_t level) {
    if (level <= AUDIO_VIZ_VU_RED_START) {
        return AUDIO_VIZ_VU_GREEN - (uint8_t)(((uint16_t)level * (AUDIO_VIZ_VU_GREEN - AUDIO_VIZ_VU_YELLOW)) / AUDIO_VIZ_VU_RED_START);
    }
    if (level >= AUDIO_VIZ_VU_RED_FULL) {
        return 0;
    }
    return AUDIO_VIZ_VU_YELLOW - (uint8_t)(((uint16_t)(level - AUDIO_VIZ_VU_RED_START) * AUDIO_VIZ_VU_YELLOW) / (AUDIO_VIZ_VU_RED_FULL - AUDIO_VIZ_VU_RED_START));
}

static void render_audio_viz(uint8_t led_min, uint8_t led_max) {
    uint8_t time     = scale16by8(g_rgb_timer, qadd8(rgb_matrix_config.speed / 4, 1));
    uint8_t global_v = rgb_matrix_config.hsv.v;

    hsv_t vu     = {.h = audio_viz_vu_hue(audio_viz_level), .s = 255, .v = scale8(audio_viz_level, global_v)};
    rgb_t vu_rgb = hsv_to_rgb(vu);

    for (uint8_t i = led_min; i < led_max; i++) {
        if (g_led_config.flags[i] & LED_FLAG_UNDERGLOW) {
            rgb_matrix_set_color(i, vu_rgb.r, vu_rgb.g, vu_rgb.b);
        } else if (g_led_config.flags[i] & LED_FLAG_KEYLIGHT) {
            uint8_t  x      = g_led_config.point[i].x;
            uint8_t  y      = g_led_config.point[i].y;
            uint8_t  band   = ((uint16_t)x * (AUDIO_VIZ_BANDS - 1)) / 224;
            if (band >= AUDIO_VIZ_BANDS) {
                band = AUDIO_VIZ_BANDS - 1;
            }
            uint8_t  level  = audio_viz_bands[band];
            uint16_t height = (y >= 64) ? 0 : (((uint16_t)(64 - y) * 255) / 64);
            if (level > 0 && (uint16_t)level + 5 >= height) {
                hsv_t key = {.h = (uint8_t)(time + band * 10), .s = 255, .v = scale8(level, global_v)};
                rgb_t rgb = hsv_to_rgb(key);
                rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
            } else {
                rgb_matrix_set_color(i, 0, 0, 0);
            }
        } else {
            rgb_matrix_set_color(i, 0, 0, 0);
        }
    }
}

bool rgb_matrix_indicators_advanced_user(uint8_t led_min, uint8_t led_max) {
    if (!side_glow.enabled) {
        for (uint8_t i = led_min; i < led_max; i++) {
            if (g_led_config.flags[i] & LED_FLAG_UNDERGLOW) {
                rgb_matrix_set_color(i, 0, 0, 0);
            }
        }
        return true;
    }

    if (side_glow.animation == SIDE_FOLLOW) {
        return true;
    }
#ifdef RGB_MATRIX_EFFECT_VIALRGB_DIRECT
    if (rgb_matrix_config.mode == RGB_MATRIX_VIALRGB_DIRECT) {
        return true;
    }
#endif

    if (side_glow.animation == AUDIO_VIZ_MODE) {
        if (!audio_viz_active()) {
            return true; // no recent host data: let the normal effect show
        }
        render_audio_viz(led_min, led_max);
        return true;
    }

    uint8_t time = scale16by8(g_rgb_timer, qadd8(rgb_matrix_config.speed / 4, 1));
    for (uint8_t i = led_min; i < led_max; i++) {
        if (!(g_led_config.flags[i] & LED_FLAG_UNDERGLOW)) {
            continue;
        }

        hsv_t hsv = rgb_matrix_config.hsv;
        switch (side_glow.animation) {
            case SIDE_BREATHING:
                hsv.v = scale8(abs8(sin8(time / 2) - 128) * 2, hsv.v);
                break;
            case SIDE_RAINBOW_TTB:
            case SIDE_RAINBOW_BTT:
            case SIDE_RAINBOW_LD_RU:
            case SIDE_RAINBOW_LU_RD: {
                bool   left = (g_led_config.point[i].x == 0);
                int8_t dir;
                switch (side_glow.animation) {
                    case SIDE_RAINBOW_TTB:
                        dir = -1;
                        break;
                    case SIDE_RAINBOW_BTT:
                        dir = 1;
                        break;
                    case SIDE_RAINBOW_LD_RU:
                        dir = left ? -1 : 1;
                        break;
                    default: // SIDE_RAINBOW_LU_RD
                        dir = left ? 1 : -1;
                        break;
                }
                hsv.h += (uint8_t)(g_led_config.point[i].y * 4 + dir * time);
                break;
            }
            case SIDE_CYCLE_ALL:
                hsv.h += time;
                break;
            case SIDE_CHEVRON_LTR:
            case SIDE_CHEVRON_RTL: {
                int16_t x   = (side_glow.animation == SIDE_CHEVRON_LTR) ? g_led_config.point[i].x : (224 - g_led_config.point[i].x);
                int16_t off = abs8((int8_t)(g_led_config.point[i].y - 32)) + x - time;
                hsv.h += (uint8_t)off;
                break;
            }
#ifdef RGB_MATRIX_KEYREACTIVE_ENABLED
            case SIDE_MULTISPLASH:
            case SIDE_SOLID_MULTISPLASH: {
                hsv.v          = 0;
                uint8_t count = g_last_hit_tracker.count;
                for (uint8_t j = 0; j < count; j++) {
                    int16_t  dx     = (int16_t)g_led_config.point[i].x - g_last_hit_tracker.x[j];
                    int16_t  dy     = (int16_t)g_led_config.point[i].y - g_last_hit_tracker.y[j];
                    uint8_t  dist   = sqrt16(dx * dx + dy * dy);
                    uint16_t tick   = scale16by8(g_last_hit_tracker.tick[j], qadd8(rgb_matrix_config.speed, 1));
                    uint16_t effect = tick - dist;
                    if (effect > 255) {
                        effect = 255;
                    }
                    if (side_glow.animation == SIDE_MULTISPLASH) {
                        hsv.h += (uint8_t)effect;
                    }
                    hsv.v = qadd8(hsv.v, 255 - effect);
                }
                hsv.v = scale8(hsv.v, rgb_matrix_config.hsv.v);
                break;
            }
#endif
            default:
                continue;
        }

        rgb_t rgb = hsv_to_rgb(hsv);
        rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
    }
    return true;
}


