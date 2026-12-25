// native_hooks_bodies.inc -- Native bodies for frame display-list submission and in-match
// moveset unpacking, included by native_hooks.cpp.

namespace {

// RSP microcode text/data pairs, DRAM stack, and yield buffer addresses derived from stock symbols.
constexpr u32 kRspUcodeText0 = nm::addr::rsp_boot_code_end + 0xC60u;
constexpr u32 kRspUcodeText1 = nm::addr::rsp_boot_code_end + 0x2000u;
constexpr u32 kRspUcodeData0 = nm::addr::audio_mgr_heap_tag + 0x2B0u;
constexpr u32 kRspUcodeData1 = nm::addr::audio_mgr_heap_tag + 0x6D0u;
constexpr u32 kRspDramStack = nm::addr::graphics_task_record_ptrs + 0x10u;
constexpr u32 kRspYieldBuffer = kRspDramStack + 0x400u;

// Typed view over an N64 OSTask RSP task descriptor (0x40 bytes, offsets 0x00..0x3C).
struct GfxTaskView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    Ref<s32> type() const { return at<s32>(0x00); }
    Ref<s32> flags() const { return at<s32>(0x04); }
    Ref<s32> ucode_boot() const { return at<s32>(0x08); }
    Ref<s32> ucode_boot_size() const { return at<s32>(0x0C); }
    Ref<s32> ucode() const { return at<s32>(0x10); }
    Ref<s32> ucode_size() const { return at<s32>(0x14); }
    Ref<s32> ucode_data() const { return at<s32>(0x18); }
    Ref<s32> ucode_data_size() const { return at<s32>(0x1C); }
    Ref<s32> dram_stack() const { return at<s32>(0x20); }
    Ref<s32> dram_stack_size() const { return at<s32>(0x24); }
    Ref<s32> output_buff() const { return at<s32>(0x28); }
    Ref<s32> output_buff_size() const { return at<s32>(0x2C); }
    Ref<s32> data_ptr() const { return at<s32>(0x30); }
    Ref<s32> data_size() const { return at<s32>(0x34); }
    Ref<s32> yield_data_ptr() const { return at<s32>(0x38); }
    Ref<s32> yield_data_size() const { return at<s32>(0x3C); }
};

// Typed view over an N64 OSScTask scheduler record wrapping a GfxTaskView at +0x10.
struct SchedGfxTaskView : nm::view::OSScTaskView {
    explicit constexpr SchedGfxTaskView(u32 addr) : nm::view::OSScTaskView(addr) {}
    Ref<s32> flags() const { return at<s32>(0x08); }
    Ref<s32> framebuffer() const { return at<s32>(0x0C); }
    GfxTaskView list() const { return GfxTaskView(a + 0x10u); }
};

