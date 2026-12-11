/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

// This keymap defines two layers: BASE and ALT.
#undef DYNAMIC_KEYMAP_LAYER_COUNT
#define DYNAMIC_KEYMAP_LAYER_COUNT 2

#define VIAL_KEYBOARD_UID {0x83, 0x85, 0x35, 0x7A, 0xB4, 0xD8, 0x47, 0x4E}

// Use standard QMK keycode behavior instead of the stock 5075 keycode overrides.
#define DISABLE_5075_KEYCODES

// Persist the side-glow animation, power state, the animation to restore when
// leaving audio_viz, and the host-LED toggle (4 bytes) in the keyboard EEPROM
// datablock. The size doubles as the datablock version; bumping it invalidates
// stale saved state.
// v1: 1 byte, v2: 2 bytes, v3: animation list reworked, v4: audio_viz + previous animation + host LED toggle.
#define EECONFIG_KB_DATA_SIZE 4
