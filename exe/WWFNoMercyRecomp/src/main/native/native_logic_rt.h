// native_logic_rt.h -- shared declarations for native logic.c runtime & QA match services (native_logic_rt.cpp).
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// Runtime services: the heap, the ring-void guard, the Royal Rumble's HUD.
void logic_heap_service(void);
void logic_ring_void_guard(void);
void logic_rr_hud();
// QA match services (for test runs).
int32_t logic_qa_move_entry(uint32_t w, int32_t owner, int32_t entry);
int logic_qa_table_input(int32_t slot, uint16_t* held, uint16_t* pressed);
void logic_qa_bs_frame(int32_t s);
void logic_qa_pspecial_pad();
void logic_qa_pspecial_state();
void logic_qa_ringstage_pad();
void logic_qa_move_log();
void logic_qa_camera_probe(uint32_t q);
uint32_t logic_qa_cam_addr();

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_logic_rt_register_exports();
