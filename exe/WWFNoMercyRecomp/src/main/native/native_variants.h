// native_variants.h -- shared declarations for the native family/variant manager (native_variants.cpp).
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// Families and variants, by wrestler id: who is hidden, a slot's heir, a variant's base, whether two are the same
// person, a family's size and members, a member or look picked, and the select screen's steps.
int variant_wrestler_hidden(uint16_t id);
int variants_any_hidden();
uint16_t variant_slot_heir(uint16_t id);
int variant_hidden(uint16_t id);
int variants_removed_with(uint16_t base);
uint32_t variant_base_of(uint16_t id);
int same_person(uint16_t a, uint16_t b);
int variant_same_man(uint16_t a, uint16_t b);
int variant_family_n(uint16_t id);
uint16_t variant_family_at(uint16_t id, int j);
uint16_t variant_pick_member(uint16_t id, uint32_t r);
int variant_shown_look(uint16_t id, int look);
void variant_random_pick(uint32_t id, uint32_t page);
int32_t sel_type_step(uint32_t id, int32_t c, int32_t dir, uint32_t row);
void variant_select_frame_direct(uint32_t rec);
uint16_t variant_box_for_direct(uint16_t id, int look);
uint16_t variant_cursor_box_direct();

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_variants_register_exports();