// Typed view over a 0x24-byte unpacked move record in the per-slot table or shared record buffer.
struct MoveRecordSlotView : nm::view::MoveRecordView {
    explicit constexpr MoveRecordSlotView(u32 addr) : nm::view::MoveRecordView(addr) {}
    static constexpr u32 kStride = 0x24u;
    template <class I>
    constexpr MoveRecordSlotView operator[](I idx) const {
        return MoveRecordSlotView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> header_word(s32 idx) const { return at<s16>(idx * 2); }
    Ref<s8> param_byte(s32 offset) const { return at<s8>(offset); }
    Ref<s32> raw_word(s32 idx) const { return at<s32>(idx * 4); }
    // Clears the header halfwords, parameter bytes (0x06..0x1A), and flags word of one record.
    void clear() const {
        for (s32 i = 0; i < 3; ++i) {
            header_word(i) = 0;
        }
        for (s32 off = 0x06; off <= 0x1A; ++off) {
            param_byte(off) = 0;
        }
        flags() = 0;
    }
    // Copies all nine 32-bit words (0x24 bytes) from `src` into this move record slot.
    void copy_from(MoveRecordSlotView src) const {
        for (s32 i = 0; i < 9; ++i) {
            raw_word(i) = src.raw_word(i);
        }
    }
};

// Typed view over a 10-byte packed moveset slot-list entry (target slot plus four choice table IDs).
struct MovesetSlotListEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0xAu;
    template <class I>
    constexpr MovesetSlotListEntryView operator[](I idx) const {
        return MovesetSlotListEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> move_slot() const { return at<s16>(0x00); }
    Ref<s16> choice_table_id(s32 idx) const { return at<s16>(0x02 + idx * 2); }
};

// Typed view over a 6-byte fixed moveset entry (target slot, choice table ID, entry index).
struct MovesetFixedEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x6u;
    template <class I>
    constexpr MovesetFixedEntryView operator[](I idx) const {
        return MovesetFixedEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> move_slot() const { return at<s16>(0x00); }
    Ref<s16> table_id() const { return at<s16>(0x02); }
    Ref<s16> entry_index() const { return at<s16>(0x04); }
};

// Typed view over a 6-byte derived moveset entry (source slot, target slot or negative count, move ID delta).
struct MovesetDerivedEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x6u;
    template <class I>
    constexpr MovesetDerivedEntryView operator[](I idx) const {
        return MovesetDerivedEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> source_slot() const { return at<s16>(0x00); }
    Ref<s16> target_slot() const { return at<s16>(0x02); }
    Ref<s16> move_id_delta() const { return at<s16>(0x04); }
};

// Typed view over an 8-byte moveset ability-bit entry (slot index at +0x00, bit mask at +0x04).
struct MovesetAbilityBitEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x8u;
    template <class I>
    constexpr MovesetAbilityBitEntryView operator[](I idx) const {
        return MovesetAbilityBitEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> move_slot() const { return at<s16>(0x00); }
    Ref<s32> bit_mask() const { return at<s32>(0x04); }
};

// Closes the frame's display list and hands it to the scheduler: writes the full-sync and end-of-list
// commands at arg1, fills in the RSP graphics task of this frame's block, queues it, and flips the frame index.
// arg0 = framebuffer word, arg2 = swap request, arg3 = which microcode pair to run.
static void hooks_frame_list_end_body(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3) {
    // The game alternates between two per-frame graphics blocks; pick this frame's.
    const s32 frame_index = nm::colour_tint_frame();
    const s32 framebuffer_word = *arg0;
    const u32 frame_block =
        nm::ref<u32>(nm::addr::graphics_task_record_ptrs + static_cast<u32>(frame_index * 4));
    // Terminate the list: full sync, then end of display list.
    const nm::view::GfxView dl_tail(arg1);
    dl_tail[0].w0() = static_cast<s32>(0xE9000000u);
    dl_tail[0].w1() = 0;
    dl_tail[1].w0() = static_cast<s32>(0xDF000000u);
    dl_tail[1].w1() = 0;
    const s32 list_end = static_cast<s32>(dl_tail[2].addr());
    // RSP task header: graphics task, boot microcode and its size, yield buffer.
    const SchedGfxTaskView sched_task(frame_block + 0x2EE0u);
    const GfxTaskView os_task = sched_task.list();
    os_task.type() = 1;
    os_task.flags() = 2;
    os_task.ucode_boot_size() =
        static_cast<s32>(nm::addr::rsp_boot_code_end - nm::addr::rsp_boot_code);
    os_task.yield_data_ptr() = static_cast<s32>(kRspYieldBuffer);
    os_task.ucode_boot() = static_cast<s32>(nm::addr::rsp_boot_code);
    os_task.output_buff() = 0;
    os_task.output_buff_size() = 0;
    os_task.yield_data_size() = 0xC00;
    // Two microcode/data pairs; the low 16 bits of arg3 pick which one runs.
    if (static_cast<s16>(arg3) == 0) {
        os_task.ucode() = static_cast<s32>(kRspUcodeText0);
        os_task.ucode_data() = static_cast<s32>(kRspUcodeData0);
    } else {
        os_task.ucode() = static_cast<s32>(kRspUcodeText1);
        os_task.ucode_data() = static_cast<s32>(kRspUcodeData1);
    }
    const s32 list_frame_index = nm::colour_tint_frame();
    // Microcode size, data size, and the RSP stack.
    os_task.ucode_size() = 0x1000;
    os_task.ucode_data_size() = 0x800;
    os_task.dram_stack() = static_cast<s32>(kRspDramStack);
    os_task.dram_stack_size() = 0x400;
    const u32 frame_entry =
        nm::addr::graphics_task_record_ptrs + static_cast<u32>(list_frame_index * 4);
    // Display list start and byte length (end minus start, in whole 8-byte commands).
    const s32 list_base = game::frame_display_list_base(frame_entry);
    os_task.data_ptr() = list_base;
    const s32 list_base_again = game::frame_display_list_base(frame_entry);
    os_task.data_size() =
        static_cast<s32>((static_cast<s32>(static_cast<u32>(list_end - list_base_again) << 0xDu) >> 0x10) * 8);
    // Scheduler record in front of the task: no next task, flags by swap request, framebuffer.
    sched_task.next() = 0;
    const s32 sched_flags = (static_cast<s16>(arg2) != 0) ? 0x63 : 3;
    sched_task.flags() = sched_flags;
    sched_task.framebuffer() = framebuffer_word;
    native::rom_os_writeback_dcache();
    native::sh_send_graphics_task(static_cast<s32>(sched_task.addr()));
    // Advance the frame index modulo 2 (signed remainder, exactly as the original computes it).
    const u32 frame_index_bits = nm::ref<u16>(nm::addr::colour_tint_frame);
    const s32 next_frame_raw = static_cast<s32>(frame_index_bits + 1u);
    const s32 next_frame = static_cast<s32>(static_cast<s16>(next_frame_raw));
    const s32 next_frame_parity = next_frame -
        ((static_cast<s32>(next_frame + static_cast<s32>((static_cast<u32>(next_frame_raw) << 0x10u) >> 0x1Fu)) >> 1) * 2);
    nm::colour_tint_frame() = static_cast<s16>(next_frame_parity);
}

// Builds one wrestler slot's move tables from its packed moveset: clears the slot's tables, decodes each
// packed choice, fills the fixed, derived and extra entries, then collects ability bits into the match info record.
// arg0 = slot, arg1 = packed bit source, arg2 = match info record.
static void hooks_match_moves_body(s32 arg0, s32 arg1, P<void> arg2) {
    const nm::view::MatchInfoView match_info(arg2);
    const s32 saved_bit_source = arg1;
    const u32 slot_word_offset = static_cast<u32>(arg0 * 0x448);
    const P<s16> slot_move_ids(slot_word_offset + nm::addr::slot_moveset_move_ids);
    const P<s16> slot_variants(slot_word_offset + nm::addr::slot_move_variant_table);
    const P<s8> slot_move_flags(static_cast<u32>(arg0 * 0x224) + nm::addr::slot_move_records);
    const MoveRecordSlotView slot_records(
        static_cast<u32>(arg0 * 0x4D10) + nm::addr::slot_move_record_table);

    // Wipe the slot's 0x224 move records (0x24 bytes each) with their flags, move ids and variants.
    for (s32 clear_idx = 0; clear_idx < 0x224; ++clear_idx) {
        slot_records[clear_idx].clear();
        slot_move_flags[clear_idx] = 0;
        slot_move_ids[clear_idx] = 0;
        slot_variants[clear_idx] = 0;
    }

    // Source records sit in the shared record buffer; an ability flag picks which slot list applies.
    const MoveRecordSlotView record_buffer(static_cast<u32>(nm::record_buffer()));
    const MovesetSlotListEntryView slot_list(
        (match_info.ability_bits() & 2)
            ? nm::ref<u32>(nm::addr::moveset_slot_lists + 4u)
            : nm::ref<u32>(nm::addr::moveset_slot_lists));
    native::maf_read_bits_msb_first(0, 0, 0);

    // Packed choices: each list entry names a move slot and four candidate choice tables.
    for (s32 list_idx = 0; slot_list[list_idx].move_slot() != -1; ++list_idx) {
        const MovesetSlotListEntryView entry = slot_list[list_idx];
        // The widest of the entry's four choice tables decides how many bits it takes.
        s32 bit_width = 0;
        for (s32 choice_idx = 0; choice_idx < 4; ++choice_idx) {
            const s32 table_id = entry.choice_table_id(choice_idx);
            const s32 choice_width = nm::ref<s16>(
                nm::addr::moveset_choice_bit_widths + static_cast<u32>(table_id * 2));
            if (bit_width < choice_width) {
                bit_width = choice_width;
            }
        }
        const u64 bits_result =
            native::maf_read_bits_msb_first(saved_bit_source, bit_width + 5, 1);
        const s32 bits_hi_result = static_cast<s32>(bits_result >> 32);
        const s32 bits_lo_result = static_cast<s32>(static_cast<u32>(bits_result));
        const s32 packed_hi = bits_hi_result;
        const u32 packed_lo = static_cast<u32>(bits_lo_result);
        // Build a (hi:lo) mask of bit_width ones, then shift the 64-bit packed value right by bit_width.
        s32 mask_hi = 0;
        u32 mask_lo = 0;
        for (s32 mask_bit = 0; mask_bit < bit_width; ++mask_bit) {
            const s32 mask_hi_shifted = (mask_hi * 2) | static_cast<s32>(mask_lo >> 0x1F);
            const u32 mask_lo_shifted = mask_lo * 2u;
            mask_hi = mask_hi_shifted;
            mask_lo = mask_lo_shifted | 1u;
        }
        u32 table_select;
        if (bit_width & 0x20) {
            table_select = static_cast<u32>(packed_hi) >> (bit_width & 31);
        } else {
            table_select = packed_lo >> (bit_width & 31);
            if ((static_cast<u32>(bit_width) << 0x1Au) != 0u) {
                table_select |= static_cast<u32>(packed_hi) << (-bit_width & 31);
            }
        }
        // Two bits above the choice select one of the four tables; the choice itself indexes it.
        const s32 move_slot = entry.move_slot();
        const s32 chosen_table_id = entry.choice_table_id(static_cast<s32>(table_select & 3u));
        const u32 choice_table = nm::ref<u32>(
            nm::addr::moveset_choice_tables + static_cast<u32>(chosen_table_id * 4));
        const s32 move_id = nm::ref<s16>(choice_table + ((packed_lo & mask_lo) * 2u));
        slot_move_ids[move_slot] = static_cast<s16>(move_id);
        const s32 record_index = nm::ref<s16>(
            nm::addr::match_setup_file_buffer + static_cast<u32>(move_id * 2));
        slot_variants[move_slot] = static_cast<s16>(record_index);
        slot_records[move_slot].copy_from(record_buffer[record_index]);
        // One further packed bit marks the copied record with 0x8000.
        const s32 flag_shift = bit_width + 2;
        u32 extra_bits;
        if (flag_shift & 0x20) {
            extra_bits = static_cast<u32>(packed_hi) >> (flag_shift & 31);
        } else {
            extra_bits = packed_lo >> (flag_shift & 31);
            if ((static_cast<u32>(flag_shift) << 0x1Au) != 0u) {
                extra_bits |= static_cast<u32>(packed_hi) << (-flag_shift & 31);
            }
        }
        if (extra_bits & 4u) {
            slot_records[move_slot].flags() = static_cast<s32>(slot_records[move_slot].flags()) | 0x8000;
        }
    }

    // Fixed entries: move slots whose move comes straight from a (table, index) pair.
    const MovesetFixedEntryView fixed_table(nm::addr::mu_fixed);
    for (s32 idx = 0; fixed_table[idx].move_slot() != -1; ++idx) {
        const MovesetFixedEntryView fixed_entry = fixed_table[idx];
        const s32 fixed_move_slot = fixed_entry.move_slot();
        const u32 fixed_table_addr = nm::ref<u32>(
            nm::addr::moveset_choice_tables + static_cast<u32>(static_cast<s32>(fixed_entry.table_id()) * 4));
        const s32 fixed_move_id = nm::ref<s16>(
            fixed_table_addr + static_cast<u32>(static_cast<s32>(fixed_entry.entry_index()) * 2));
        slot_move_ids[fixed_move_slot] = static_cast<s16>(fixed_move_id);
        const s32 fixed_record_index = nm::ref<s16>(
            nm::addr::match_setup_file_buffer + static_cast<u32>(fixed_move_id * 2));
        slot_variants[fixed_move_slot] = static_cast<s16>(fixed_record_index);
        slot_records[fixed_move_slot].copy_from(record_buffer[fixed_record_index]);
    }

    // Derived entries: moves defined as an offset from another slot's move id.
    const MovesetDerivedEntryView derived_table(nm::addr::moveset_derived_table);
    for (s32 idx = 0; derived_table[idx].source_slot() != -1; ++idx) {
        const MovesetDerivedEntryView derived_entry = derived_table[idx];
        const s32 derived_target = derived_entry.target_slot();
        if (derived_target <= 0) {
            // A non-positive target is a negative count: fill that many consecutive slots after the source.
            s32 run_counter = derived_target;
            s32 run_slot = derived_entry.source_slot();
            s32 run_move_id = slot_move_ids[run_slot];
            do {
                run_slot += 1;
                run_move_id += static_cast<s32>(derived_entry.move_id_delta());
                slot_move_ids[run_slot] = static_cast<s16>(run_move_id);
                const s32 run_record_index = nm::ref<s16>(
                    nm::addr::match_setup_file_buffer + static_cast<u32>(run_move_id * 2));
                slot_variants[run_slot] = static_cast<s16>(run_record_index);
                slot_records[run_slot].copy_from(record_buffer[run_record_index]);
                run_counter += 1;
            } while (run_counter < 0);
        } else {
            const s32 derived_move_id =
                static_cast<s32>(slot_move_ids[derived_entry.source_slot()]) +
                static_cast<s32>(derived_entry.move_id_delta());
            slot_move_ids[derived_target] = static_cast<s16>(derived_move_id);
            const s32 derived_record_index = nm::ref<s16>(
                nm::addr::match_setup_file_buffer + static_cast<u32>(derived_move_id * 2));
            slot_variants[derived_target] = static_cast<s16>(derived_record_index);
            slot_records[derived_target].copy_from(record_buffer[derived_record_index]);
        }
    }

    // Extra entries: each record flagged 0x1E00 gets a follow-up move (id + 1) in slots 0x124 onward, 0x100 at most.
    s32 extra_count = 0;
    for (s32 scan_idx = 0; scan_idx < 0x124; ++scan_idx) {
        if (slot_records[scan_idx].flags() & 0x1E00) {
            slot_move_flags[scan_idx] = static_cast<s8>(extra_count);
            const s32 extra_slot = 0x124 + extra_count;
            const s32 extra_move_id = static_cast<s32>(slot_move_ids[scan_idx]) + 1;
            slot_move_ids[extra_slot] = static_cast<s16>(extra_move_id);
            const s32 extra_record_index = nm::ref<s16>(
                nm::addr::match_setup_file_buffer + static_cast<u32>(extra_move_id * 2));
            slot_variants[extra_slot] = static_cast<s16>(extra_record_index);
            slot_records[extra_slot].copy_from(record_buffer[extra_record_index]);
            extra_count += 1;
            if (extra_count >= 0x100) {
                break;
            }
        }
    }

    // Ability bits: every listed move slot that is filled adds its 16-bit mask to the match info record...
    const MovesetAbilityBitEntryView bits16_table(nm::addr::mu_bits16);
    for (s32 idx = 0; bits16_table[idx].move_slot() != -1; ++idx) {
        const s32 move_slot = bits16_table[idx].move_slot();
        if (slot_move_ids[move_slot] != 0) {
            match_info.special_move_bits() = static_cast<u16>(
                static_cast<u16>(match_info.special_move_bits()) |
                static_cast<u32>(static_cast<s32>(bits16_table[idx].bit_mask())));
        }
    }
    // ...and likewise for the 32-bit mask table.
    const MovesetAbilityBitEntryView bits32_table(nm::addr::mu_bits32);
    for (s32 idx = 0; bits32_table[idx].move_slot() != -1; ++idx) {
        const s32 move_slot = bits32_table[idx].move_slot();
        if (slot_move_ids[move_slot] != 0) {
            match_info.move_bits() =
                static_cast<s32>(match_info.move_bits()) | static_cast<s32>(bits32_table[idx].bit_mask());
        }
    }

    // Three particular records add fixed ability bits when flagged.
    if (slot_records[0xEB].flags() & 8) {
        match_info.move_bits() = static_cast<s32>(match_info.move_bits()) | 1;
    }
    if (slot_records[0x109].flags() & 0x20) {
        match_info.move_bits() = static_cast<s32>(match_info.move_bits()) | 4;
    }
    if (slot_records[0x10A].flags() & 0x20) {
        match_info.move_bits() = static_cast<s32>(match_info.move_bits()) | 8;
    }
}
}  // namespace
