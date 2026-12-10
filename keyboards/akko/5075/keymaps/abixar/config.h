/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

// This keymap defines two layers: BASE and ALT.
#undef DYNAMIC_KEYMAP_LAYER_COUNT
#define DYNAMIC_KEYMAP_LAYER_COUNT 2

#define VIAL_KEYBOARD_UID {0x83, 0x85, 0x35, 0x7A, 0xB4, 0xD8, 0x47, 0x4E}

// Use standard QMK keycode behavior instead of the stock 5075 keycode overrides.
#define DISABLE_5075_KEYCODES

// Persist the side-glow animation and power state (2 bytes) in the keyboard EEPROM datablock.
// The size doubles as the datablock version; bumping it invalidates stale saved state.
// v1: 1 byte (mode only), v2: 2 bytes, v3: animation list reworked (11 modes).
#define EECONFIG_KB_DATA_SIZE 3
