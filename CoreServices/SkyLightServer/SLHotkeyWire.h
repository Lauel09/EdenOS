/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C hotkey registry, symbolic hotkey table and match helpers
 * (P1-LIVE-80 slice 2g). */
#ifndef SL_HOTKEY_WIRE_H
#define SL_HOTKEY_WIRE_H

#include <stdint.h>
#include <string.h>

#define SL_HOTKEY_MAX 256
#define SL_HOTKEY_SYM_COUNT 0x109u
#define SL_HOTKEY_MODE_SLOTS 64
#define SL_HOTKEY_SYMREG_MAX 128
#define SL_HOTKEY_MOD_MASK 0x1e0000u

typedef struct sl_hotkey_sym_default {
    uint8_t valid;
    uint16_t chr;
    uint16_t keycode;
    uint32_t mods;
    uint8_t enabled;
} sl_hotkey_sym_default_t;

#include "SLHotkeyDefaults.h"

typedef struct sl_hotkey_entry {
    int used;
    uint32_t owner;
    uint64_t id;
    uint16_t key;
    uint16_t mods;
    uint32_t flags;
    uint32_t type;
    int disabled;
} sl_hotkey_entry_t;

typedef struct sl_hotkey_mode_entry {
    int used;
    uint32_t owner;
    uint32_t mode;
} sl_hotkey_mode_entry_t;

typedef struct sl_hotkey_sym_entry {
    int valid;
    uint16_t key;
    uint16_t mods;
    uint32_t flags;
    int enabled;
} sl_hotkey_sym_entry_t;

typedef struct sl_hotkey_symreg_entry {
    int used;
    uint32_t owner;
    uint64_t id;
    uint32_t sym;
} sl_hotkey_symreg_entry_t;

typedef struct sl_hotkey_registry {
    sl_hotkey_entry_t keys[SL_HOTKEY_MAX];
    sl_hotkey_mode_entry_t modes[SL_HOTKEY_MODE_SLOTS];
    sl_hotkey_sym_entry_t sym[SL_HOTKEY_SYM_COUNT];
    sl_hotkey_symreg_entry_t symreg[SL_HOTKEY_SYMREG_MAX];
} sl_hotkey_registry_t;

