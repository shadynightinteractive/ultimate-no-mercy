// native_story_rt.h -- shared declarations for the native Custom Story runtime migrated from mod/src/story.c.
#pragma once

#include <cstdint>
#include <string>
#include "json/json.hpp"
#include "recomp.h"

namespace native {

// The Custom Story runtime: installed and stopped; the list (rescan, count, a story's title, belt and error
// text); a built-in story started; its frame; and its QA, save and co-call entries.
void story_install_direct(void);
void story_stop_direct(void);
int story_active_direct();
void story_rescan_direct();
int story_count_direct();
const char* story_title_direct(int i);
int story_belt_direct(int i);
int story_error_direct(int i, char* buf, int len);
int story_start_builtin_direct(int i);
int story_start_json_direct(const nlohmann::json& st, std::string* err_out = nullptr);
void story_set_career_cutscene_mode(bool on);
bool story_in_career_cutscene_mode();
void story_set_stage_promo_mode(bool on);
bool story_stage_promo_mode();
void story_frame_direct(int keep);
int story_xarena_direct();
void story_qa_direct(uint32_t q);
// Save-record swap around a save write.
void story_save_swap(int before);
int32_t story_co_call(uint32_t how, int32_t a1);
int teams_co_call_direct(void);

// Pure C++ Story Runtime table accessors (zero RDRAM overlay overwrites):
uint32_t story_node_addr(uint32_t node_index);
uint32_t story_part_addr(uint32_t part_index);
uint32_t story_scene_addr(uint32_t scene_index);
uint32_t story_cmd_addr(uint32_t cmd_index);
uint32_t story_string_addr(uint32_t string_index);
uint16_t story_first_node_for_belt(int32_t belt);
bool story_node_chapter_override(int32_t node, int32_t* out_val);
bool story_percent_seen_override(int32_t belt, int32_t* out_val);
void story_resolve_slots_rt();

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_story_rt_register_exports();
