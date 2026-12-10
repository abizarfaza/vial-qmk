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
    SIDE_ANIM_COUNT,
};

enum custom_keycodes {
    SIDE_MODE = QK_KB_0,
    SIDE_PWR  = QK_KB_1,
};

typedef struct {
    uint8_t animation;
    uint8_t enabled;
} side_glow_config_t;

static side_glow_config_t side_glow = {
    .animation = SIDE_FOLLOW,
    .enabled   = 1,
};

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
        QK_BOOT, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, QK_CLEAR_EEPROM,  _______,
        _______, _______, _______, _______, _______, _______, _______, KC_P7,   KC_P8,   KC_P9,   KC_PAST, _______, _______, KC_NUM,           KC_INS,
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
    }
    return true;
}

void keyboard_post_init_user(void) {
    side_glow.animation = SIDE_FOLLOW;
    side_glow.enabled   = 1;
    if (eeconfig_is_kb_datablock_valid()) {
        eeconfig_read_kb_datablock(&side_glow, 0, sizeof(side_glow));
    }
    if (side_glow.animation >= SIDE_ANIM_COUNT) {
        side_glow.animation = SIDE_FOLLOW;
    }
    side_glow.enabled = side_glow.enabled ? 1 : 0;
}

void eeconfig_init_kb_datablock(void) {
    side_glow.animation = SIDE_FOLLOW;
    side_glow.enabled   = 1;
    eeconfig_update_kb_datablock(&side_glow, 0, sizeof(side_glow));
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

bool dip_switch_update_user(uint8_t index, bool active) {
    // The stock 5075 firmware uses the DIP switch to select Windows/macOS
    // default layers (0/1/3/4). This keymap only defines BASE/ALT, so ignore it.
    return false;
}