static inline uint32_t sl_hk_rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline uint64_t sl_hk_rd64(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline void sl_hotkey_registry_init(sl_hotkey_registry_t *reg) {
    memset(reg, 0, sizeof(*reg));
    for (uint32_t i = 0; i < SL_HOTKEY_SYM_COUNT; i++) {
        const sl_hotkey_sym_default_t *d = &g_sl_hotkey_sym_defaults[i];
        reg->sym[i].valid = d->valid;
        reg->sym[i].key = d->chr;
        reg->sym[i].mods = d->keycode;
        reg->sym[i].flags = d->mods;
        reg->sym[i].enabled = d->enabled;
    }
}

static inline int sl_hotkey_find(const sl_hotkey_registry_t *reg, uint32_t owner, uint64_t id) {
    for (int i = 0; i < SL_HOTKEY_MAX; i++)
        if (reg->keys[i].used && reg->keys[i].owner == owner && reg->keys[i].id == id)
            return i;
    return -1;
}

static inline int sl_hotkey_get(const sl_hotkey_registry_t *reg, uint32_t owner, uint64_t id,
                                uint32_t *key, uint32_t *mods, uint32_t *flags) {
    int i = sl_hotkey_find(reg, owner, id);
    if (i < 0)
        return 1007;
    if (key != NULL)
        *key = reg->keys[i].key;
    if (mods != NULL)
        *mods = reg->keys[i].mods;
    if (flags != NULL)
        *flags = reg->keys[i].flags;
    return 0;
}

static inline int sl_hotkey_set(sl_hotkey_registry_t *reg, uint32_t owner, uint64_t id,
                                uint32_t key, uint32_t mods, uint32_t flags) {
    int i = sl_hotkey_find(reg, owner, id);
    for (int k = 0; k < SL_HOTKEY_MAX && i < 0; k++)
        if (!reg->keys[k].used)
            i = k;
    if (i < 0)
        return 1000;
    if (!reg->keys[i].used) {
        reg->keys[i].type = 6;
        reg->keys[i].disabled = 0;
    }
    reg->keys[i].used = 1;
    reg->keys[i].owner = owner;
    reg->keys[i].id = id;
    reg->keys[i].key = (uint16_t)key;
    reg->keys[i].mods = (uint16_t)mods;
    reg->keys[i].flags = flags;
    return 0;
}

static inline int sl_hotkey_is_enabled(const sl_hotkey_registry_t *reg, uint32_t owner,
                                       uint64_t id) {
    int i = sl_hotkey_find(reg, owner, id);
    return i < 0 || !reg->keys[i].disabled;
}

static inline int sl_hotkey_set_enabled(sl_hotkey_registry_t *reg, uint32_t owner, uint64_t id,
                                        uint32_t enabled) {
    int i = sl_hotkey_find(reg, owner, id);
    if (i < 0)
        return 1007;
    reg->keys[i].disabled = enabled == 0;
    return 0;
}

static inline int sl_hotkey_get_type(const sl_hotkey_registry_t *reg, uint32_t owner, uint64_t id,
                                     uint32_t *type) {
    int i = sl_hotkey_find(reg, owner, id);
    if (type != NULL)
        *type = i < 0 ? 6u : (reg->keys[i].type & 0x1fu);
    return 0;
}

static inline int sl_hotkey_set_type(sl_hotkey_registry_t *reg, uint32_t owner, uint64_t id,
                                     uint32_t req_type) {
    int i = sl_hotkey_find(reg, owner, id);
    if (i < 0)
        return 1007;
    reg->keys[i].type = (reg->keys[i].type & 0x6eu) | (req_type & 0x11u);
    return 0;
}

static inline int sl_hotkey_remove(sl_hotkey_registry_t *reg, uint32_t owner, uint64_t id) {
    int i = sl_hotkey_find(reg, owner, id);
    int removed_sym = 0;
    for (int k = 0; k < SL_HOTKEY_SYMREG_MAX; k++) {
        if (reg->symreg[k].used && reg->symreg[k].owner == owner && reg->symreg[k].id == id) {
            reg->symreg[k].used = 0;
            removed_sym = 1;
        }
    }
    if (i < 0)
        return removed_sym ? 0 : 1007;
    reg->keys[i].used = 0;
    return 0;
}

static inline void sl_hotkey_set_mode(sl_hotkey_registry_t *reg, uint32_t owner, uint32_t mode) {
    int slot = -1;
    for (int i = 0; i < SL_HOTKEY_MODE_SLOTS; i++)
        if (reg->modes[i].used && reg->modes[i].owner == owner)
            slot = i;
    for (int i = 0; i < SL_HOTKEY_MODE_SLOTS && slot < 0; i++)
        if (!reg->modes[i].used)
            slot = i;
    if (slot >= 0) {
        reg->modes[slot].used = 1;
        reg->modes[slot].owner = owner;
        reg->modes[slot].mode = mode;
    }
}

static inline uint32_t sl_hotkey_get_mode(const sl_hotkey_registry_t *reg, uint32_t owner) {
    for (int i = 0; i < SL_HOTKEY_MODE_SLOTS; i++)
        if (reg->modes[i].used && reg->modes[i].owner == owner)
            return reg->modes[i].mode;
    return 0;
}

static inline int sl_hotkey_sym_option(sl_hotkey_registry_t *reg, uint32_t owner, uint64_t id,
                                       uint32_t sym) {
    if (sym >= SL_HOTKEY_SYM_COUNT)
        return 1001;
    int slot = -1;
    for (int i = 0; i < SL_HOTKEY_SYMREG_MAX; i++)
        if (reg->symreg[i].used && reg->symreg[i].owner == owner && reg->symreg[i].sym == sym)
            slot = i;
    for (int i = 0; i < SL_HOTKEY_SYMREG_MAX && slot < 0; i++)
        if (!reg->symreg[i].used)
            slot = i;
    if (slot < 0)
        return 1000;
    reg->symreg[slot].used = 1;
    reg->symreg[slot].owner = owner;
    reg->symreg[slot].id = id;
    reg->symreg[slot].sym = sym;
    return 0;
}

static inline int sl_hotkey_sym_value(const sl_hotkey_registry_t *reg, uint32_t id, uint32_t *key,
                                      uint32_t *mods, uint32_t *flags) {
    if (id >= SL_HOTKEY_SYM_COUNT || !reg->sym[id].valid)
        return 1007;
    if (key != NULL)
        *key = reg->sym[id].key;
    if (mods != NULL)
        *mods = reg->sym[id].mods;
    if (flags != NULL)
        *flags = reg->sym[id].flags;
    return 0;
}

static inline int sl_hotkey_sym_set_value(sl_hotkey_registry_t *reg, uint32_t id, uint32_t key,
                                          uint32_t mods, uint32_t flags) {
    if (id >= SL_HOTKEY_SYM_COUNT)
        return 1001;
    if (key == 0 && mods == 0 && flags == 0)
        return 1001;
    reg->sym[id].valid = 1;
    reg->sym[id].key = (uint16_t)key;
    reg->sym[id].mods = (uint16_t)mods;
    reg->sym[id].flags = flags;
    return 0;
}

static inline int sl_hotkey_sym_is_enabled(const sl_hotkey_registry_t *reg, uint32_t id) {
    return id < SL_HOTKEY_SYM_COUNT && reg->sym[id].enabled;
}

static inline int sl_hotkey_sym_set_enabled(sl_hotkey_registry_t *reg, uint32_t id,
                                            uint32_t enabled) {
    if (id >= SL_HOTKEY_SYM_COUNT)
        return 1001;
    reg->sym[id].enabled = enabled != 0;
    return 0;
}

/* Returns 1 with the matched owner and id, or 0 when the chord is unused. */
static inline int sl_hotkey_match(const sl_hotkey_registry_t *reg, uint32_t keycode, uint32_t flags,
                                  uint32_t *owner, uint64_t *id) {
    for (int i = 0; i < SL_HOTKEY_SYMREG_MAX; i++) {
        if (!reg->symreg[i].used)
            continue;
        uint32_t k = reg->symreg[i].sym;
        if (k < SL_HOTKEY_SYM_COUNT && reg->sym[k].valid && reg->sym[k].enabled &&
            reg->sym[k].mods == keycode &&
            (reg->sym[k].flags & SL_HOTKEY_MOD_MASK) == (flags & SL_HOTKEY_MOD_MASK)) {
            if (owner != NULL)
                *owner = reg->symreg[i].owner;
            if (id != NULL)
                *id = reg->symreg[i].id;
            return 1;
        }
    }
    for (int i = 0; i < SL_HOTKEY_MAX; i++) {
        if (reg->keys[i].used && !reg->keys[i].disabled && reg->keys[i].mods == keycode &&
            (reg->keys[i].flags & SL_HOTKEY_MOD_MASK) == (flags & SL_HOTKEY_MOD_MASK)) {
            if (owner != NULL)
                *owner = reg->keys[i].owner;
            if (id != NULL)
                *id = reg->keys[i].id;
            return 1;
        }
    }
    return 0;
}

static inline void sl_hotkey_owner_cleanup(sl_hotkey_registry_t *reg, uint32_t owner) {
    for (int i = 0; i < SL_HOTKEY_MAX; i++)
        if (reg->keys[i].used && reg->keys[i].owner == owner)
            reg->keys[i].used = 0;
    for (int i = 0; i < SL_HOTKEY_SYMREG_MAX; i++)
        if (reg->symreg[i].used && reg->symreg[i].owner == owner)
            reg->symreg[i].used = 0;
    for (int i = 0; i < SL_HOTKEY_MODE_SLOTS; i++)
        if (reg->modes[i].used && reg->modes[i].owner == owner)
            reg->modes[i].used = 0;
}

#endif /* SL_HOTKEY_WIRE_H */
