// nm_views.h -- Zero-overhead typed C++ struct views over RDRAM structures.
// Generated from nm_fields.h; contains only inline offset accessors (no game data).
//
// OVERVIEW
// A view is a 4-byte handle (one RDRAM address) with a named accessor for each
// field of the record at that address. Accessors return Ref<T>, which reads and
// writes game memory in place, so a view costs nothing beyond the raw address
// arithmetic it replaces:
//
//     auto w = nm::view::wrestler(addr);
//     w.stamina() = w.stamina_max();
//
// CONVENTIONS
//   - Every <Record>View mirrors the namespace nm::field::<Record> in
//     nm_fields.h; the field list and types come from there.
//   - from(...) builds a view from a raw address or a typed pointer.
//   - Views of records stored in arrays declare kStride (the record size in
//     bytes) and operator[], so view[i] is the i-th record after this one.
//   - A view never owns memory and is never null-checked for you; test it with
//     explicit operator bool when the address may be zero.
//   - Free helper functions at the end of the file (wrestler(), step_ctx(),
//     menu_row(), ...) build the most used views from any address-like value.
#pragma once
#include <type_traits>
#include <utility>
#include "nm_cell.h"
#include "nm_fields.h"
#include "nm_tier2_state.h"

namespace nm {
namespace view {

// ViewBase -- Common base of every view: stores the record address and supplies
// the conversions (from integers, typed pointers and Ref values), addr() / ptr(),
// and the at<T>(offset) / field_ptr<T>(offset) primitives all accessors use.
struct ViewBase {
    u32 a;
    constexpr ViewBase() : a(0u) {}
    explicit constexpr ViewBase(u32 addr) : a(addr) {}
    explicit constexpr ViewBase(s32 addr) : a(static_cast<u32>(addr)) {}
    explicit constexpr ViewBase(uint64_t addr) : a(static_cast<u32>(addr)) {}
    explicit constexpr ViewBase(int64_t addr) : a(static_cast<u32>(addr)) {}
    inline ViewBase(P<void> p) : a(p.a) {}
    template <class T> inline ViewBase(P<T> p) : a(p.a) {}
    inline ViewBase(Ref<P<void>> r) : a(static_cast<P<void>>(r).a) {}
    template <class T> inline ViewBase(Ref<P<T>> r) : a(static_cast<P<T>>(r).a) {}
    template <class T> inline ViewBase(Ref<LiftWord<T>> r) : a(static_cast<u32>(static_cast<s32>(r))) {}
    inline ViewBase(Ref<u32> r) : a(static_cast<u32>(r)) {}
    inline ViewBase(Ref<s32> r) : a(static_cast<u32>(static_cast<s32>(r))) {}
    template <bool M> inline ViewBase(nm::HybridGuestPtrCell<M> r) : a(static_cast<u32>(r)) {}
    template <bool M> inline ViewBase(nm::HybridMirrorCell<u32, M> r) : a(static_cast<u32>(r)) {}
    template <bool M> inline ViewBase(nm::HybridMirrorCell<s32, M> r) : a(static_cast<u32>(static_cast<s32>(r))) {}
    template <class S, bool M> inline ViewBase(nm::HybridBitCastMirrorCell<s32, S, M> r) : a(static_cast<u32>(static_cast<s32>(r))) {}
    template <class S, bool M> inline ViewBase(nm::HybridBitCastMirrorCell<u32, S, M> r) : a(static_cast<u32>(r)) {}
    constexpr u32 addr() const { return a; }
    inline const P<void> ptr() const { return P<void>(a); }
    template <class T> inline P<T> ptr_as() const { return P<T>(a); }
    constexpr operator u32() const { return a; }
    inline operator P<void>() const { return P<void>(a); }
    explicit constexpr operator bool() const { return a != 0u; }
    template <class T> Ref<T> at(int off) const { return Ref<T>(a + static_cast<u32>(off)); }
    template <class T> P<T> field_ptr(int off) const { return P<T>(a + static_cast<u32>(off)); }
};

// Cached Tier 2 view constructors: resolve host record pointer once on construction
// while preserving exact ViewBase implicit/explicit convertibility and trivial copy/move.
#define NM_CACHED_VIEW_CTORS(ViewName, RecType, ResolveExpr) \
    RecType* rec_ = nullptr; \
    constexpr ViewName() noexcept : ViewBase(0u), rec_(nullptr) {} \
    ViewName(const ViewName&) noexcept = default; \
    ViewName(ViewName&&) noexcept = default; \
    ViewName& operator=(const ViewName&) noexcept = default; \
    ViewName& operator=(ViewName&&) noexcept = default; \
    template <class X> \
        requires (!std::is_base_of_v<ViewName, std::remove_cvref_t<X>> && std::is_constructible_v<ViewBase, X>) \
    explicit(!std::is_convertible_v<X, ViewBase>) \
    inline ViewName(X&& x) noexcept : ViewBase(std::forward<X>(x)), rec_(ResolveExpr) {} \
    static inline ViewName from(u32 addr) noexcept { return ViewName(addr); } \
    static inline ViewName from(P<void> p) noexcept { return ViewName(p.a); } \
    template <class T> static inline ViewName from(P<T> p) noexcept { return ViewName(p.a); }

// === Core record views (alphabetical) ===

// ALDelayView -- libultra audio: one delay-line section of the effects unit (taps, feedback/feedforward coefficients, gain, chorus resampler state).
struct ALDelayView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALDelayView from(u32 addr) { return ALDelayView(addr); }
    static inline ALDelayView from(P<void> p) { return ALDelayView(p.a); }
    template <class T> static inline ALDelayView from(P<T> p) { return ALDelayView(p.a); }
    Ref<nm::field::ALDelay::input_t> input() const { return at<nm::field::ALDelay::input_t>(nm::field::ALDelay::input); }
    Ref<nm::field::ALDelay::output_t> output() const { return at<nm::field::ALDelay::output_t>(nm::field::ALDelay::output); }
    Ref<nm::field::ALDelay::fbcoef_t> fbcoef() const { return at<nm::field::ALDelay::fbcoef_t>(nm::field::ALDelay::fbcoef); }
    Ref<nm::field::ALDelay::ffcoef_t> ffcoef() const { return at<nm::field::ALDelay::ffcoef_t>(nm::field::ALDelay::ffcoef); }
    Ref<nm::field::ALDelay::gain_t> gain() const { return at<nm::field::ALDelay::gain_t>(nm::field::ALDelay::gain); }
    Ref<nm::field::ALDelay::rsinc_t> rsinc() const { return at<nm::field::ALDelay::rsinc_t>(nm::field::ALDelay::rsinc); }
    Ref<nm::field::ALDelay::rsval_t> rsval() const { return at<nm::field::ALDelay::rsval_t>(nm::field::ALDelay::rsval); }
    Ref<nm::field::ALDelay::rsdelta_t> rsdelta() const { return at<nm::field::ALDelay::rsdelta_t>(nm::field::ALDelay::rsdelta); }
    Ref<nm::field::ALDelay::rsgain_t> rsgain() const { return at<nm::field::ALDelay::rsgain_t>(nm::field::ALDelay::rsgain); }
    Ref<nm::field::ALDelay::lp_t> lp() const { return at<nm::field::ALDelay::lp_t>(nm::field::ALDelay::lp); }
    Ref<nm::field::ALDelay::rs_t> rs() const { return at<nm::field::ALDelay::rs_t>(nm::field::ALDelay::rs); }
};

// ALEnvMixerView -- libultra audio: envelope mixer filter (pan, volume ramps, dry/wet amounts, queued control parameters).
struct ALEnvMixerView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALEnvMixerView from(u32 addr) { return ALEnvMixerView(addr); }
    static inline ALEnvMixerView from(P<void> p) { return ALEnvMixerView(p.a); }
    template <class T> static inline ALEnvMixerView from(P<T> p) { return ALEnvMixerView(p.a); }
    Ref<nm::field::ALEnvMixer::source_t> source() const { return at<nm::field::ALEnvMixer::source_t>(nm::field::ALEnvMixer::source); }
    Ref<nm::field::ALEnvMixer::handler_t> handler() const { return at<nm::field::ALEnvMixer::handler_t>(nm::field::ALEnvMixer::handler); }
    Ref<nm::field::ALEnvMixer::set_param_t> set_param() const { return at<nm::field::ALEnvMixer::set_param_t>(nm::field::ALEnvMixer::set_param); }
    Ref<nm::field::ALEnvMixer::inp_t> inp() const { return at<nm::field::ALEnvMixer::inp_t>(nm::field::ALEnvMixer::inp); }
    Ref<nm::field::ALEnvMixer::outp_t> outp() const { return at<nm::field::ALEnvMixer::outp_t>(nm::field::ALEnvMixer::outp); }
    Ref<nm::field::ALEnvMixer::filter_type_t> filter_type() const { return at<nm::field::ALEnvMixer::filter_type_t>(nm::field::ALEnvMixer::filter_type); }
    Ref<nm::field::ALEnvMixer::state_t> state() const { return at<nm::field::ALEnvMixer::state_t>(nm::field::ALEnvMixer::state); }
    Ref<nm::field::ALEnvMixer::pan_t> pan() const { return at<nm::field::ALEnvMixer::pan_t>(nm::field::ALEnvMixer::pan); }
    Ref<nm::field::ALEnvMixer::volume_t> volume() const { return at<nm::field::ALEnvMixer::volume_t>(nm::field::ALEnvMixer::volume); }
    Ref<nm::field::ALEnvMixer::cvol_l_t> cvol_l() const { return at<nm::field::ALEnvMixer::cvol_l_t>(nm::field::ALEnvMixer::cvol_l); }
    Ref<nm::field::ALEnvMixer::cvol_r_t> cvol_r() const { return at<nm::field::ALEnvMixer::cvol_r_t>(nm::field::ALEnvMixer::cvol_r); }
    Ref<nm::field::ALEnvMixer::dry_amount_t> dry_amount() const { return at<nm::field::ALEnvMixer::dry_amount_t>(nm::field::ALEnvMixer::dry_amount); }
    Ref<nm::field::ALEnvMixer::wet_amount_t> wet_amount() const { return at<nm::field::ALEnvMixer::wet_amount_t>(nm::field::ALEnvMixer::wet_amount); }
    Ref<nm::field::ALEnvMixer::lratl_t> lratl() const { return at<nm::field::ALEnvMixer::lratl_t>(nm::field::ALEnvMixer::lratl); }
    Ref<nm::field::ALEnvMixer::lratm_t> lratm() const { return at<nm::field::ALEnvMixer::lratm_t>(nm::field::ALEnvMixer::lratm); }
    Ref<nm::field::ALEnvMixer::ltgt_t> ltgt() const { return at<nm::field::ALEnvMixer::ltgt_t>(nm::field::ALEnvMixer::ltgt); }
    Ref<nm::field::ALEnvMixer::rratl_t> rratl() const { return at<nm::field::ALEnvMixer::rratl_t>(nm::field::ALEnvMixer::rratl); }
    Ref<nm::field::ALEnvMixer::rratm_t> rratm() const { return at<nm::field::ALEnvMixer::rratm_t>(nm::field::ALEnvMixer::rratm); }
    Ref<nm::field::ALEnvMixer::rtgt_t> rtgt() const { return at<nm::field::ALEnvMixer::rtgt_t>(nm::field::ALEnvMixer::rtgt); }
    Ref<nm::field::ALEnvMixer::delta_t> delta() const { return at<nm::field::ALEnvMixer::delta_t>(nm::field::ALEnvMixer::delta); }
    Ref<nm::field::ALEnvMixer::segment_end_t> segment_end() const { return at<nm::field::ALEnvMixer::segment_end_t>(nm::field::ALEnvMixer::segment_end); }
    Ref<nm::field::ALEnvMixer::first_t> first() const { return at<nm::field::ALEnvMixer::first_t>(nm::field::ALEnvMixer::first); }
    Ref<nm::field::ALEnvMixer::ctrl_list_t> ctrl_list() const { return at<nm::field::ALEnvMixer::ctrl_list_t>(nm::field::ALEnvMixer::ctrl_list); }
    Ref<nm::field::ALEnvMixer::ctrl_tail_t> ctrl_tail() const { return at<nm::field::ALEnvMixer::ctrl_tail_t>(nm::field::ALEnvMixer::ctrl_tail); }
    Ref<nm::field::ALEnvMixer::sources_t> sources() const { return at<nm::field::ALEnvMixer::sources_t>(nm::field::ALEnvMixer::sources); }
    Ref<nm::field::ALEnvMixer::motion_t> motion() const { return at<nm::field::ALEnvMixer::motion_t>(nm::field::ALEnvMixer::motion); }
};

// ALFilterView -- libultra audio: common filter header shared by every audio filter (source, handler, set-param hook, in/out buffers, type).
struct ALFilterView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALFilterView from(u32 addr) { return ALFilterView(addr); }
    static inline ALFilterView from(P<void> p) { return ALFilterView(p.a); }
    template <class T> static inline ALFilterView from(P<T> p) { return ALFilterView(p.a); }
    Ref<nm::field::ALFilter::source_t> source() const { return at<nm::field::ALFilter::source_t>(nm::field::ALFilter::source); }
    Ref<nm::field::ALFilter::handler_t> handler() const { return at<nm::field::ALFilter::handler_t>(nm::field::ALFilter::handler); }
    Ref<nm::field::ALFilter::set_param_t> set_param() const { return at<nm::field::ALFilter::set_param_t>(nm::field::ALFilter::set_param); }
    Ref<nm::field::ALFilter::inp_t> inp() const { return at<nm::field::ALFilter::inp_t>(nm::field::ALFilter::inp); }
    Ref<nm::field::ALFilter::outp_t> outp() const { return at<nm::field::ALFilter::outp_t>(nm::field::ALFilter::outp); }
    Ref<nm::field::ALFilter::filter_type_t> filter_type() const { return at<nm::field::ALFilter::filter_type_t>(nm::field::ALFilter::filter_type); }
};

// ALFxView -- libultra audio: effects (reverb) filter with its delay buffer, section list and parameter handler.
struct ALFxView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALFxView from(u32 addr) { return ALFxView(addr); }
    static inline ALFxView from(P<void> p) { return ALFxView(p.a); }
    template <class T> static inline ALFxView from(P<T> p) { return ALFxView(p.a); }
    Ref<nm::field::ALFx::source_t> source() const { return at<nm::field::ALFx::source_t>(nm::field::ALFx::source); }
    Ref<nm::field::ALFx::handler_t> handler() const { return at<nm::field::ALFx::handler_t>(nm::field::ALFx::handler); }
    Ref<nm::field::ALFx::set_param_t> set_param() const { return at<nm::field::ALFx::set_param_t>(nm::field::ALFx::set_param); }
    Ref<nm::field::ALFx::inp_t> inp() const { return at<nm::field::ALFx::inp_t>(nm::field::ALFx::inp); }
    Ref<nm::field::ALFx::outp_t> outp() const { return at<nm::field::ALFx::outp_t>(nm::field::ALFx::outp); }
    Ref<nm::field::ALFx::filter_type_t> filter_type() const { return at<nm::field::ALFx::filter_type_t>(nm::field::ALFx::filter_type); }
    Ref<nm::field::ALFx::base_t> base() const { return at<nm::field::ALFx::base_t>(nm::field::ALFx::base); }
    Ref<nm::field::ALFx::input_t> input() const { return at<nm::field::ALFx::input_t>(nm::field::ALFx::input); }
    Ref<nm::field::ALFx::length_t> length() const { return at<nm::field::ALFx::length_t>(nm::field::ALFx::length); }
    Ref<nm::field::ALFx::sections_t> sections() const { return at<nm::field::ALFx::sections_t>(nm::field::ALFx::sections); }
    Ref<nm::field::ALFx::section_count_t> section_count() const { return at<nm::field::ALFx::section_count_t>(nm::field::ALFx::section_count); }
    Ref<nm::field::ALFx::param_handler_t> param_handler() const { return at<nm::field::ALFx::param_handler_t>(nm::field::ALFx::param_handler); }
};

// ALHeapView -- libultra audio: heap bookkeeping (base, current pointer, length, allocation count).
struct ALHeapView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALHeapView from(u32 addr) { return ALHeapView(addr); }
    static inline ALHeapView from(P<void> p) { return ALHeapView(p.a); }
    template <class T> static inline ALHeapView from(P<T> p) { return ALHeapView(p.a); }
    Ref<nm::field::ALHeap::base_t> base() const { return at<nm::field::ALHeap::base_t>(nm::field::ALHeap::base); }
    Ref<nm::field::ALHeap::cur_t> cur() const { return at<nm::field::ALHeap::cur_t>(nm::field::ALHeap::cur); }
    Ref<nm::field::ALHeap::len_t> len() const { return at<nm::field::ALHeap::len_t>(nm::field::ALHeap::len); }
    Ref<nm::field::ALHeap::count_t> count() const { return at<nm::field::ALHeap::count_t>(nm::field::ALHeap::count); }
};

// ALLinkView -- libultra audio: doubly linked list node (next, prev).
struct ALLinkView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALLinkView from(u32 addr) { return ALLinkView(addr); }
    static inline ALLinkView from(P<void> p) { return ALLinkView(p.a); }
    template <class T> static inline ALLinkView from(P<T> p) { return ALLinkView(p.a); }
    Ref<nm::field::ALLink::next_t> next() const { return at<nm::field::ALLink::next_t>(nm::field::ALLink::next); }
    Ref<nm::field::ALLink::prev_t> prev() const { return at<nm::field::ALLink::prev_t>(nm::field::ALLink::prev); }
};

// ALLoadFilterView -- libultra audio: ADPCM loader/decoder filter (loop state, wave table, codebook, sample DMA hook).
struct ALLoadFilterView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALLoadFilterView from(u32 addr) { return ALLoadFilterView(addr); }
    static inline ALLoadFilterView from(P<void> p) { return ALLoadFilterView(p.a); }
    template <class T> static inline ALLoadFilterView from(P<T> p) { return ALLoadFilterView(p.a); }
    Ref<nm::field::ALLoadFilter::source_t> source() const { return at<nm::field::ALLoadFilter::source_t>(nm::field::ALLoadFilter::source); }
    Ref<nm::field::ALLoadFilter::handler_t> handler() const { return at<nm::field::ALLoadFilter::handler_t>(nm::field::ALLoadFilter::handler); }
    Ref<nm::field::ALLoadFilter::set_param_t> set_param() const { return at<nm::field::ALLoadFilter::set_param_t>(nm::field::ALLoadFilter::set_param); }
    Ref<nm::field::ALLoadFilter::inp_t> inp() const { return at<nm::field::ALLoadFilter::inp_t>(nm::field::ALLoadFilter::inp); }
    Ref<nm::field::ALLoadFilter::outp_t> outp() const { return at<nm::field::ALLoadFilter::outp_t>(nm::field::ALLoadFilter::outp); }
    Ref<nm::field::ALLoadFilter::filter_type_t> filter_type() const { return at<nm::field::ALLoadFilter::filter_type_t>(nm::field::ALLoadFilter::filter_type); }
    Ref<nm::field::ALLoadFilter::state_t> state() const { return at<nm::field::ALLoadFilter::state_t>(nm::field::ALLoadFilter::state); }
    Ref<nm::field::ALLoadFilter::loop_state_t> loop_state() const { return at<nm::field::ALLoadFilter::loop_state_t>(nm::field::ALLoadFilter::loop_state); }
    Ref<nm::field::ALLoadFilter::loop_start_t> loop_start() const { return at<nm::field::ALLoadFilter::loop_start_t>(nm::field::ALLoadFilter::loop_start); }
    Ref<nm::field::ALLoadFilter::loop_end_t> loop_end() const { return at<nm::field::ALLoadFilter::loop_end_t>(nm::field::ALLoadFilter::loop_end); }
    Ref<nm::field::ALLoadFilter::loop_count_t> loop_count() const { return at<nm::field::ALLoadFilter::loop_count_t>(nm::field::ALLoadFilter::loop_count); }
    Ref<nm::field::ALLoadFilter::table_t> table() const { return at<nm::field::ALLoadFilter::table_t>(nm::field::ALLoadFilter::table); }
    Ref<nm::field::ALLoadFilter::book_size_t> book_size() const { return at<nm::field::ALLoadFilter::book_size_t>(nm::field::ALLoadFilter::book_size); }
    Ref<nm::field::ALLoadFilter::dma_t> dma() const { return at<nm::field::ALLoadFilter::dma_t>(nm::field::ALLoadFilter::dma); }
    Ref<nm::field::ALLoadFilter::dma_state_t> dma_state() const { return at<nm::field::ALLoadFilter::dma_state_t>(nm::field::ALLoadFilter::dma_state); }
    Ref<nm::field::ALLoadFilter::sample_t> sample() const { return at<nm::field::ALLoadFilter::sample_t>(nm::field::ALLoadFilter::sample); }
    Ref<nm::field::ALLoadFilter::last_sample_t> last_sample() const { return at<nm::field::ALLoadFilter::last_sample_t>(nm::field::ALLoadFilter::last_sample); }
    Ref<nm::field::ALLoadFilter::first_t> first() const { return at<nm::field::ALLoadFilter::first_t>(nm::field::ALLoadFilter::first); }
    Ref<nm::field::ALLoadFilter::mem_in_t> mem_in() const { return at<nm::field::ALLoadFilter::mem_in_t>(nm::field::ALLoadFilter::mem_in); }
};

// ALLowPassView -- libultra audio: low-pass filter state (cutoff, gain, coefficients, history).
struct ALLowPassView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALLowPassView from(u32 addr) { return ALLowPassView(addr); }
    static inline ALLowPassView from(P<void> p) { return ALLowPassView(p.a); }
    template <class T> static inline ALLowPassView from(P<T> p) { return ALLowPassView(p.a); }
    Ref<nm::field::ALLowPass::fc_t> fc() const { return at<nm::field::ALLowPass::fc_t>(nm::field::ALLowPass::fc); }
    Ref<nm::field::ALLowPass::gain_t> gain() const { return at<nm::field::ALLowPass::gain_t>(nm::field::ALLowPass::gain); }
    Ref<nm::field::ALLowPass::coefficients_t> coefficients() const { return at<nm::field::ALLowPass::coefficients_t>(nm::field::ALLowPass::coefficients); }
    Ref<nm::field::ALLowPass::state_t> state() const { return at<nm::field::ALLowPass::state_t>(nm::field::ALLowPass::state); }
    Ref<nm::field::ALLowPass::first_t> first() const { return at<nm::field::ALLowPass::first_t>(nm::field::ALLowPass::first); }
    Ref<nm::field::ALLowPass::first_byte_t> first_byte() const { return at<nm::field::ALLowPass::first_byte_t>(nm::field::ALLowPass::first_byte); }
};

// ALParamView -- libultra audio: queued parameter-update message (delta time, type, pitch/volume/pan/fx-mix payload).
struct ALParamView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALParamView from(u32 addr) { return ALParamView(addr); }
    static inline ALParamView from(P<void> p) { return ALParamView(p.a); }
    template <class T> static inline ALParamView from(P<T> p) { return ALParamView(p.a); }
    Ref<nm::field::ALParam::next_t> next() const { return at<nm::field::ALParam::next_t>(nm::field::ALParam::next); }
    Ref<nm::field::ALParam::delta_t> delta() const { return at<nm::field::ALParam::delta_t>(nm::field::ALParam::delta); }
    Ref<nm::field::ALParam::type_t> type() const { return at<nm::field::ALParam::type_t>(nm::field::ALParam::type); }
    Ref<nm::field::ALParam::unity_t> unity() const { return at<nm::field::ALParam::unity_t>(nm::field::ALParam::unity); }
    Ref<nm::field::ALParam::data_t> data() const { return at<nm::field::ALParam::data_t>(nm::field::ALParam::data); }
    Ref<nm::field::ALParam::volume_t> volume() const { return at<nm::field::ALParam::volume_t>(nm::field::ALParam::volume); }
    Ref<nm::field::ALParam::pan_t> pan() const { return at<nm::field::ALParam::pan_t>(nm::field::ALParam::pan); }
    Ref<nm::field::ALParam::fx_mix_t> fx_mix() const { return at<nm::field::ALParam::fx_mix_t>(nm::field::ALParam::fx_mix); }
    Ref<nm::field::ALParam::samples_t> samples() const { return at<nm::field::ALParam::samples_t>(nm::field::ALParam::samples); }
    Ref<nm::field::ALParam::pitch_t> pitch() const { return at<nm::field::ALParam::pitch_t>(nm::field::ALParam::pitch); }
};

// ALResamplerView -- libultra audio: resampler filter (pitch ratio, fractional delta, control list).
struct ALResamplerView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALResamplerView from(u32 addr) { return ALResamplerView(addr); }
    static inline ALResamplerView from(P<void> p) { return ALResamplerView(p.a); }
    template <class T> static inline ALResamplerView from(P<T> p) { return ALResamplerView(p.a); }
    Ref<nm::field::ALResampler::source_t> source() const { return at<nm::field::ALResampler::source_t>(nm::field::ALResampler::source); }
    Ref<nm::field::ALResampler::handler_t> handler() const { return at<nm::field::ALResampler::handler_t>(nm::field::ALResampler::handler); }
    Ref<nm::field::ALResampler::set_param_t> set_param() const { return at<nm::field::ALResampler::set_param_t>(nm::field::ALResampler::set_param); }
    Ref<nm::field::ALResampler::inp_t> inp() const { return at<nm::field::ALResampler::inp_t>(nm::field::ALResampler::inp); }
    Ref<nm::field::ALResampler::outp_t> outp() const { return at<nm::field::ALResampler::outp_t>(nm::field::ALResampler::outp); }
    Ref<nm::field::ALResampler::filter_type_t> filter_type() const { return at<nm::field::ALResampler::filter_type_t>(nm::field::ALResampler::filter_type); }
    Ref<nm::field::ALResampler::state_t> state() const { return at<nm::field::ALResampler::state_t>(nm::field::ALResampler::state); }
    Ref<nm::field::ALResampler::ratio_t> ratio() const { return at<nm::field::ALResampler::ratio_t>(nm::field::ALResampler::ratio); }
    Ref<nm::field::ALResampler::unity_pitch_t> unity_pitch() const { return at<nm::field::ALResampler::unity_pitch_t>(nm::field::ALResampler::unity_pitch); }
    Ref<nm::field::ALResampler::delta_t> delta() const { return at<nm::field::ALResampler::delta_t>(nm::field::ALResampler::delta); }
    Ref<nm::field::ALResampler::first_t> first() const { return at<nm::field::ALResampler::first_t>(nm::field::ALResampler::first); }
    Ref<nm::field::ALResampler::first_byte_t> first_byte() const { return at<nm::field::ALResampler::first_byte_t>(nm::field::ALResampler::first_byte); }
    Ref<nm::field::ALResampler::ctrl_list_t> ctrl_list() const { return at<nm::field::ALResampler::ctrl_list_t>(nm::field::ALResampler::ctrl_list); }
    Ref<nm::field::ALResampler::ctrl_tail_t> ctrl_tail() const { return at<nm::field::ALResampler::ctrl_tail_t>(nm::field::ALResampler::ctrl_tail); }
    Ref<nm::field::ALResampler::motion_t> motion() const { return at<nm::field::ALResampler::motion_t>(nm::field::ALResampler::motion); }
    Ref<nm::field::ALResampler::state_i_t> state_i() const { return at<nm::field::ALResampler::state_i_t>(nm::field::ALResampler::state_i); }
    Ref<nm::field::ALResampler::ctrl_list_i_t> ctrl_list_i() const { return at<nm::field::ALResampler::ctrl_list_i_t>(nm::field::ALResampler::ctrl_list_i); }
    Ref<nm::field::ALResampler::ctrl_tail_i_t> ctrl_tail_i() const { return at<nm::field::ALResampler::ctrl_tail_i_t>(nm::field::ALResampler::ctrl_tail_i); }
    Ref<nm::field::ALResampler::delta_i_t> delta_i() const { return at<nm::field::ALResampler::delta_i_t>(nm::field::ALResampler::delta_i); }
};

// ALSaveView -- libultra audio: save filter that writes mixed samples to the output buffer.
struct ALSaveView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALSaveView from(u32 addr) { return ALSaveView(addr); }
    static inline ALSaveView from(P<void> p) { return ALSaveView(p.a); }
    template <class T> static inline ALSaveView from(P<T> p) { return ALSaveView(p.a); }
    Ref<nm::field::ALSave::source_t> source() const { return at<nm::field::ALSave::source_t>(nm::field::ALSave::source); }
    Ref<nm::field::ALSave::handler_t> handler() const { return at<nm::field::ALSave::handler_t>(nm::field::ALSave::handler); }
    Ref<nm::field::ALSave::set_param_t> set_param() const { return at<nm::field::ALSave::set_param_t>(nm::field::ALSave::set_param); }
    Ref<nm::field::ALSave::inp_t> inp() const { return at<nm::field::ALSave::inp_t>(nm::field::ALSave::inp); }
    Ref<nm::field::ALSave::outp_t> outp() const { return at<nm::field::ALSave::outp_t>(nm::field::ALSave::outp); }
    Ref<nm::field::ALSave::filter_type_t> filter_type() const { return at<nm::field::ALSave::filter_type_t>(nm::field::ALSave::filter_type); }
    Ref<nm::field::ALSave::dram_out_t> dram_out() const { return at<nm::field::ALSave::dram_out_t>(nm::field::ALSave::dram_out); }
    Ref<nm::field::ALSave::first_t> first() const { return at<nm::field::ALSave::first_t>(nm::field::ALSave::first); }
};

// ALSynConfigView -- libultra audio: synthesizer start-up configuration (voice and update counts, fx buses, DMA callback, heap, output rate, fx type).
struct ALSynConfigView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALSynConfigView from(u32 addr) { return ALSynConfigView(addr); }
    static inline ALSynConfigView from(P<void> p) { return ALSynConfigView(p.a); }
    template <class T> static inline ALSynConfigView from(P<T> p) { return ALSynConfigView(p.a); }
    Ref<nm::field::ALSynConfig::max_vvoices_t> max_vvoices() const { return at<nm::field::ALSynConfig::max_vvoices_t>(nm::field::ALSynConfig::max_vvoices); }
    Ref<nm::field::ALSynConfig::max_pvoices_t> max_pvoices() const { return at<nm::field::ALSynConfig::max_pvoices_t>(nm::field::ALSynConfig::max_pvoices); }
    Ref<nm::field::ALSynConfig::max_updates_t> max_updates() const { return at<nm::field::ALSynConfig::max_updates_t>(nm::field::ALSynConfig::max_updates); }
    Ref<nm::field::ALSynConfig::max_fx_buses_t> max_fx_buses() const { return at<nm::field::ALSynConfig::max_fx_buses_t>(nm::field::ALSynConfig::max_fx_buses); }
    Ref<nm::field::ALSynConfig::dma_proc_t> dma_proc() const { return at<nm::field::ALSynConfig::dma_proc_t>(nm::field::ALSynConfig::dma_proc); }
    Ref<nm::field::ALSynConfig::heap_t> heap() const { return at<nm::field::ALSynConfig::heap_t>(nm::field::ALSynConfig::heap); }
    Ref<nm::field::ALSynConfig::output_rate_t> output_rate() const { return at<nm::field::ALSynConfig::output_rate_t>(nm::field::ALSynConfig::output_rate); }
    Ref<nm::field::ALSynConfig::fx_type_t> fx_type() const { return at<nm::field::ALSynConfig::fx_type_t>(nm::field::ALSynConfig::fx_type); }
    Ref<nm::field::ALSynConfig::fx_params_t> fx_params() const { return at<nm::field::ALSynConfig::fx_params_t>(nm::field::ALSynConfig::fx_params); }
};

// ALSynthView -- libultra audio: synthesizer driver state (clients, voice lists, sample clock, parameter pool, main and aux buses).
struct ALSynthView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALSynthView from(u32 addr) { return ALSynthView(addr); }
    static inline ALSynthView from(P<void> p) { return ALSynthView(p.a); }
    template <class T> static inline ALSynthView from(P<T> p) { return ALSynthView(p.a); }
    Ref<nm::field::ALSynth::clients_t> clients() const { return at<nm::field::ALSynth::clients_t>(nm::field::ALSynth::clients); }
    Ref<nm::field::ALSynth::free_voices_t> free_voices() const { return at<nm::field::ALSynth::free_voices_t>(nm::field::ALSynth::free_voices); }
    Ref<nm::field::ALSynth::free_voices_prev_t> free_voices_prev() const { return at<nm::field::ALSynth::free_voices_prev_t>(nm::field::ALSynth::free_voices_prev); }
    Ref<nm::field::ALSynth::used_voices_t> used_voices() const { return at<nm::field::ALSynth::used_voices_t>(nm::field::ALSynth::used_voices); }
    Ref<nm::field::ALSynth::used_voices_prev_t> used_voices_prev() const { return at<nm::field::ALSynth::used_voices_prev_t>(nm::field::ALSynth::used_voices_prev); }
    Ref<nm::field::ALSynth::lame_voices_t> lame_voices() const { return at<nm::field::ALSynth::lame_voices_t>(nm::field::ALSynth::lame_voices); }
    Ref<nm::field::ALSynth::lame_voices_prev_t> lame_voices_prev() const { return at<nm::field::ALSynth::lame_voices_prev_t>(nm::field::ALSynth::lame_voices_prev); }
    Ref<nm::field::ALSynth::param_samples_t> param_samples() const { return at<nm::field::ALSynth::param_samples_t>(nm::field::ALSynth::param_samples); }
    Ref<nm::field::ALSynth::current_samples_t> current_samples() const { return at<nm::field::ALSynth::current_samples_t>(nm::field::ALSynth::current_samples); }
    Ref<nm::field::ALSynth::dma_new_t> dma_new() const { return at<nm::field::ALSynth::dma_new_t>(nm::field::ALSynth::dma_new); }
    Ref<nm::field::ALSynth::heap_t> heap() const { return at<nm::field::ALSynth::heap_t>(nm::field::ALSynth::heap); }
    Ref<nm::field::ALSynth::free_params_t> free_params() const { return at<nm::field::ALSynth::free_params_t>(nm::field::ALSynth::free_params); }
    Ref<nm::field::ALSynth::main_bus_t> main_bus() const { return at<nm::field::ALSynth::main_bus_t>(nm::field::ALSynth::main_bus); }
    Ref<nm::field::ALSynth::aux_buses_t> aux_buses() const { return at<nm::field::ALSynth::aux_buses_t>(nm::field::ALSynth::aux_buses); }
    Ref<nm::field::ALSynth::output_filter_t> output_filter() const { return at<nm::field::ALSynth::output_filter_t>(nm::field::ALSynth::output_filter); }
    Ref<nm::field::ALSynth::voice_count_t> voice_count() const { return at<nm::field::ALSynth::voice_count_t>(nm::field::ALSynth::voice_count); }
    Ref<nm::field::ALSynth::aux_bus_count_t> aux_bus_count() const { return at<nm::field::ALSynth::aux_bus_count_t>(nm::field::ALSynth::aux_bus_count); }
    Ref<nm::field::ALSynth::output_rate_t> output_rate() const { return at<nm::field::ALSynth::output_rate_t>(nm::field::ALSynth::output_rate); }
    Ref<nm::field::ALSynth::max_out_samples_t> max_out_samples() const { return at<nm::field::ALSynth::max_out_samples_t>(nm::field::ALSynth::max_out_samples); }
};

// ALWaveTableView -- libultra audio: sample wave table descriptor (ROM base, length, type, loop and ADPCM codebook pointers).
struct ALWaveTableView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALWaveTableView from(u32 addr) { return ALWaveTableView(addr); }
    static inline ALWaveTableView from(P<void> p) { return ALWaveTableView(p.a); }
    template <class T> static inline ALWaveTableView from(P<T> p) { return ALWaveTableView(p.a); }
    Ref<nm::field::ALWaveTable::base_t> base() const { return at<nm::field::ALWaveTable::base_t>(nm::field::ALWaveTable::base); }
    Ref<nm::field::ALWaveTable::len_t> len() const { return at<nm::field::ALWaveTable::len_t>(nm::field::ALWaveTable::len); }
    Ref<nm::field::ALWaveTable::type_t> type() const { return at<nm::field::ALWaveTable::type_t>(nm::field::ALWaveTable::type); }
    Ref<nm::field::ALWaveTable::flags_t> flags() const { return at<nm::field::ALWaveTable::flags_t>(nm::field::ALWaveTable::flags); }
    Ref<nm::field::ALWaveTable::loop_t> loop() const { return at<nm::field::ALWaveTable::loop_t>(nm::field::ALWaveTable::loop); }
    Ref<nm::field::ALWaveTable::book_t> book() const { return at<nm::field::ALWaveTable::book_t>(nm::field::ALWaveTable::book); }
    Ref<nm::field::ALWaveTable::loop_u32_t> loop_u32() const { return at<nm::field::ALWaveTable::loop_u32_t>(nm::field::ALWaveTable::loop_u32); }
    Ref<nm::field::ALWaveTable::loop_s32_t> loop_s32() const { return at<nm::field::ALWaveTable::loop_s32_t>(nm::field::ALWaveTable::loop_s32); }
    Ref<nm::field::ALWaveTable::book_u32_t> book_u32() const { return at<nm::field::ALWaveTable::book_u32_t>(nm::field::ALWaveTable::book_u32); }
    Ref<nm::field::ALWaveTable::adpcm_book_t> adpcm_book() const { return at<nm::field::ALWaveTable::adpcm_book_t>(nm::field::ALWaveTable::adpcm_book); }
};

// AcmdView -- One audio microcode command (64-bit word pair) in an audio command list.
// Array element: stride 0x8 bytes (8); operator[] steps to the n-th record.
struct AcmdView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x8u;
    template <class I> constexpr AcmdView operator[](I idx) const { return AcmdView(a + static_cast<u32>(idx) * kStride); }
    static constexpr AcmdView from(u32 addr) { return AcmdView(addr); }
    static inline AcmdView from(P<void> p) { return AcmdView(p.a); }
    template <class T> static inline AcmdView from(P<T> p) { return AcmdView(p.a); }
    Ref<nm::field::Acmd::w0_t> w0() const { return at<nm::field::Acmd::w0_t>(nm::field::Acmd::w0); }
    Ref<nm::field::Acmd::w1_t> w1() const { return at<nm::field::Acmd::w1_t>(nm::field::Acmd::w1); }
    Ref<nm::field::Acmd::w2_t> w2() const { return at<nm::field::Acmd::w2_t>(nm::field::Acmd::w2); }
    Ref<nm::field::Acmd::w3_t> w3() const { return at<nm::field::Acmd::w3_t>(nm::field::Acmd::w3); }
    Ref<nm::field::Acmd::w3_u_t> w3_u() const { return at<nm::field::Acmd::w3_u_t>(nm::field::Acmd::w3_u); }
};

// AiRecordView -- Per-wrestler CPU AI record: current plan and step, the buttons the AI is pressing, difficulty, and its estimates of the situation.
// Read by the AI planner each frame and translated into the same inputs a controller would produce.
struct AiRecordView : ViewBase {
    NM_CACHED_VIEW_CTORS(AiRecordView, nm::native_data::AiRecord, nm::state::ai_record_at(a))
    // Phase C Step 4: AiRecord[16] at 0x8017E8F0 runs in HybridMirror mode over nm::state::tier2().ai_records.
    nm::HybridNativeCell<nm::field::AiRecord::plan_t> plan() const noexcept {
        return { rec_ ? &rec_->plan : nullptr, a + nm::field::AiRecord::plan };
    }
    nm::HybridNativeCell<nm::field::AiRecord::plan_step_t> plan_step() const noexcept {
        return { rec_ ? &rec_->plan_step : nullptr, a + nm::field::AiRecord::plan_step };
    }
    nm::HybridNativeCell<nm::field::AiRecord::plan_substep_t> plan_substep() const noexcept {
        return { rec_ ? &rec_->plan_substep : nullptr, a + nm::field::AiRecord::plan_substep };
    }
    nm::HybridNativeCell<nm::field::AiRecord::buttons_held_t> buttons_held() const noexcept {
        return { rec_ ? &rec_->buttons_held : nullptr, a + nm::field::AiRecord::buttons_held };
    }
    nm::HybridNativeCell<nm::field::AiRecord::buttons_pressed_t> buttons_pressed() const noexcept {
        return { rec_ ? &rec_->buttons_pressed : nullptr, a + nm::field::AiRecord::buttons_pressed };
    }
    nm::HybridNativeCell<nm::field::AiRecord::built_buttons_t> built_buttons() const noexcept {
        return { rec_ ? &rec_->built_buttons : nullptr, a + nm::field::AiRecord::built_buttons };
    }
    nm::HybridNativeCell<nm::field::AiRecord::special_byte_13_t> special_byte_13() const noexcept {
        return { rec_ ? &rec_->special_byte_13 : nullptr, a + nm::field::AiRecord::special_byte_13 };
    }
    nm::HybridNativeCell<nm::field::AiRecord::special_byte_14_t> special_byte_14() const noexcept {
        return { rec_ ? &rec_->special_byte_14 : nullptr, a + nm::field::AiRecord::special_byte_14 };
    }
    nm::HybridNativeCell<nm::field::AiRecord::step_counter_t> step_counter() const noexcept {
        return { rec_ ? &rec_->step_counter : nullptr, a + nm::field::AiRecord::step_counter };
    }
    nm::HybridNativeCell<nm::field::AiRecord::difficulty_t> difficulty() const noexcept {
        return { rec_ ? &rec_->difficulty : nullptr, a + nm::field::AiRecord::difficulty };
    }
    nm::HybridNativeCell<nm::field::AiRecord::skill_chance_t> skill_chance() const noexcept {
        return { rec_ ? &rec_->skill_chance : nullptr, a + nm::field::AiRecord::skill_chance };
    }
    nm::HybridNativeCell<nm::field::AiRecord::own_situation_t> own_situation() const noexcept {
        return { rec_ ? &rec_->own_situation : nullptr, a + nm::field::AiRecord::own_situation };
    }
    nm::HybridNativeCell<nm::field::AiRecord::own_stamina_estimate_t> own_stamina_estimate() const noexcept {
        return { rec_ ? &rec_->own_stamina_estimate : nullptr, a + nm::field::AiRecord::own_stamina_estimate };
    }
    nm::HybridNativeCell<nm::field::AiRecord::own_spirit_estimate_t> own_spirit_estimate() const noexcept {
        return { rec_ ? &rec_->own_spirit_estimate : nullptr, a + nm::field::AiRecord::own_spirit_estimate };
    }
    nm::HybridNativeCell<nm::field::AiRecord::own_quadrant_t> own_quadrant() const noexcept {
        return { rec_ ? &rec_->own_quadrant : nullptr, a + nm::field::AiRecord::own_quadrant };
    }
    nm::HybridNativeCell<nm::field::AiRecord::own_vector_quadrant_t> own_vector_quadrant() const noexcept {
        return { rec_ ? &rec_->own_vector_quadrant : nullptr, a + nm::field::AiRecord::own_vector_quadrant };
    }
    nm::HybridNativeCell<nm::field::AiRecord::own_last_state_t> own_last_state() const noexcept {
        return { rec_ ? &rec_->own_last_state : nullptr, a + nm::field::AiRecord::own_last_state };
    }
    nm::HybridNativeCell<nm::field::AiRecord::target_situation_t> target_situation() const noexcept {
        return { rec_ ? &rec_->target_situation : nullptr, a + nm::field::AiRecord::target_situation };
    }
    nm::HybridNativeCell<nm::field::AiRecord::target_stamina_estimate_t> target_stamina_estimate() const noexcept {
        return { rec_ ? &rec_->target_stamina_estimate : nullptr, a + nm::field::AiRecord::target_stamina_estimate };
    }
    nm::HybridNativeCell<nm::field::AiRecord::target_spirit_estimate_t> target_spirit_estimate() const noexcept {
        return { rec_ ? &rec_->target_spirit_estimate : nullptr, a + nm::field::AiRecord::target_spirit_estimate };
    }
    nm::HybridNativeCell<nm::field::AiRecord::target_down_time_t> target_down_time() const noexcept {
        return { rec_ ? &rec_->target_down_time : nullptr, a + nm::field::AiRecord::target_down_time };
    }
    nm::HybridNativeCell<nm::field::AiRecord::target_corner_t> target_corner() const noexcept {
        return { rec_ ? &rec_->target_corner : nullptr, a + nm::field::AiRecord::target_corner };
    }
    nm::HybridNativeCell<nm::field::AiRecord::target_vector_quadrant_t> target_vector_quadrant() const noexcept {
        return { rec_ ? &rec_->target_vector_quadrant : nullptr, a + nm::field::AiRecord::target_vector_quadrant };
    }
    nm::HybridNativeCell<nm::field::AiRecord::target_state_at_plan_t> target_state_at_plan() const noexcept {
        return { rec_ ? &rec_->target_state_at_plan : nullptr, a + nm::field::AiRecord::target_state_at_plan };
    }
    nm::HybridNativeCell<nm::field::AiRecord::punishment_countdown_t> punishment_countdown() const noexcept {
        return { rec_ ? &rec_->punishment_countdown : nullptr, a + nm::field::AiRecord::punishment_countdown };
    }
    nm::HybridNativeCell<nm::field::AiRecord::estimate_of_68_t> estimate_of_68() const noexcept {
        return { rec_ ? &rec_->estimate_of_68 : nullptr, a + nm::field::AiRecord::estimate_of_68 };
    }
    nm::HybridNativeCell<nm::field::AiRecord::heading_t> heading() const noexcept {
        return { rec_ ? &rec_->heading : nullptr, a + nm::field::AiRecord::heading };
    }
    nm::HybridNativeCell<nm::field::AiRecord::target_distance_t> target_distance() const noexcept {
        return { rec_ ? &rec_->target_distance : nullptr, a + nm::field::AiRecord::target_distance };
    }
    nm::HybridNativeCell<nm::field::AiRecord::corner_distance_t> corner_distance() const noexcept {
        return { rec_ ? &rec_->corner_distance : nullptr, a + nm::field::AiRecord::corner_distance };
    }
    nm::HybridNativeCell<nm::field::AiRecord::corner_distance_1_t> corner_distance_1() const noexcept {
        return { rec_ ? &rec_->corner_distance_1 : nullptr, a + nm::field::AiRecord::corner_distance_1 };
    }
    nm::HybridNativeCell<nm::field::AiRecord::corner_distance_2_t> corner_distance_2() const noexcept {
        return { rec_ ? &rec_->corner_distance_2 : nullptr, a + nm::field::AiRecord::corner_distance_2 };
    }
    nm::HybridNativeCell<nm::field::AiRecord::corner_distance_3_t> corner_distance_3() const noexcept {
        return { rec_ ? &rec_->corner_distance_3 : nullptr, a + nm::field::AiRecord::corner_distance_3 };
    }
    nm::HybridNativeCell<nm::field::AiRecord::reach_distance_t> reach_distance() const noexcept {
        return { rec_ ? &rec_->reach_distance : nullptr, a + nm::field::AiRecord::reach_distance };
    }
    nm::HybridNativeCell<nm::field::AiRecord::ai_flags_t> ai_flags() const noexcept {
        return { rec_ ? &rec_->ai_flags : nullptr, a + nm::field::AiRecord::ai_flags };
    }
    nm::HybridNativeCell<nm::field::AiRecord::place_bits_t> place_bits() const noexcept {
        return { rec_ ? &rec_->place_bits : nullptr, a + nm::field::AiRecord::place_bits };
    }
    nm::HybridNativeCell<nm::field::AiRecord::choice_bits_t> choice_bits() const noexcept {
        return { rec_ ? &rec_->choice_bits : nullptr, a + nm::field::AiRecord::choice_bits };
    }
    nm::HybridNativeCell<nm::field::AiRecord::follow_up_plan_t> follow_up_plan() const noexcept {
        return { rec_ ? &rec_->follow_up_plan : nullptr, a + nm::field::AiRecord::follow_up_plan };
    }
    nm::HybridNativeCell<nm::field::AiRecord::move_list_t> move_list() const noexcept {
        return { rec_ ? &rec_->move_list : nullptr, a + nm::field::AiRecord::move_list };
    }
    nm::HybridNativeCell<nm::field::AiRecord::level_values_t> level_values() const noexcept {
        return { rec_ ? &rec_->level_values : nullptr, a + nm::field::AiRecord::level_values };
    }
    nm::HybridNativeCell<nm::field::AiRecord::reading_90_t> reading_90() const noexcept {
        return { rec_ ? &rec_->reading_90 : nullptr, a + nm::field::AiRecord::reading_90 };
    }
    nm::HybridNativeCell<nm::field::AiRecord::plan_counter_9a_t> plan_counter_9a() const noexcept {
        return { rec_ ? &rec_->plan_counter_9a : nullptr, a + nm::field::AiRecord::plan_counter_9a };
    }
    nm::HybridNativeCell<nm::field::AiRecord::plan_step_count_t> plan_step_count() const noexcept {
        return { rec_ ? &rec_->plan_step_count : nullptr, a + nm::field::AiRecord::plan_step_count };
    }
    nm::HybridNativeCell<nm::field::AiRecord::plan_distance_t> plan_distance() const noexcept {
        return { rec_ ? &rec_->plan_distance : nullptr, a + nm::field::AiRecord::plan_distance };
    }
    nm::HybridNativeCell<nm::field::AiRecord::plan_point_x_t> plan_point_x() const noexcept {
        return { rec_ ? &rec_->plan_point_x : nullptr, a + nm::field::AiRecord::plan_point_x };
    }
    nm::HybridNativeCell<nm::field::AiRecord::plan_point_y_t> plan_point_y() const noexcept {
        return { rec_ ? &rec_->plan_point_y : nullptr, a + nm::field::AiRecord::plan_point_y };
    }
    nm::HybridNativeCell<nm::field::AiRecord::plan_point_z_t> plan_point_z() const noexcept {
        return { rec_ ? &rec_->plan_point_z : nullptr, a + nm::field::AiRecord::plan_point_z };
    }
    nm::HybridNativeBeLowByteCell<nm::field::AiRecord::own_vector_quadrant_t> flag_43() const noexcept {
        return { rec_ ? &rec_->own_vector_quadrant : nullptr, a + nm::field::AiRecord::flag_43 };
    }
    nm::HybridNativeCell<nm::field::AiRecord::word_5c_t> word_5c() const noexcept {
        return { rec_ ? &rec_->word_5c : nullptr, a + nm::field::AiRecord::word_5c };
    }
    nm::HybridNativeBitCastCell<nm::field::AiRecord::word_c_t, nm::field::AiRecord::buttons_held_t> word_c() const noexcept {
        return { rec_ ? &rec_->buttons_held : nullptr, a + nm::field::AiRecord::word_c };
    }
    nm::HybridNativeBitCastCell<s8, u8> stick_x() const noexcept {
        return { rec_ ? &rec_->gap_012[0] : nullptr, a + 0x12u };
    }
    nm::HybridNativeArrayBitCastCell<s32, 4> idle_timer_58() const noexcept {
        return { rec_ ? &rec_->gap_058 : nullptr, a + 0x58u };
    }
    nm::HybridNativeCell<f32> corner_distance_at(s32 idx) const noexcept {
        f32* ptr = nullptr;
        if (rec_) {
            switch (idx) {
            case 0: ptr = &rec_->corner_distance; break;
            case 1: ptr = &rec_->corner_distance_1; break;
            case 2: ptr = &rec_->corner_distance_2; break;
            case 3: ptr = &rec_->corner_distance_3; break;
            default: break;
            }
        }
        return { ptr, a + nm::field::AiRecord::corner_distance + static_cast<u32>(idx * 4) };
    }
    nm::HybridNativeBitCastCell<s8, u8> body_point_at(s32 idx) const noexcept {
        u8* ptr = (rec_ && idx >= 0 && idx < 6) ? &rec_->gap_094[static_cast<std::size_t>(idx)] : nullptr;
        return { ptr, a + 0x94u + static_cast<u32>(idx) };
    }
    nm::HybridNativeCell<f32> body_part_estimate_at(s32 idx) const noexcept {
        f32* ptr = nullptr;
        if (rec_) {
            switch (idx) {
            case 0: ptr = &rec_->body_part_estimate_0; break;
            case 1: ptr = &rec_->body_part_estimate_1; break;
            case 2: ptr = &rec_->body_part_estimate_2; break;
            case 3: ptr = &rec_->body_part_estimate_3; break;
            case 4: ptr = &rec_->body_part_estimate_4; break;
            default: break;
            }
        }
        return { ptr, a + 0x28u + static_cast<u32>(idx * 4) };
    }
};

// AppearanceView -- Packed wrestler appearance choices: body type, skin, attire pieces and their colours.
struct AppearanceView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr AppearanceView from(u32 addr) { return AppearanceView(addr); }
    static inline AppearanceView from(P<void> p) { return AppearanceView(p.a); }
    template <class T> static inline AppearanceView from(P<T> p) { return AppearanceView(p.a); }
    Ref<nm::field::Appearance::body_type_t> body_type() const { return at<nm::field::Appearance::body_type_t>(nm::field::Appearance::body_type); }
    Ref<nm::field::Appearance::skin_t> skin() const { return at<nm::field::Appearance::skin_t>(nm::field::Appearance::skin); }
    Ref<nm::field::Appearance::ring_attire_t> ring_attire() const { return at<nm::field::Appearance::ring_attire_t>(nm::field::Appearance::ring_attire); }
    Ref<nm::field::Appearance::ring_attire_colour_1_t> ring_attire_colour_1() const { return at<nm::field::Appearance::ring_attire_colour_1_t>(nm::field::Appearance::ring_attire_colour_1); }
    Ref<nm::field::Appearance::ring_attire_colour_2_t> ring_attire_colour_2() const { return at<nm::field::Appearance::ring_attire_colour_2_t>(nm::field::Appearance::ring_attire_colour_2); }
    Ref<nm::field::Appearance::upper_body_t> upper_body() const { return at<nm::field::Appearance::upper_body_t>(nm::field::Appearance::upper_body); }
    Ref<nm::field::Appearance::upper_body_colour_1_t> upper_body_colour_1() const { return at<nm::field::Appearance::upper_body_colour_1_t>(nm::field::Appearance::upper_body_colour_1); }
    Ref<nm::field::Appearance::upper_body_colour_2_t> upper_body_colour_2() const { return at<nm::field::Appearance::upper_body_colour_2_t>(nm::field::Appearance::upper_body_colour_2); }
    Ref<nm::field::Appearance::entrance_attire_t> entrance_attire() const { return at<nm::field::Appearance::entrance_attire_t>(nm::field::Appearance::entrance_attire); }
    Ref<nm::field::Appearance::entrance_attire_colour_1_t> entrance_attire_colour_1() const { return at<nm::field::Appearance::entrance_attire_colour_1_t>(nm::field::Appearance::entrance_attire_colour_1); }
    Ref<nm::field::Appearance::entrance_attire_colour_2_t> entrance_attire_colour_2() const { return at<nm::field::Appearance::entrance_attire_colour_2_t>(nm::field::Appearance::entrance_attire_colour_2); }
    Ref<nm::field::Appearance::weapon_t> weapon() const { return at<nm::field::Appearance::weapon_t>(nm::field::Appearance::weapon); }
    Ref<nm::field::Appearance::gloves_t> gloves() const { return at<nm::field::Appearance::gloves_t>(nm::field::Appearance::gloves); }
    Ref<nm::field::Appearance::gloves_colour_t> gloves_colour() const { return at<nm::field::Appearance::gloves_colour_t>(nm::field::Appearance::gloves_colour); }
    Ref<nm::field::Appearance::tattoo_t> tattoo() const { return at<nm::field::Appearance::tattoo_t>(nm::field::Appearance::tattoo); }
    Ref<nm::field::Appearance::wrist_t> wrist() const { return at<nm::field::Appearance::wrist_t>(nm::field::Appearance::wrist); }
    Ref<nm::field::Appearance::wrist_colour_t> wrist_colour() const { return at<nm::field::Appearance::wrist_colour_t>(nm::field::Appearance::wrist_colour); }
    Ref<nm::field::Appearance::left_elbow_t> left_elbow() const { return at<nm::field::Appearance::left_elbow_t>(nm::field::Appearance::left_elbow); }
    Ref<nm::field::Appearance::left_elbow_colour_t> left_elbow_colour() const { return at<nm::field::Appearance::left_elbow_colour_t>(nm::field::Appearance::left_elbow_colour); }
    Ref<nm::field::Appearance::right_elbow_t> right_elbow() const { return at<nm::field::Appearance::right_elbow_t>(nm::field::Appearance::right_elbow); }
    Ref<nm::field::Appearance::right_elbow_colour_t> right_elbow_colour() const { return at<nm::field::Appearance::right_elbow_colour_t>(nm::field::Appearance::right_elbow_colour); }
    Ref<nm::field::Appearance::left_knee_t> left_knee() const { return at<nm::field::Appearance::left_knee_t>(nm::field::Appearance::left_knee); }
    Ref<nm::field::Appearance::left_knee_colour_t> left_knee_colour() const { return at<nm::field::Appearance::left_knee_colour_t>(nm::field::Appearance::left_knee_colour); }
    Ref<nm::field::Appearance::right_knee_t> right_knee() const { return at<nm::field::Appearance::right_knee_t>(nm::field::Appearance::right_knee); }
    Ref<nm::field::Appearance::right_knee_colour_t> right_knee_colour() const { return at<nm::field::Appearance::right_knee_colour_t>(nm::field::Appearance::right_knee_colour); }
    Ref<nm::field::Appearance::boots_t> boots() const { return at<nm::field::Appearance::boots_t>(nm::field::Appearance::boots); }
    Ref<nm::field::Appearance::boots_colour_1_t> boots_colour_1() const { return at<nm::field::Appearance::boots_colour_1_t>(nm::field::Appearance::boots_colour_1); }
    Ref<nm::field::Appearance::boots_colour_2_t> boots_colour_2() const { return at<nm::field::Appearance::boots_colour_2_t>(nm::field::Appearance::boots_colour_2); }
    Ref<nm::field::Appearance::head_t> head() const { return at<nm::field::Appearance::head_t>(nm::field::Appearance::head); }
    Ref<nm::field::Appearance::face_t> face() const { return at<nm::field::Appearance::face_t>(nm::field::Appearance::face); }
    Ref<nm::field::Appearance::hair_t> hair() const { return at<nm::field::Appearance::hair_t>(nm::field::Appearance::hair); }
    Ref<nm::field::Appearance::hair_colour_t> hair_colour() const { return at<nm::field::Appearance::hair_colour_t>(nm::field::Appearance::hair_colour); }
    Ref<nm::field::Appearance::front_hair_t> front_hair() const { return at<nm::field::Appearance::front_hair_t>(nm::field::Appearance::front_hair); }
    Ref<nm::field::Appearance::facial_hair_t> facial_hair() const { return at<nm::field::Appearance::facial_hair_t>(nm::field::Appearance::facial_hair); }
    Ref<nm::field::Appearance::mask_t> mask() const { return at<nm::field::Appearance::mask_t>(nm::field::Appearance::mask); }
    Ref<nm::field::Appearance::hat_t> hat() const { return at<nm::field::Appearance::hat_t>(nm::field::Appearance::hat); }
    Ref<nm::field::Appearance::hat_colour_t> hat_colour() const { return at<nm::field::Appearance::hat_colour_t>(nm::field::Appearance::hat_colour); }
    Ref<nm::field::Appearance::photo_t> photo() const { return at<nm::field::Appearance::photo_t>(nm::field::Appearance::photo); }
};

// AudioDmaRecordView -- Audio sample DMA cache entry (list links, ROM start, buffer, frames left).
struct AudioDmaRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr AudioDmaRecordView from(u32 addr) { return AudioDmaRecordView(addr); }
    static inline AudioDmaRecordView from(P<void> p) { return AudioDmaRecordView(p.a); }
    template <class T> static inline AudioDmaRecordView from(P<T> p) { return AudioDmaRecordView(p.a); }
    Ref<nm::field::AudioDmaRecord::next_t> next() const { return at<nm::field::AudioDmaRecord::next_t>(nm::field::AudioDmaRecord::next); }
    Ref<nm::field::AudioDmaRecord::previous_t> previous() const { return at<nm::field::AudioDmaRecord::previous_t>(nm::field::AudioDmaRecord::previous); }
    Ref<nm::field::AudioDmaRecord::frames_left_t> frames_left() const { return at<nm::field::AudioDmaRecord::frames_left_t>(nm::field::AudioDmaRecord::frames_left); }
    Ref<nm::field::AudioDmaRecord::rom_start_t> rom_start() const { return at<nm::field::AudioDmaRecord::rom_start_t>(nm::field::AudioDmaRecord::rom_start); }
    Ref<nm::field::AudioDmaRecord::buffer_t> buffer() const { return at<nm::field::AudioDmaRecord::buffer_t>(nm::field::AudioDmaRecord::buffer); }
    Ref<nm::field::AudioDmaRecord::next_s_t> next_s() const { return at<nm::field::AudioDmaRecord::next_s_t>(nm::field::AudioDmaRecord::next_s); }
    Ref<nm::field::AudioDmaRecord::prev_s_t> prev_s() const { return at<nm::field::AudioDmaRecord::prev_s_t>(nm::field::AudioDmaRecord::prev_s); }
    Ref<nm::field::AudioDmaRecord::size_t> size() const { return at<nm::field::AudioDmaRecord::size_t>(nm::field::AudioDmaRecord::size); }
    Ref<nm::field::AudioDmaRecord::word_8_t> word_8() const { return at<nm::field::AudioDmaRecord::word_8_t>(nm::field::AudioDmaRecord::word_8); }
};

// BitCursorView -- Bit-level cursor over a byte buffer, used when packing and unpacking save data.
struct BitCursorView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BitCursorView from(u32 addr) { return BitCursorView(addr); }
    static inline BitCursorView from(P<void> p) { return BitCursorView(p.a); }
    template <class T> static inline BitCursorView from(P<T> p) { return BitCursorView(p.a); }
    Ref<nm::field::BitCursor::data_t> data() const { return at<nm::field::BitCursor::data_t>(nm::field::BitCursor::data); }
    Ref<nm::field::BitCursor::size_t> size() const { return at<nm::field::BitCursor::size_t>(nm::field::BitCursor::size); }
    Ref<nm::field::BitCursor::bit_t> bit() const { return at<nm::field::BitCursor::bit_t>(nm::field::BitCursor::bit); }
    Ref<nm::field::BitCursor::byte_t> byte() const { return at<nm::field::BitCursor::byte_t>(nm::field::BitCursor::byte); }
};

// BoneView -- Skeleton / scene-graph node: parent, child and next links, vertices, display list, draw object, hidden flag and local position.
// Bones form the trees that models, HUD pieces and menu objects are drawn from.
struct BoneView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BoneView from(u32 addr) { return BoneView(addr); }
    static inline BoneView from(P<void> p) { return BoneView(p.a); }
    template <class T> static inline BoneView from(P<T> p) { return BoneView(p.a); }
    Ref<nm::field::Bone::parent_t> parent() const { return at<nm::field::Bone::parent_t>(nm::field::Bone::parent); }
    Ref<nm::field::Bone::child_t> child() const { return at<nm::field::Bone::child_t>(nm::field::Bone::child); }
    Ref<nm::field::Bone::next_t> next() const { return at<nm::field::Bone::next_t>(nm::field::Bone::next); }
    Ref<nm::field::Bone::vertices_t> vertices() const { return at<nm::field::Bone::vertices_t>(nm::field::Bone::vertices); }
    Ref<nm::field::Bone::display_list_t> display_list() const { return at<nm::field::Bone::display_list_t>(nm::field::Bone::display_list); }
    Ref<nm::field::Bone::draw_object_t> draw_object() const { return at<nm::field::Bone::draw_object_t>(nm::field::Bone::draw_object); }
    Ref<nm::field::Bone::hidden_t> hidden() const { return at<nm::field::Bone::hidden_t>(nm::field::Bone::hidden); }
    Ref<nm::field::Bone::own_display_list_t> own_display_list() const { return at<nm::field::Bone::own_display_list_t>(nm::field::Bone::own_display_list); }
    Ref<nm::field::Bone::part_flag_6_t> part_flag_6() const { return at<nm::field::Bone::part_flag_6_t>(nm::field::Bone::part_flag_6); }
    Ref<nm::field::Bone::vertex_count_t> vertex_count() const { return at<nm::field::Bone::vertex_count_t>(nm::field::Bone::vertex_count); }
    Ref<nm::field::Bone::x_t> x() const { return at<nm::field::Bone::x_t>(nm::field::Bone::x); }
    Ref<nm::field::Bone::y_t> y() const { return at<nm::field::Bone::y_t>(nm::field::Bone::y); }
    Ref<nm::field::Bone::z_t> z() const { return at<nm::field::Bone::z_t>(nm::field::Bone::z); }
    Ref<nm::field::Bone::flag_f4_t> flag_f4() const { return at<nm::field::Bone::flag_f4_t>(nm::field::Bone::flag_f4); }
    Ref<nm::field::Bone::flag_1d0_t> flag_1d0() const { return at<nm::field::Bone::flag_1d0_t>(nm::field::Bone::flag_1d0); }
    Ref<nm::field::Bone::next_4_t> next_4() const { return at<nm::field::Bone::next_4_t>(nm::field::Bone::next_4); }
    Ref<nm::field::Bone::draw_flags_i_t> draw_flags_i() const { return at<nm::field::Bone::draw_flags_i_t>(nm::field::Bone::draw_flags_i); }
};

// ClockView -- Clock value (minutes, seconds, sub-steps).
struct ClockView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ClockView from(u32 addr) { return ClockView(addr); }
    static inline ClockView from(P<void> p) { return ClockView(p.a); }
    template <class T> static inline ClockView from(P<T> p) { return ClockView(p.a); }
    Ref<nm::field::Clock::minutes_t> minutes() const { return at<nm::field::Clock::minutes_t>(nm::field::Clock::minutes); }
    Ref<nm::field::Clock::seconds_t> seconds() const { return at<nm::field::Clock::seconds_t>(nm::field::Clock::seconds); }
    Ref<nm::field::Clock::sub_steps_t> sub_steps() const { return at<nm::field::Clock::sub_steps_t>(nm::field::Clock::sub_steps); }
};

// ColourView -- Four-byte colour stored as alpha, red, green, blue.
struct ColourView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ColourView from(u32 addr) { return ColourView(addr); }
    static inline ColourView from(P<void> p) { return ColourView(p.a); }
    template <class T> static inline ColourView from(P<T> p) { return ColourView(p.a); }
    Ref<nm::field::Colour::alpha_t> alpha() const { return at<nm::field::Colour::alpha_t>(nm::field::Colour::alpha); }
    Ref<nm::field::Colour::red_t> red() const { return at<nm::field::Colour::red_t>(nm::field::Colour::red); }
    Ref<nm::field::Colour::green_t> green() const { return at<nm::field::Colour::green_t>(nm::field::Colour::green); }
    Ref<nm::field::Colour::blue_t> blue() const { return at<nm::field::Colour::blue_t>(nm::field::Colour::blue); }
};

// ControlHistoryView -- Per-slot controller history: held and pressed button histories plus stick position.
struct ControlHistoryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ControlHistoryView from(u32 addr) { return ControlHistoryView(addr); }
    static inline ControlHistoryView from(P<void> p) { return ControlHistoryView(p.a); }
    template <class T> static inline ControlHistoryView from(P<T> p) { return ControlHistoryView(p.a); }
    nm::HybridNativeCell<nm::field::ControlHistory::held_history_t> held_history() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistory::held_history);
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlHistory::held_prev_t> held_prev() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistory::held_prev);
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlHistory::pressed_history_t> pressed_history() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistory::pressed_history);
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlHistory::pressed_prev_t> pressed_prev() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistory::pressed_prev);
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlHistory::held_t> held() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistory::held);
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlHistory::pressed_t> pressed() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistory::pressed);
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlHistory::stick_x_t> stick_x() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistory::stick_x);
        return {nm::state::control_history_s16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlHistory::stick_y_t> stick_y() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistory::stick_y);
        return {nm::state::control_history_s16_ptr(ga), ga};
    }
    nm::HybridNativeCell<u16> held_ring_at(u32 idx) const {
        const u32 ga = a + idx * 2u;
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
    nm::HybridNativeCell<s16> input_stick_x() const {
        const u32 ga = a + 0x2Cu;
        return {nm::state::control_history_s16_ptr(ga), ga};
    }
    nm::HybridNativeCell<s16> input_stick_y() const {
        const u32 ga = a + 0x2Eu;
        return {nm::state::control_history_s16_ptr(ga), ga};
    }
    nm::HybridNativeCell<s8> taunt() const {
        const u32 ga = a + 0x30u;
        return {nm::state::control_history_taunt_ptr(ga), ga};
    }
};

// DrawObjectView -- Drawable mesh instance: flags, centre point, depth-sort values, point range, and mesh / pool pointers.
// Attached to a bone; carries what the renderer needs to sort and draw that piece.
struct DrawObjectView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr DrawObjectView from(u32 addr) { return DrawObjectView(addr); }
    static inline DrawObjectView from(P<void> p) { return DrawObjectView(p.a); }
    template <class T> static inline DrawObjectView from(P<T> p) { return DrawObjectView(p.a); }
    Ref<nm::field::DrawObject::flags_t> flags() const { return at<nm::field::DrawObject::flags_t>(nm::field::DrawObject::flags); }
    Ref<nm::field::DrawObject::centre_x_t> centre_x() const { return at<nm::field::DrawObject::centre_x_t>(nm::field::DrawObject::centre_x); }
    Ref<nm::field::DrawObject::centre_y_t> centre_y() const { return at<nm::field::DrawObject::centre_y_t>(nm::field::DrawObject::centre_y); }
    Ref<nm::field::DrawObject::centre_z_t> centre_z() const { return at<nm::field::DrawObject::centre_z_t>(nm::field::DrawObject::centre_z); }
    Ref<nm::field::DrawObject::depth_bias_t> depth_bias() const { return at<nm::field::DrawObject::depth_bias_t>(nm::field::DrawObject::depth_bias); }
    Ref<nm::field::DrawObject::depth_t> depth() const { return at<nm::field::DrawObject::depth_t>(nm::field::DrawObject::depth); }
    Ref<nm::field::DrawObject::point_count_t> point_count() const { return at<nm::field::DrawObject::point_count_t>(nm::field::DrawObject::point_count); }
    Ref<nm::field::DrawObject::first_point_t> first_point() const { return at<nm::field::DrawObject::first_point_t>(nm::field::DrawObject::first_point); }
    Ref<nm::field::DrawObject::mesh_t> mesh() const { return at<nm::field::DrawObject::mesh_t>(nm::field::DrawObject::mesh); }
    Ref<nm::field::DrawObject::pool_t> pool() const { return at<nm::field::DrawObject::pool_t>(nm::field::DrawObject::pool); }
    Ref<nm::field::DrawObject::word_4_t> word_4() const { return at<nm::field::DrawObject::word_4_t>(nm::field::DrawObject::word_4); }
    Ref<nm::field::DrawObject::float_20_t> float_20() const { return at<nm::field::DrawObject::float_20_t>(nm::field::DrawObject::float_20); }
    Ref<nm::field::DrawObject::depth_f_t> depth_f() const { return at<nm::field::DrawObject::depth_f_t>(nm::field::DrawObject::depth_f); }
    Ref<nm::field::DrawObject::next_u_t> next_u() const { return at<nm::field::DrawObject::next_u_t>(nm::field::DrawObject::next_u); }
    Ref<nm::field::DrawObject::depth_bias_i_t> depth_bias_i() const { return at<nm::field::DrawObject::depth_bias_i_t>(nm::field::DrawObject::depth_bias_i); }
    Ref<nm::field::DrawObject::tri_count_t> tri_count() const { return at<nm::field::DrawObject::tri_count_t>(nm::field::DrawObject::tri_count); }
    Ref<nm::field::DrawObject::next_i_t> next_i() const { return at<nm::field::DrawObject::next_i_t>(nm::field::DrawObject::next_i); }
    Ref<nm::field::DrawObject::byte_1a_t> byte_1a() const { return at<nm::field::DrawObject::byte_1a_t>(nm::field::DrawObject::byte_1a); }
    Ref<nm::field::DrawObject::word_20_u8_t> word_20_u8() const { return at<nm::field::DrawObject::word_20_u8_t>(nm::field::DrawObject::word_20_u8); }
    Ref<nm::field::DrawObject::word_120_u_t> word_120_u() const { return at<nm::field::DrawObject::word_120_u_t>(nm::field::DrawObject::word_120_u); }
    Ref<nm::field::DrawObject::word_10_u_t> word_10_u() const { return at<nm::field::DrawObject::word_10_u_t>(nm::field::DrawObject::word_10_u); }
};

// EditPadView -- Controller snapshot used by the editor and menus (stick, held/pressed/released buttons, auto-repeat).
struct EditPadView : ViewBase {
    NM_CACHED_VIEW_CTORS(EditPadView, nm::native_data::EditorState, nm::state::editor_pad_at(a))
    nm::HybridNativeCell<nm::field::EditPad::stick_x_t> stick_x() const noexcept {
        return { rec_ ? &rec_->stick_x : nullptr, a + nm::field::EditPad::stick_x };
    }
    nm::HybridNativeCell<nm::field::EditPad::stick_y_t> stick_y() const noexcept {
        return { rec_ ? &rec_->stick_y : nullptr, a + nm::field::EditPad::stick_y };
    }
    nm::HybridNativeCell<nm::field::EditPad::held_t> held() const noexcept {
        return { rec_ ? &rec_->held : nullptr, a + nm::field::EditPad::held };
    }
    nm::HybridNativeCell<nm::field::EditPad::pressed_t> pressed() const noexcept {
        return { rec_ ? &rec_->pressed : nullptr, a + nm::field::EditPad::pressed };
    }
    nm::HybridNativeCell<nm::field::EditPad::released_t> released() const noexcept {
        return { rec_ ? &rec_->released : nullptr, a + nm::field::EditPad::released };
    }
    nm::HybridNativeCell<nm::field::EditPad::changed_t> changed() const noexcept {
        return { rec_ ? &rec_->changed : nullptr, a + nm::field::EditPad::changed };
    }
    nm::HybridNativeCell<nm::field::EditPad::slow_repeat_t> slow_repeat() const noexcept {
        return { rec_ ? &rec_->slow_repeat : nullptr, a + nm::field::EditPad::slow_repeat };
    }
    nm::HybridNativeCell<nm::field::EditPad::repeating_t> repeating() const noexcept {
        return { rec_ ? &rec_->repeating : nullptr, a + nm::field::EditPad::repeating };
    }
};

// EditorPageView -- One editor page descriptor: cursor, back page, and its enter / leave / run handlers.
struct EditorPageView : ViewBase {
    NM_CACHED_VIEW_CTORS(EditorPageView, nm::native_data::EditorPage, nm::state::editor_page_at(a))
    nm::HybridNativeCell<nm::field::EditorPage::cursor_t> cursor() const noexcept {
        return { rec_ ? &rec_->cursor : nullptr, a + nm::field::EditorPage::cursor };
    }
    nm::HybridNativeCell<nm::field::EditorPage::back_page_t> back_page() const noexcept {
        return { rec_ ? &rec_->back_page : nullptr, a + nm::field::EditorPage::back_page };
    }
    nm::HybridNativeCell<nm::field::EditorPage::enter_t> enter() const noexcept {
        return { rec_ ? &rec_->enter : nullptr, a + nm::field::EditorPage::enter };
    }
    nm::HybridNativeCell<nm::field::EditorPage::leave_t> leave() const noexcept {
        return { rec_ ? &rec_->leave : nullptr, a + nm::field::EditorPage::leave };
    }
    nm::HybridNativeCell<nm::field::EditorPage::run_t> run() const noexcept {
        return { rec_ ? &rec_->run : nullptr, a + nm::field::EditorPage::run };
    }
};

// EditorStateView -- Working state of the superstar editor: input, current page, the superstar and costume being edited, and per-page values.
// Single shared instance driving every page of the create / edit superstar flow.
struct EditorStateView : ViewBase {
    NM_CACHED_VIEW_CTORS(EditorStateView, nm::native_data::EditorState, nm::state::editor_state_at(a))
    nm::HybridNativeCell<nm::field::EditorState::edit_kind_t> edit_kind() const noexcept {
        return { rec_ ? &rec_->edit_kind : nullptr, a + nm::field::EditorState::edit_kind };
    }
    nm::HybridNativeCell<nm::field::EditorState::stick_x_t> stick_x() const noexcept {
        return { rec_ ? &rec_->stick_x : nullptr, a + nm::field::EditorState::stick_x };
    }
    nm::HybridNativeCell<nm::field::EditorState::stick_y_t> stick_y() const noexcept {
        return { rec_ ? &rec_->stick_y : nullptr, a + nm::field::EditorState::stick_y };
    }
    nm::HybridNativeCell<nm::field::EditorState::held_t> held() const noexcept {
        return { rec_ ? &rec_->held : nullptr, a + nm::field::EditorState::held };
    }
    nm::HybridNativeCell<nm::field::EditorState::pressed_t> pressed() const noexcept {
        return { rec_ ? &rec_->pressed : nullptr, a + nm::field::EditorState::pressed };
    }
    nm::HybridNativeCell<nm::field::EditorState::repeating_t> repeating() const noexcept {
        return { rec_ ? &rec_->repeating : nullptr, a + nm::field::EditorState::repeating };
    }
    nm::HybridNativeCell<nm::field::EditorState::page_t> page() const noexcept {
        return { rec_ ? &rec_->page : nullptr, a + nm::field::EditorState::page };
    }
    nm::HybridNativeCell<nm::field::EditorState::page_number_t> page_number() const noexcept {
        return { rec_ ? &rec_->page_number : nullptr, a + nm::field::EditorState::page_number };
    }
    nm::HybridNativeCell<nm::field::EditorState::pages_t> pages() const noexcept {
        return { rec_ ? &rec_->pages[0].cursor : nullptr, a + nm::field::EditorState::pages };
    }
    nm::HybridNativeCell<nm::field::EditorState::music_t> music() const noexcept {
        return { rec_ ? &rec_->music : nullptr, a + nm::field::EditorState::music };
    }
    nm::HybridNativeCell<nm::field::EditorState::superstar_t> superstar() const noexcept {
        return { rec_ ? &rec_->superstar : nullptr, a + nm::field::EditorState::superstar };
    }
    nm::HybridNativeCell<nm::field::EditorState::costume_t> costume() const noexcept {
        return { rec_ ? &rec_->costume : nullptr, a + nm::field::EditorState::costume };
    }
    nm::HybridNativeCell<nm::field::EditorState::state_260_t> state_260() const noexcept {
        return { rec_ ? &rec_->state_260 : nullptr, a + nm::field::EditorState::state_260 };
    }
    nm::HybridNativeBeLowByteCell<u16> stand_style() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[0] : nullptr, a + nm::field::EditorState::stand_style };
    }
    nm::HybridNativeCell<nm::field::EditorState::weapon_entry_t> weapon_entry() const noexcept {
        return { rec_ ? &rec_->weapon_entry : nullptr, a + nm::field::EditorState::weapon_entry };
    }
    nm::HybridNativeCell<nm::field::EditorState::actors_t> actors() const noexcept {
        return { rec_ ? &rec_->actors : nullptr, a + nm::field::EditorState::actors };
    }
    nm::HybridNativeCell<nm::field::EditorState::next_screen_words_t> next_screen_words() const noexcept {
        return { rec_ ? &rec_->next_screen_words : nullptr, a + nm::field::EditorState::next_screen_words };
    }
    nm::HybridNativeCell<nm::field::EditorState::actor_draw_flags_t> actor_draw_flags() const noexcept {
        return { rec_ ? &rec_->actor_draw_flags_arr[0] : nullptr, a + nm::field::EditorState::actor_draw_flags };
    }
    nm::HybridNativeCell<nm::field::EditorState::actor_flags_4c8_t> actor_flags_4c8() const noexcept {
        return { rec_ ? &rec_->actor_draw_flags_arr[1] : nullptr, a + nm::field::EditorState::actor_flags_4c8 };
    }
    nm::HybridNativeCell<s32> actor_draw_flags_at(s32 idx) const noexcept {
        return { (rec_ && static_cast<u32>(idx) < 4u) ? &rec_->actor_draw_flags_arr[static_cast<u32>(idx)] : nullptr,
                 a + nm::field::EditorState::actor_draw_flags + static_cast<u32>(idx) * 4u };
    }
    nm::HybridNativeCell<nm::field::EditorState::money_t> money() const noexcept {
        return { rec_ ? &rec_->money : nullptr, a + nm::field::EditorState::money };
    }
    nm::HybridNativeCell<nm::field::EditorState::mall_discount_t> mall_discount() const noexcept {
        return { rec_ ? &rec_->mall_discount : nullptr, a + nm::field::EditorState::mall_discount };
    }
    nm::HybridNativeCell<nm::field::EditorState::unlocked_count_t> unlocked_count() const noexcept {
        return { rec_ ? &rec_->unlocked_count : nullptr, a + nm::field::EditorState::unlocked_count };
    }
    nm::HybridNativeCell<nm::field::EditorState::edit_mode_t> edit_mode() const noexcept {
        return { rec_ ? &rec_->edit_mode : nullptr, a + nm::field::EditorState::edit_mode };
    }
    nm::HybridNativeCell<nm::field::EditorState::saved_page_number_t> saved_page_number() const noexcept {
        return { rec_ ? &rec_->pages[3].back_page : nullptr, a + nm::field::EditorState::saved_page_number };
    }
    nm::HybridNativeCell<nm::field::EditorState::state_264_t> state_264() const noexcept {
        return { rec_ ? &rec_->state_264 : nullptr, a + nm::field::EditorState::state_264 };
    }
    nm::HybridNativeCell<nm::field::EditorState::profile_weight_t> profile_weight() const noexcept {
        return { rec_ ? &rec_->profile_weight : nullptr, a + nm::field::EditorState::profile_weight };
    }
    nm::HybridNativeCell<nm::field::EditorState::select_weight_t> select_weight() const noexcept {
        return { rec_ ? &rec_->select_weight : nullptr, a + nm::field::EditorState::select_weight };
    }
    nm::HybridNativeCell<nm::field::EditorState::select_flag_t> select_flag() const noexcept {
        return { rec_ ? &rec_->select_flag : nullptr, a + nm::field::EditorState::select_flag };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_0_t> move_slot_0() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[0] : nullptr, a + nm::field::EditorState::move_slot_0 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_1_t> move_slot_1() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[1] : nullptr, a + nm::field::EditorState::move_slot_1 };
    }
    nm::HybridNativeBitCastCell<nm::field::EditorState::move_slot_2_t, u16> move_slot_2() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[2] : nullptr, a + nm::field::EditorState::move_slot_2 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_3_t> move_slot_3() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[3] : nullptr, a + nm::field::EditorState::move_slot_3 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_4_t> move_slot_4() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[4] : nullptr, a + nm::field::EditorState::move_slot_4 };
    }
    nm::HybridNativeBitCastCell<nm::field::EditorState::move_slot_5_t, u16> move_slot_5() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[5] : nullptr, a + nm::field::EditorState::move_slot_5 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_6_t> move_slot_6() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[6] : nullptr, a + nm::field::EditorState::move_slot_6 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_7_t> move_slot_7() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[7] : nullptr, a + nm::field::EditorState::move_slot_7 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_8_t> move_slot_8() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[8] : nullptr, a + nm::field::EditorState::move_slot_8 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_9_t> move_slot_9() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[9] : nullptr, a + nm::field::EditorState::move_slot_9 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_10_t> move_slot_10() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[10] : nullptr, a + nm::field::EditorState::move_slot_10 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_11_t> move_slot_11() const noexcept {
        return { rec_ ? &rec_->move_slots_422_arr[11] : nullptr, a + nm::field::EditorState::move_slot_11 };
    }
    nm::HybridNativeBitCastCell<s16, u16> move_slot_at(s32 idx) const noexcept {
        return { (rec_ && static_cast<u32>(idx) < 12u) ? &rec_->move_slots_422_arr[static_cast<u32>(idx)] : nullptr,
                 a + nm::field::EditorState::move_slot_0 + static_cast<u32>(idx) * 2u };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_0_t> move_rating_0() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_0, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_0 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_1_t> move_rating_1() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_1, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_1 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_2_t> move_rating_2() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_2, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_2 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_3_t> move_rating_3() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_3, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_3 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_4_t> move_rating_4() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_4, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_4 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_5_t> move_rating_5() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_5, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_5 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_6_t> move_rating_6() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_6, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_6 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_7_t> move_rating_7() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_7, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_7 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_8_t> move_rating_8() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_8, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_8 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_rating_9_t> move_rating_9() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_9, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_9 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_param_0_t> move_param_0() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_param_0, 0x448u, nm::state::tier2().editor_state.move_params_arr);
        return { elem, a + nm::field::EditorState::move_param_0 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_param_1_t> move_param_1() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_param_1, 0x448u, nm::state::tier2().editor_state.move_params_arr);
        return { elem, a + nm::field::EditorState::move_param_1 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_param_2_t> move_param_2() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_param_2, 0x448u, nm::state::tier2().editor_state.move_params_arr);
        return { elem, a + nm::field::EditorState::move_param_2 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_param_3_t> move_param_3() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_param_3, 0x448u, nm::state::tier2().editor_state.move_params_arr);
        return { elem, a + nm::field::EditorState::move_param_3 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_param_4_t> move_param_4() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_param_4, 0x448u, nm::state::tier2().editor_state.move_params_arr);
        return { elem, a + nm::field::EditorState::move_param_4 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_param_5_t> move_param_5() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_param_5, 0x448u, nm::state::tier2().editor_state.move_params_arr);
        return { elem, a + nm::field::EditorState::move_param_5 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_param_6_t> move_param_6() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_param_6, 0x448u, nm::state::tier2().editor_state.move_params_arr);
        return { elem, a + nm::field::EditorState::move_param_6 };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_param_7_t> move_param_7() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_param_7, 0x448u, nm::state::tier2().editor_state.move_params_arr);
        return { elem, a + nm::field::EditorState::move_param_7 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_0_t> ability_0() const noexcept {
        return { rec_ ? &rec_->ability_0 : nullptr, a + nm::field::EditorState::ability_0 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_2_t> ability_2() const noexcept {
        return { rec_ ? &rec_->ability_2 : nullptr, a + nm::field::EditorState::ability_2 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_3_t> ability_3() const noexcept {
        return { rec_ ? &rec_->ability_3 : nullptr, a + nm::field::EditorState::ability_3 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_6_t> ability_6() const noexcept {
        return { rec_ ? &rec_->ability_6 : nullptr, a + nm::field::EditorState::ability_6 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_7_t> ability_7() const noexcept {
        return { rec_ ? &rec_->ability_7 : nullptr, a + nm::field::EditorState::ability_7 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_8_t> ability_8() const noexcept {
        return { rec_ ? &rec_->ability_8 : nullptr, a + nm::field::EditorState::ability_8 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_10_t> ability_10() const noexcept {
        return { rec_ ? &rec_->ability_10 : nullptr, a + nm::field::EditorState::ability_10 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_11_t> ability_11() const noexcept {
        return { rec_ ? &rec_->ability_11 : nullptr, a + nm::field::EditorState::ability_11 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_12_t> ability_12() const noexcept {
        return { rec_ ? &rec_->ability_12 : nullptr, a + nm::field::EditorState::ability_12 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_13_t> ability_13() const noexcept {
        return { rec_ ? &rec_->ability_13 : nullptr, a + nm::field::EditorState::ability_13 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_14_t> ability_14() const noexcept {
        return { rec_ ? &rec_->ability_14 : nullptr, a + nm::field::EditorState::ability_14 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_16_t> ability_16() const noexcept {
        return { rec_ ? &rec_->ability_16 : nullptr, a + nm::field::EditorState::ability_16 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_18_t> ability_18() const noexcept {
        return { rec_ ? &rec_->ability_18 : nullptr, a + nm::field::EditorState::ability_18 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_20_t> ability_20() const noexcept {
        return { rec_ ? &rec_->ability_20 : nullptr, a + nm::field::EditorState::ability_20 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_21_t> ability_21() const noexcept {
        return { rec_ ? &rec_->ability_21 : nullptr, a + nm::field::EditorState::ability_21 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_22_t> ability_22() const noexcept {
        return { rec_ ? &rec_->ability_22 : nullptr, a + nm::field::EditorState::ability_22 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_23_t> ability_23() const noexcept {
        return { rec_ ? &rec_->ability_23 : nullptr, a + nm::field::EditorState::ability_23 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_24_t> ability_24() const noexcept {
        return { rec_ ? &rec_->ability_24 : nullptr, a + nm::field::EditorState::ability_24 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_25_t> ability_25() const noexcept {
        return { rec_ ? &rec_->ability_25 : nullptr, a + nm::field::EditorState::ability_25 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_26_t> ability_26() const noexcept {
        return { rec_ ? &rec_->ability_26 : nullptr, a + nm::field::EditorState::ability_26 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_27_t> ability_27() const noexcept {
        return { rec_ ? &rec_->ability_27 : nullptr, a + nm::field::EditorState::ability_27 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_28_t> ability_28() const noexcept {
        return { rec_ ? &rec_->ability_28 : nullptr, a + nm::field::EditorState::ability_28 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_29_t> ability_29() const noexcept {
        return { rec_ ? &rec_->ability_29 : nullptr, a + nm::field::EditorState::ability_29 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_30_t> ability_30() const noexcept {
        return { rec_ ? &rec_->ability_30 : nullptr, a + nm::field::EditorState::ability_30 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_31_t> ability_31() const noexcept {
        return { rec_ ? &rec_->ability_31 : nullptr, a + nm::field::EditorState::ability_31 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_32_t> ability_32() const noexcept {
        return { rec_ ? &rec_->ability_32 : nullptr, a + nm::field::EditorState::ability_32 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_33_t> ability_33() const noexcept {
        return { rec_ ? &rec_->ability_33 : nullptr, a + nm::field::EditorState::ability_33 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_34_t> ability_34() const noexcept {
        return { rec_ ? &rec_->ability_34 : nullptr, a + nm::field::EditorState::ability_34 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_35_t> ability_35() const noexcept {
        return { rec_ ? &rec_->ability_35 : nullptr, a + nm::field::EditorState::ability_35 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_37_t> ability_37() const noexcept {
        return { rec_ ? &rec_->ability_37 : nullptr, a + nm::field::EditorState::ability_37 };
    }
    nm::HybridNativeCell<nm::field::EditorState::subcat_state_t> subcat_state() const noexcept {
        return { rec_ ? &rec_->pages[19].back_page : nullptr, a + nm::field::EditorState::subcat_state };
    }
    nm::HybridNativeCell<nm::field::EditorState::subcat_cursor_t> subcat_cursor() const noexcept {
        return { rec_ ? &rec_->pages[20].back_page : nullptr, a + nm::field::EditorState::subcat_cursor };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slots_flag_t> move_slots_flag() const noexcept {
        return { rec_ ? &rec_->pages[21].back_page : nullptr, a + nm::field::EditorState::move_slots_flag };
    }
    nm::HybridNativeCell<nm::field::EditorState::profile_height_t> profile_height() const noexcept {
        return { rec_ ? &rec_->profile_height : nullptr, a + nm::field::EditorState::profile_height };
    }
    nm::HybridNativeCell<nm::field::EditorState::profile_music_flag_t> profile_music_flag() const noexcept {
        return { rec_ ? &rec_->profile_music_flag : nullptr, a + nm::field::EditorState::profile_music_flag };
    }
    nm::HybridNativeCell<nm::field::EditorState::profile_video_flag_t> profile_video_flag() const noexcept {
        return { rec_ ? &rec_->profile_video_flag : nullptr, a + nm::field::EditorState::profile_video_flag };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_base_t> move_slot_base() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_slot_base, 0x2F6u, nm::state::tier2().editor_state.move_slots_arr);
        return { elem, a + nm::field::EditorState::move_slot_base };
    }
    nm::HybridNativeCell<nm::field::EditorState::move_slot_flags_t> move_slot_flags() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_slot_flags, 0x40Eu, nm::state::tier2().editor_state.move_slot_flags_arr);
        return { elem, a + nm::field::EditorState::move_slot_flags };
    }
    nm::HybridNativeBitCastCell<u8, s8> move_rating_0_u() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_0_u, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_0_u };
    }
    nm::HybridNativeBitCastCell<u8, s8> move_rating_5_u() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::move_rating_5_u, 0x43Cu, nm::state::tier2().editor_state.move_ratings_arr);
        return { elem, a + nm::field::EditorState::move_rating_5_u };
    }
    nm::HybridNativeCell<nm::field::EditorState::page_return_128_t> page_return_128() const noexcept {
        return { rec_ ? &rec_->pages[13].back_page : nullptr, a + nm::field::EditorState::page_return_128 };
    }
    nm::HybridNativeCell<nm::field::EditorState::page_return_13c_t> page_return_13c() const noexcept {
        return { rec_ ? &rec_->pages[14].back_page : nullptr, a + nm::field::EditorState::page_return_13c };
    }
    nm::HybridNativeCell<nm::field::EditorState::page_return_150_t> page_return_150() const noexcept {
        return { rec_ ? &rec_->pages[15].back_page : nullptr, a + nm::field::EditorState::page_return_150 };
    }
    nm::HybridNativeCell<nm::field::EditorState::page_return_1dc_t> page_return_1dc() const noexcept {
        return { rec_ ? &rec_->pages[22].back_page : nullptr, a + nm::field::EditorState::page_return_1dc };
    }
    nm::HybridNativeBitCastCell<s8, u8> profile_height_s() const noexcept {
        return { rec_ ? &rec_->profile_height : nullptr, a + nm::field::EditorState::profile_height_s };
    }
    nm::HybridNativeBitCastCell<s8, u8> profile_music_flag_s() const noexcept {
        return { rec_ ? &rec_->profile_music_flag : nullptr, a + nm::field::EditorState::profile_music_flag_s };
    }
    nm::HybridNativeBitCastCell<s8, u8> profile_video_flag_s() const noexcept {
        return { rec_ ? &rec_->profile_video_flag : nullptr, a + nm::field::EditorState::profile_video_flag_s };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_slot_c5c_t> ability_slot_c5c() const noexcept {
        return { rec_ ? &rec_->ability_slot_c5c : nullptr, a + nm::field::EditorState::ability_slot_c5c };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_slot_c78_t> ability_slot_c78() const noexcept {
        return { rec_ ? &rec_->ability_slot_c78 : nullptr, a + nm::field::EditorState::ability_slot_c78 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ability_slot_ca8_t> ability_slot_ca8() const noexcept {
        return { rec_ ? &rec_->ability_slot_ca8 : nullptr, a + nm::field::EditorState::ability_slot_ca8 };
    }
    nm::HybridNativeCell<nm::field::EditorState::ally_slot_468_t> ally_slot_468() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::ally_slot_468, 0x468u, nm::state::tier2().editor_state.ally_slots_arr);
        return { elem, a + nm::field::EditorState::ally_slot_468 };
    }
    nm::HybridNativeCell<nm::field::EditorState::word_74_t> word_74() const noexcept {
        return { rec_ ? &rec_->pages[4].back_page : nullptr, a + nm::field::EditorState::word_74 };
    }
    nm::HybridNativeBitCastCell<s8, u8> ally_slot_468_s() const noexcept {
        auto* elem = nm::state::editor_array_elem(a, nm::field::EditorState::ally_slot_468_s, 0x468u, nm::state::tier2().editor_state.ally_slots_arr);
        return { elem, a + nm::field::EditorState::ally_slot_468_s };
    }
};

// EffectDefinitionView -- Static definition of a visual effect (kind, group, flags).
struct EffectDefinitionView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr EffectDefinitionView from(u32 addr) { return EffectDefinitionView(addr); }
    static inline EffectDefinitionView from(P<void> p) { return EffectDefinitionView(p.a); }
    template <class T> static inline EffectDefinitionView from(P<T> p) { return EffectDefinitionView(p.a); }
    Ref<nm::field::EffectDefinition::kind_t> kind() const { return at<nm::field::EffectDefinition::kind_t>(nm::field::EffectDefinition::kind); }
    Ref<nm::field::EffectDefinition::group_t> group() const { return at<nm::field::EffectDefinition::group_t>(nm::field::EffectDefinition::group); }
    Ref<nm::field::EffectDefinition::flags_t> flags() const { return at<nm::field::EffectDefinition::flags_t>(nm::field::EffectDefinition::flags); }
    Ref<nm::field::EffectDefinition::byte_3_t> byte_3() const { return at<nm::field::EffectDefinition::byte_3_t>(nm::field::EffectDefinition::byte_3); }
};

// EffectParticleView -- Live effect particle: an embedded bone followed by inline display-list commands (sync, colour, matrix, call).
// Simulation tail (+0x160..+0x177) backed by Pure Native Tier2State::effect_particles[32] (ovl_b BSS)
// with ActiveOverlay::OvlB exclusivity and RDRAM fallback; embedded Bone & inline DLs remain in RDRAM.
struct EffectParticleView : ViewBase {
    NM_CACHED_VIEW_CTORS(EffectParticleView, nm::native_data::EffectParticle, nm::state::effect_particle_at(a))
    Ref<nm::field::EffectParticle::bone_parent_t> bone_parent() const { return at<nm::field::EffectParticle::bone_parent_t>(nm::field::EffectParticle::bone_parent); }
    Ref<nm::field::EffectParticle::bone_next_t> bone_next() const { return at<nm::field::EffectParticle::bone_next_t>(nm::field::EffectParticle::bone_next); }
    Ref<nm::field::EffectParticle::bone_vertices_t> bone_vertices() const { return at<nm::field::EffectParticle::bone_vertices_t>(nm::field::EffectParticle::bone_vertices); }
    Ref<nm::field::EffectParticle::bone_display_list_t> bone_display_list() const { return at<nm::field::EffectParticle::bone_display_list_t>(nm::field::EffectParticle::bone_display_list); }
    Ref<nm::field::EffectParticle::bone_draw_object_t> bone_draw_object() const { return at<nm::field::EffectParticle::bone_draw_object_t>(nm::field::EffectParticle::bone_draw_object); }
    Ref<nm::field::EffectParticle::bone_hidden_t> bone_hidden() const { return at<nm::field::EffectParticle::bone_hidden_t>(nm::field::EffectParticle::bone_hidden); }
    Ref<nm::field::EffectParticle::list_a_sync_t> list_a_sync() const { return at<nm::field::EffectParticle::list_a_sync_t>(nm::field::EffectParticle::list_a_sync); }
    Ref<nm::field::EffectParticle::list_a_sync_w1_t> list_a_sync_w1() const { return at<nm::field::EffectParticle::list_a_sync_w1_t>(nm::field::EffectParticle::list_a_sync_w1); }
    Ref<nm::field::EffectParticle::list_a_colour_command_t> list_a_colour_command() const { return at<nm::field::EffectParticle::list_a_colour_command_t>(nm::field::EffectParticle::list_a_colour_command); }
    Ref<nm::field::EffectParticle::list_a_colour_t> list_a_colour() const { return at<nm::field::EffectParticle::list_a_colour_t>(nm::field::EffectParticle::list_a_colour); }
    Ref<nm::field::EffectParticle::list_a_matrix_command_t> list_a_matrix_command() const { return at<nm::field::EffectParticle::list_a_matrix_command_t>(nm::field::EffectParticle::list_a_matrix_command); }
    Ref<nm::field::EffectParticle::list_a_matrix_t> list_a_matrix() const { return at<nm::field::EffectParticle::list_a_matrix_t>(nm::field::EffectParticle::list_a_matrix); }
    Ref<nm::field::EffectParticle::list_a_call_t> list_a_call() const { return at<nm::field::EffectParticle::list_a_call_t>(nm::field::EffectParticle::list_a_call); }
    Ref<nm::field::EffectParticle::list_a_call_list_t> list_a_call_list() const { return at<nm::field::EffectParticle::list_a_call_list_t>(nm::field::EffectParticle::list_a_call_list); }
    Ref<nm::field::EffectParticle::list_a_end_t> list_a_end() const { return at<nm::field::EffectParticle::list_a_end_t>(nm::field::EffectParticle::list_a_end); }
    Ref<nm::field::EffectParticle::list_a_end_w1_t> list_a_end_w1() const { return at<nm::field::EffectParticle::list_a_end_w1_t>(nm::field::EffectParticle::list_a_end_w1); }
    Ref<nm::field::EffectParticle::list_b_sync_t> list_b_sync() const { return at<nm::field::EffectParticle::list_b_sync_t>(nm::field::EffectParticle::list_b_sync); }
    Ref<nm::field::EffectParticle::list_b_sync_w1_t> list_b_sync_w1() const { return at<nm::field::EffectParticle::list_b_sync_w1_t>(nm::field::EffectParticle::list_b_sync_w1); }
    Ref<nm::field::EffectParticle::list_b_colour_command_t> list_b_colour_command() const { return at<nm::field::EffectParticle::list_b_colour_command_t>(nm::field::EffectParticle::list_b_colour_command); }
    Ref<nm::field::EffectParticle::list_b_colour_t> list_b_colour() const { return at<nm::field::EffectParticle::list_b_colour_t>(nm::field::EffectParticle::list_b_colour); }
    Ref<nm::field::EffectParticle::list_b_matrix_command_t> list_b_matrix_command() const { return at<nm::field::EffectParticle::list_b_matrix_command_t>(nm::field::EffectParticle::list_b_matrix_command); }
    Ref<nm::field::EffectParticle::list_b_matrix_t> list_b_matrix() const { return at<nm::field::EffectParticle::list_b_matrix_t>(nm::field::EffectParticle::list_b_matrix); }
    Ref<nm::field::EffectParticle::list_b_call_t> list_b_call() const { return at<nm::field::EffectParticle::list_b_call_t>(nm::field::EffectParticle::list_b_call); }
    Ref<nm::field::EffectParticle::list_b_call_list_t> list_b_call_list() const { return at<nm::field::EffectParticle::list_b_call_list_t>(nm::field::EffectParticle::list_b_call_list); }
    Ref<nm::field::EffectParticle::list_b_end_t> list_b_end() const { return at<nm::field::EffectParticle::list_b_end_t>(nm::field::EffectParticle::list_b_end); }
    Ref<nm::field::EffectParticle::list_b_end_w1_t> list_b_end_w1() const { return at<nm::field::EffectParticle::list_b_end_w1_t>(nm::field::EffectParticle::list_b_end_w1); }
    nm::HybridNativeCell<nm::field::EffectParticle::age_t> age() const noexcept {
        return { rec_ ? &rec_->age : nullptr, a + nm::field::EffectParticle::age };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::speed_t> speed() const noexcept {
        return { rec_ ? &rec_->speed : nullptr, a + nm::field::EffectParticle::speed };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::life_t> life() const noexcept {
        return { rec_ ? &rec_->life : nullptr, a + nm::field::EffectParticle::life };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::rate_t> rate() const noexcept {
        return { rec_ ? &rec_->rate : nullptr, a + nm::field::EffectParticle::rate };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::word_168_t> word_168() const noexcept {
        return { rec_ ? &rec_->word_168 : nullptr, a + nm::field::EffectParticle::word_168 };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::fade_t> fade() const noexcept {
        return { rec_ ? &rec_->fade : nullptr, a + nm::field::EffectParticle::fade };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::x_t> x() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::EffectParticle::x };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::z_t> z() const noexcept {
        return { rec_ ? &rec_->z : nullptr, a + nm::field::EffectParticle::z };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::y_x6_t> y_x6() const noexcept {
        return { rec_ ? &rec_->y_x6 : nullptr, a + nm::field::EffectParticle::y_x6 };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::kind_t> kind() const noexcept {
        return { rec_ ? &rec_->kind : nullptr, a + nm::field::EffectParticle::kind };
    }
    nm::HybridNativeCell<nm::field::EffectParticle::fade_level_t> fade_level() const noexcept {
        return { rec_ ? &rec_->fade_level : nullptr, a + nm::field::EffectParticle::fade_level };
    }
};

// EffectRecordView -- Active visual effect instance: definition, sprite, embedded bone, burst position and timer.
// Header (+0x00..+0x07) and tail (+0xE4..+0xF3) backed by Pure Native Tier2State::effect_records[32]
// (ovl_b BSS) with ActiveOverlay::OvlB exclusivity; bone_hidden (+0x20) is HybridMirrored for native
// SceneFrame visibility checks; remainder of embedded Bone stays in RDRAM.
struct EffectRecordView : ViewBase {
    NM_CACHED_VIEW_CTORS(EffectRecordView, nm::native_data::EffectRecord, nm::state::effect_record_at(a))
    nm::HybridNativeGuestPtrCell definition() const noexcept {
        return { rec_ ? &rec_->definition.addr : nullptr, a + nm::field::EffectRecord::definition };
    }
    nm::HybridNativeGuestPtrCell sprite() const noexcept {
        return { rec_ ? &rec_->sprite.addr : nullptr, a + nm::field::EffectRecord::sprite };
    }
    Ref<nm::field::EffectRecord::bone_parent_t> bone_parent() const { return at<nm::field::EffectRecord::bone_parent_t>(nm::field::EffectRecord::bone_parent); }
    Ref<nm::field::EffectRecord::bone_next_t> bone_next() const { return at<nm::field::EffectRecord::bone_next_t>(nm::field::EffectRecord::bone_next); }
    Ref<nm::field::EffectRecord::bone_vertices_t> bone_vertices() const { return at<nm::field::EffectRecord::bone_vertices_t>(nm::field::EffectRecord::bone_vertices); }
    Ref<nm::field::EffectRecord::bone_display_list_t> bone_display_list() const { return at<nm::field::EffectRecord::bone_display_list_t>(nm::field::EffectRecord::bone_display_list); }
    Ref<nm::field::EffectRecord::bone_draw_object_t> bone_draw_object() const { return at<nm::field::EffectRecord::bone_draw_object_t>(nm::field::EffectRecord::bone_draw_object); }
    nm::HybridBitCastMirrorCell<nm::field::EffectRecord::bone_hidden_t, u8, true> bone_hidden() const noexcept {
        return { rec_ ? &rec_->bone_hidden : nullptr, a + nm::field::EffectRecord::bone_hidden };
    }
    Ref<nm::field::EffectRecord::bone_byte_1a_t> bone_byte_1a() const { return at<nm::field::EffectRecord::bone_byte_1a_t>(nm::field::EffectRecord::bone_byte_1a); }
    Ref<nm::field::EffectRecord::bone_vertex_count_t> bone_vertex_count() const { return at<nm::field::EffectRecord::bone_vertex_count_t>(nm::field::EffectRecord::bone_vertex_count); }
    nm::HybridNativeCell<nm::field::EffectRecord::burst_x_t> burst_x() const noexcept {
        return { rec_ ? &rec_->burst_x : nullptr, a + nm::field::EffectRecord::burst_x };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::burst_e6_t> burst_e6() const noexcept {
        return { rec_ ? &rec_->burst_e6 : nullptr, a + nm::field::EffectRecord::burst_e6 };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::burst_y_t> burst_y() const noexcept {
        return { rec_ ? &rec_->burst_y : nullptr, a + nm::field::EffectRecord::burst_y };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::timer_t> timer() const noexcept {
        return { rec_ ? &rec_->timer : nullptr, a + nm::field::EffectRecord::timer };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::hidden_flag_t> hidden_flag() const noexcept {
        return { rec_ ? &rec_->hidden_flag : nullptr, a + nm::field::EffectRecord::hidden_flag };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::colour_index_t> colour_index() const noexcept {
        return { rec_ ? &rec_->colour_index : nullptr, a + nm::field::EffectRecord::colour_index };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::colour_r_t> colour_r() const noexcept {
        return { rec_ ? &rec_->colour_r : nullptr, a + nm::field::EffectRecord::colour_r };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::colour_g_t> colour_g() const noexcept {
        return { rec_ ? &rec_->colour_g : nullptr, a + nm::field::EffectRecord::colour_g };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::colour_b_t> colour_b() const noexcept {
        return { rec_ ? &rec_->colour_b : nullptr, a + nm::field::EffectRecord::colour_b };
    }
    nm::HybridNativeCell<nm::field::EffectRecord::colour_a_t> colour_a() const noexcept {
        return { rec_ ? &rec_->colour_a : nullptr, a + nm::field::EffectRecord::colour_a };
    }
    nm::HybridMirrorCell<nm::field::EffectRecord::bone_hidden_u_t, true> bone_hidden_u() const noexcept {
        return { rec_ ? &rec_->bone_hidden : nullptr, a + nm::field::EffectRecord::bone_hidden_u };
    }
};

// FreeBlockView -- Game heap free-list block header (next block, size in units, tag).
struct FreeBlockView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr FreeBlockView from(u32 addr) { return FreeBlockView(addr); }
    static inline FreeBlockView from(P<void> p) { return FreeBlockView(p.a); }
    template <class T> static inline FreeBlockView from(P<T> p) { return FreeBlockView(p.a); }
    Ref<nm::field::FreeBlock::next_t> next() const { return at<nm::field::FreeBlock::next_t>(nm::field::FreeBlock::next); }
    Ref<nm::field::FreeBlock::units_t> units() const { return at<nm::field::FreeBlock::units_t>(nm::field::FreeBlock::units); }
    Ref<nm::field::FreeBlock::tag_t> tag() const { return at<nm::field::FreeBlock::tag_t>(nm::field::FreeBlock::tag); }
};

// GfxView -- One display-list command (two 32-bit words).
// Array element: stride 0x8 bytes (8); operator[] steps to the n-th record.
struct GfxView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x8u;
    template <class I> constexpr GfxView operator[](I idx) const { return GfxView(a + static_cast<u32>(idx) * kStride); }
    static constexpr GfxView from(u32 addr) { return GfxView(addr); }
    static inline GfxView from(P<void> p) { return GfxView(p.a); }
    template <class T> static inline GfxView from(P<T> p) { return GfxView(p.a); }
    Ref<nm::field::Gfx::w0_t> w0() const { return at<nm::field::Gfx::w0_t>(nm::field::Gfx::w0); }
    Ref<nm::field::Gfx::w1_t> w1() const { return at<nm::field::Gfx::w1_t>(nm::field::Gfx::w1); }
    Ref<nm::field::Gfx::w0_u_t> w0_u() const { return at<nm::field::Gfx::w0_u_t>(nm::field::Gfx::w0_u); }
    Ref<nm::field::Gfx::w1_u_t> w1_u() const { return at<nm::field::Gfx::w1_u_t>(nm::field::Gfx::w1_u); }
};

// GfxCursorView -- Display-list write cursor: pointer to the next free command.
struct GfxCursorView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr GfxCursorView from(u32 addr) { return GfxCursorView(addr); }
    static inline GfxCursorView from(P<void> p) { return GfxCursorView(p.a); }
    template <class T> static inline GfxCursorView from(P<T> p) { return GfxCursorView(p.a); }
    Ref<nm::field::GfxCursor::next_t> next() const { return at<nm::field::GfxCursor::next_t>(nm::field::GfxCursor::next); }
};

// HudSpriteView -- HUD sprite record: position, anchor, scale and RGBA tint.
// Array element: stride 0x18 bytes (24); operator[] steps to the n-th record.
struct HudSpriteView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x18u;
    template <class I> constexpr HudSpriteView operator[](I idx) const { return HudSpriteView(a + static_cast<u32>(idx) * kStride); }
    static constexpr HudSpriteView from(u32 addr) { return HudSpriteView(addr); }
    static inline HudSpriteView from(P<void> p) { return HudSpriteView(p.a); }
    template <class T> static inline HudSpriteView from(P<T> p) { return HudSpriteView(p.a); }
    Ref<nm::field::HudSprite::x_t> x() const { return at<nm::field::HudSprite::x_t>(nm::field::HudSprite::x); }
    Ref<nm::field::HudSprite::y_t> y() const { return at<nm::field::HudSprite::y_t>(nm::field::HudSprite::y); }
    Ref<nm::field::HudSprite::anchor_x_t> anchor_x() const { return at<nm::field::HudSprite::anchor_x_t>(nm::field::HudSprite::anchor_x); }
    Ref<nm::field::HudSprite::anchor_y_t> anchor_y() const { return at<nm::field::HudSprite::anchor_y_t>(nm::field::HudSprite::anchor_y); }
    Ref<nm::field::HudSprite::scale_x_t> scale_x() const { return at<nm::field::HudSprite::scale_x_t>(nm::field::HudSprite::scale_x); }
    Ref<nm::field::HudSprite::scale_y_t> scale_y() const { return at<nm::field::HudSprite::scale_y_t>(nm::field::HudSprite::scale_y); }
    Ref<nm::field::HudSprite::red_t> red() const { return at<nm::field::HudSprite::red_t>(nm::field::HudSprite::red); }
    Ref<nm::field::HudSprite::green_t> green() const { return at<nm::field::HudSprite::green_t>(nm::field::HudSprite::green); }
    Ref<nm::field::HudSprite::blue_t> blue() const { return at<nm::field::HudSprite::blue_t>(nm::field::HudSprite::blue); }
    Ref<nm::field::HudSprite::alpha_t> alpha() const { return at<nm::field::HudSprite::alpha_t>(nm::field::HudSprite::alpha); }
};

// IntroEntryView -- One entry of the intro sequence (scene, step, flags, camera page, set, men).
struct IntroEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroEntryView from(u32 addr) { return IntroEntryView(addr); }
    static inline IntroEntryView from(P<void> p) { return IntroEntryView(p.a); }
    template <class T> static inline IntroEntryView from(P<T> p) { return IntroEntryView(p.a); }
    Ref<nm::field::IntroEntry::scene_t> scene() const { return at<nm::field::IntroEntry::scene_t>(nm::field::IntroEntry::scene); }
    Ref<nm::field::IntroEntry::step_t> step() const { return at<nm::field::IntroEntry::step_t>(nm::field::IntroEntry::step); }
    Ref<nm::field::IntroEntry::flags_t> flags() const { return at<nm::field::IntroEntry::flags_t>(nm::field::IntroEntry::flags); }
    Ref<nm::field::IntroEntry::camera_page_t> camera_page() const { return at<nm::field::IntroEntry::camera_page_t>(nm::field::IntroEntry::camera_page); }
    Ref<nm::field::IntroEntry::set_t> set() const { return at<nm::field::IntroEntry::set_t>(nm::field::IntroEntry::set); }
    Ref<nm::field::IntroEntry::men_t> men() const { return at<nm::field::IntroEntry::men_t>(nm::field::IntroEntry::men); }
};

// IntroLayerView -- Intro picture layer: embedded bone, picture, position, scale and frame animation.
// Simulation tail (+0xDC..+0xEF) backed by Pure Native Tier2State::intro_layers[4] (ovl_b BSS)
// with ActiveOverlay::OvlB exclusivity and RDRAM fallback; embedded Bone (+0x00..+0xDB) stays in RDRAM.
struct IntroLayerView : ViewBase {
    NM_CACHED_VIEW_CTORS(IntroLayerView, nm::native_data::IntroLayer, nm::state::intro_layer_at(a))
    Ref<nm::field::IntroLayer::bone_parent_t> bone_parent() const { return at<nm::field::IntroLayer::bone_parent_t>(nm::field::IntroLayer::bone_parent); }
    Ref<nm::field::IntroLayer::bone_next_t> bone_next() const { return at<nm::field::IntroLayer::bone_next_t>(nm::field::IntroLayer::bone_next); }
    Ref<nm::field::IntroLayer::bone_vertices_t> bone_vertices() const { return at<nm::field::IntroLayer::bone_vertices_t>(nm::field::IntroLayer::bone_vertices); }
    Ref<nm::field::IntroLayer::bone_display_list_t> bone_display_list() const { return at<nm::field::IntroLayer::bone_display_list_t>(nm::field::IntroLayer::bone_display_list); }
    Ref<nm::field::IntroLayer::bone_draw_object_t> bone_draw_object() const { return at<nm::field::IntroLayer::bone_draw_object_t>(nm::field::IntroLayer::bone_draw_object); }
    Ref<nm::field::IntroLayer::bone_hidden_t> bone_hidden() const { return at<nm::field::IntroLayer::bone_hidden_t>(nm::field::IntroLayer::bone_hidden); }
    nm::HybridNativeGuestPtrCell picture() const noexcept {
        return { rec_ ? &rec_->picture.addr : nullptr, a + nm::field::IntroLayer::picture };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::x_t> x() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::IntroLayer::x };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::y_t> y() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::IntroLayer::y };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::scale_t> scale() const noexcept {
        return { rec_ ? &rec_->scale : nullptr, a + nm::field::IntroLayer::scale };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::frame_t> frame() const noexcept {
        return { rec_ ? &rec_->frame : nullptr, a + nm::field::IntroLayer::frame };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::shown_t> shown() const noexcept {
        return { rec_ ? &rec_->shown : nullptr, a + nm::field::IntroLayer::shown };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::frame_count_t> frame_count() const noexcept {
        return { rec_ ? &rec_->frame_count : nullptr, a + nm::field::IntroLayer::frame_count };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::y_pos_t> y_pos() const noexcept {
        return { rec_ ? &rec_->y_pos : nullptr, a + nm::field::IntroLayer::y_pos };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::loop_frame_t> loop_frame() const noexcept {
        return { rec_ ? &rec_->loop_frame : nullptr, a + nm::field::IntroLayer::loop_frame };
    }
    nm::HybridNativeCell<nm::field::IntroLayer::angle_t> angle() const noexcept {
        return { rec_ ? &rec_->angle : nullptr, a + nm::field::IntroLayer::angle };
    }
};

// IntroManView -- Wrestler staged in the intro: step list, position, facing, current step and frame.
struct IntroManView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroManView from(u32 addr) { return IntroManView(addr); }
    static inline IntroManView from(P<void> p) { return IntroManView(p.a); }
    template <class T> static inline IntroManView from(P<T> p) { return IntroManView(p.a); }
    Ref<nm::field::IntroMan::steps_t> steps() const { return at<nm::field::IntroMan::steps_t>(nm::field::IntroMan::steps); }
    Ref<nm::field::IntroMan::x_t> x() const { return at<nm::field::IntroMan::x_t>(nm::field::IntroMan::x); }
    Ref<nm::field::IntroMan::y_t> y() const { return at<nm::field::IntroMan::y_t>(nm::field::IntroMan::y); }
    Ref<nm::field::IntroMan::z_t> z() const { return at<nm::field::IntroMan::z_t>(nm::field::IntroMan::z); }
    Ref<nm::field::IntroMan::facing_t> facing() const { return at<nm::field::IntroMan::facing_t>(nm::field::IntroMan::facing); }
    Ref<nm::field::IntroMan::step_t> step() const { return at<nm::field::IntroMan::step_t>(nm::field::IntroMan::step); }
    Ref<nm::field::IntroMan::frame_t> frame() const { return at<nm::field::IntroMan::frame_t>(nm::field::IntroMan::frame); }
};

// IntroManStepView -- One scripted movement step for an intro wrestler (duration, start and end placement, flags).
struct IntroManStepView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroManStepView from(u32 addr) { return IntroManStepView(addr); }
    static inline IntroManStepView from(P<void> p) { return IntroManStepView(p.a); }
    template <class T> static inline IntroManStepView from(P<T> p) { return IntroManStepView(p.a); }
    Ref<nm::field::IntroManStep::word_2_t> word_2() const { return at<nm::field::IntroManStep::word_2_t>(nm::field::IntroManStep::word_2); }
    Ref<nm::field::IntroManStep::word_4_t> word_4() const { return at<nm::field::IntroManStep::word_4_t>(nm::field::IntroManStep::word_4); }
    Ref<nm::field::IntroManStep::duration_t> duration() const { return at<nm::field::IntroManStep::duration_t>(nm::field::IntroManStep::duration); }
    Ref<nm::field::IntroManStep::x_t> x() const { return at<nm::field::IntroManStep::x_t>(nm::field::IntroManStep::x); }
    Ref<nm::field::IntroManStep::y_t> y() const { return at<nm::field::IntroManStep::y_t>(nm::field::IntroManStep::y); }
    Ref<nm::field::IntroManStep::z_t> z() const { return at<nm::field::IntroManStep::z_t>(nm::field::IntroManStep::z); }
    Ref<nm::field::IntroManStep::facing_t> facing() const { return at<nm::field::IntroManStep::facing_t>(nm::field::IntroManStep::facing); }
    Ref<nm::field::IntroManStep::flags_t> flags() const { return at<nm::field::IntroManStep::flags_t>(nm::field::IntroManStep::flags); }
    Ref<nm::field::IntroManStep::end_x_t> end_x() const { return at<nm::field::IntroManStep::end_x_t>(nm::field::IntroManStep::end_x); }
    Ref<nm::field::IntroManStep::end_y_t> end_y() const { return at<nm::field::IntroManStep::end_y_t>(nm::field::IntroManStep::end_y); }
    Ref<nm::field::IntroManStep::end_z_t> end_z() const { return at<nm::field::IntroManStep::end_z_t>(nm::field::IntroManStep::end_z); }
    Ref<nm::field::IntroManStep::end_facing_t> end_facing() const { return at<nm::field::IntroManStep::end_facing_t>(nm::field::IntroManStep::end_facing); }
};

// IntroPictureView -- Intro picture descriptor (file, size, flags, position).
struct IntroPictureView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroPictureView from(u32 addr) { return IntroPictureView(addr); }
    static inline IntroPictureView from(P<void> p) { return IntroPictureView(p.a); }
    template <class T> static inline IntroPictureView from(P<T> p) { return IntroPictureView(p.a); }
    Ref<nm::field::IntroPicture::file_t> file() const { return at<nm::field::IntroPicture::file_t>(nm::field::IntroPicture::file); }
    Ref<nm::field::IntroPicture::width_t> width() const { return at<nm::field::IntroPicture::width_t>(nm::field::IntroPicture::width); }
    Ref<nm::field::IntroPicture::height_t> height() const { return at<nm::field::IntroPicture::height_t>(nm::field::IntroPicture::height); }
    Ref<nm::field::IntroPicture::flags_t> flags() const { return at<nm::field::IntroPicture::flags_t>(nm::field::IntroPicture::flags); }
    Ref<nm::field::IntroPicture::x_t> x() const { return at<nm::field::IntroPicture::x_t>(nm::field::IntroPicture::x); }
    Ref<nm::field::IntroPicture::y_t> y() const { return at<nm::field::IntroPicture::y_t>(nm::field::IntroPicture::y); }
};

// LooksView -- Built wrestler looks record (body, skin, attire, head, face, hair and more) used to assemble a model.
// Produced from packed appearance data; consumed by the model builder.
struct LooksView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr LooksView from(u32 addr) { return LooksView(addr); }
    static inline LooksView from(P<void> p) { return LooksView(p.a); }
    template <class T> static inline LooksView from(P<T> p) { return LooksView(p.a); }
    Ref<nm::field::Looks::body_type_t> body_type() const { return at<nm::field::Looks::body_type_t>(nm::field::Looks::body_type); }
    Ref<nm::field::Looks::skin_t> skin() const { return at<nm::field::Looks::skin_t>(nm::field::Looks::skin); }
    Ref<nm::field::Looks::ring_attire_t> ring_attire() const { return at<nm::field::Looks::ring_attire_t>(nm::field::Looks::ring_attire); }
    Ref<nm::field::Looks::ring_attire_colour_1_t> ring_attire_colour_1() const { return at<nm::field::Looks::ring_attire_colour_1_t>(nm::field::Looks::ring_attire_colour_1); }
    Ref<nm::field::Looks::ring_attire_colour_2_t> ring_attire_colour_2() const { return at<nm::field::Looks::ring_attire_colour_2_t>(nm::field::Looks::ring_attire_colour_2); }
    Ref<nm::field::Looks::upper_body_t> upper_body() const { return at<nm::field::Looks::upper_body_t>(nm::field::Looks::upper_body); }
    Ref<nm::field::Looks::upper_body_colour_1_t> upper_body_colour_1() const { return at<nm::field::Looks::upper_body_colour_1_t>(nm::field::Looks::upper_body_colour_1); }
    Ref<nm::field::Looks::upper_body_colour_2_t> upper_body_colour_2() const { return at<nm::field::Looks::upper_body_colour_2_t>(nm::field::Looks::upper_body_colour_2); }
    Ref<nm::field::Looks::entrance_attire_t> entrance_attire() const { return at<nm::field::Looks::entrance_attire_t>(nm::field::Looks::entrance_attire); }
    Ref<nm::field::Looks::entrance_attire_colour_1_t> entrance_attire_colour_1() const { return at<nm::field::Looks::entrance_attire_colour_1_t>(nm::field::Looks::entrance_attire_colour_1); }
    Ref<nm::field::Looks::entrance_attire_colour_2_t> entrance_attire_colour_2() const { return at<nm::field::Looks::entrance_attire_colour_2_t>(nm::field::Looks::entrance_attire_colour_2); }
    Ref<nm::field::Looks::head_t> head() const { return at<nm::field::Looks::head_t>(nm::field::Looks::head); }
    Ref<nm::field::Looks::face_t> face() const { return at<nm::field::Looks::face_t>(nm::field::Looks::face); }
    Ref<nm::field::Looks::hair_t> hair() const { return at<nm::field::Looks::hair_t>(nm::field::Looks::hair); }
    Ref<nm::field::Looks::hair_colour_t> hair_colour() const { return at<nm::field::Looks::hair_colour_t>(nm::field::Looks::hair_colour); }
    Ref<nm::field::Looks::front_hair_t> front_hair() const { return at<nm::field::Looks::front_hair_t>(nm::field::Looks::front_hair); }
    Ref<nm::field::Looks::front_hair_colour_t> front_hair_colour() const { return at<nm::field::Looks::front_hair_colour_t>(nm::field::Looks::front_hair_colour); }
    Ref<nm::field::Looks::facial_hair_t> facial_hair() const { return at<nm::field::Looks::facial_hair_t>(nm::field::Looks::facial_hair); }
    Ref<nm::field::Looks::mask_t> mask() const { return at<nm::field::Looks::mask_t>(nm::field::Looks::mask); }
    Ref<nm::field::Looks::gloves_t> gloves() const { return at<nm::field::Looks::gloves_t>(nm::field::Looks::gloves); }
    Ref<nm::field::Looks::gloves_colour_t> gloves_colour() const { return at<nm::field::Looks::gloves_colour_t>(nm::field::Looks::gloves_colour); }
    Ref<nm::field::Looks::left_elbow_t> left_elbow() const { return at<nm::field::Looks::left_elbow_t>(nm::field::Looks::left_elbow); }
    Ref<nm::field::Looks::left_elbow_colour_t> left_elbow_colour() const { return at<nm::field::Looks::left_elbow_colour_t>(nm::field::Looks::left_elbow_colour); }
    Ref<nm::field::Looks::right_elbow_t> right_elbow() const { return at<nm::field::Looks::right_elbow_t>(nm::field::Looks::right_elbow); }
    Ref<nm::field::Looks::right_elbow_colour_t> right_elbow_colour() const { return at<nm::field::Looks::right_elbow_colour_t>(nm::field::Looks::right_elbow_colour); }
    Ref<nm::field::Looks::wrist_t> wrist() const { return at<nm::field::Looks::wrist_t>(nm::field::Looks::wrist); }
    Ref<nm::field::Looks::wrist_colour_t> wrist_colour() const { return at<nm::field::Looks::wrist_colour_t>(nm::field::Looks::wrist_colour); }
    Ref<nm::field::Looks::left_knee_t> left_knee() const { return at<nm::field::Looks::left_knee_t>(nm::field::Looks::left_knee); }
    Ref<nm::field::Looks::left_knee_colour_t> left_knee_colour() const { return at<nm::field::Looks::left_knee_colour_t>(nm::field::Looks::left_knee_colour); }
    Ref<nm::field::Looks::right_knee_t> right_knee() const { return at<nm::field::Looks::right_knee_t>(nm::field::Looks::right_knee); }
    Ref<nm::field::Looks::right_knee_colour_t> right_knee_colour() const { return at<nm::field::Looks::right_knee_colour_t>(nm::field::Looks::right_knee_colour); }
    Ref<nm::field::Looks::boots_t> boots() const { return at<nm::field::Looks::boots_t>(nm::field::Looks::boots); }
    Ref<nm::field::Looks::boots_colour_1_t> boots_colour_1() const { return at<nm::field::Looks::boots_colour_1_t>(nm::field::Looks::boots_colour_1); }
    Ref<nm::field::Looks::boots_colour_2_t> boots_colour_2() const { return at<nm::field::Looks::boots_colour_2_t>(nm::field::Looks::boots_colour_2); }
    Ref<nm::field::Looks::tattoo_t> tattoo() const { return at<nm::field::Looks::tattoo_t>(nm::field::Looks::tattoo); }
    Ref<nm::field::Looks::hat_t> hat() const { return at<nm::field::Looks::hat_t>(nm::field::Looks::hat); }
    Ref<nm::field::Looks::hat_colour_t> hat_colour() const { return at<nm::field::Looks::hat_colour_t>(nm::field::Looks::hat_colour); }
    Ref<nm::field::Looks::weapon_t> weapon() const { return at<nm::field::Looks::weapon_t>(nm::field::Looks::weapon); }
    Ref<nm::field::Looks::photo_t> photo() const { return at<nm::field::Looks::photo_t>(nm::field::Looks::photo); }
};

// MatchInfoView -- Per-wrestler match constants: walk row, move variant table, recovery rates, personality, weight class, ability and move bits.
// Pointed to from the wrestler record; set up when the match is built and mostly read-only afterwards.
struct MatchInfoView : ViewBase {
    NM_CACHED_VIEW_CTORS(MatchInfoView, nm::native_data::MatchInfo, nm::state::match_info_at(a))
    // MatchInfo records in unpacked_movesets (0x8051C360 + slot*0x40) run in Pure Native mode
    // (with RDRAM fallback for heap/stack staging copies).
    nm::HybridNativeCell<nm::field::MatchInfo::walk_row_t> walk_row() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x00] : nullptr, a + nm::field::MatchInfo::walk_row };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::move_variant_table_t> move_variant_table() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x01] : nullptr, a + nm::field::MatchInfo::move_variant_table };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::rest_recovery_t> rest_recovery() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x03] : nullptr, a + nm::field::MatchInfo::rest_recovery };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::rest_recovery_bleeding_t> rest_recovery_bleeding() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x04] : nullptr, a + nm::field::MatchInfo::rest_recovery_bleeding };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::personality_t> personality() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x05] : nullptr, a + nm::field::MatchInfo::personality };
    }
    nm::HybridNativeBitCastCell<nm::field::MatchInfo::weapon_plan_chance_t, u8> weapon_plan_chance() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x06] : nullptr, a + nm::field::MatchInfo::weapon_plan_chance };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::own_object_kind_t> own_object_kind() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x08] : nullptr, a + nm::field::MatchInfo::own_object_kind };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::favourite_object_kind_t> favourite_object_kind() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x09] : nullptr, a + nm::field::MatchInfo::favourite_object_kind };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::attack_by_part_t> attack_by_part() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x0A] : nullptr, a + nm::field::MatchInfo::attack_by_part };
    }
    nm::HybridNativeCell<u8> attack_by_part_at(s32 part) const noexcept {
        u8* ptr = (rec_ && part >= 0 && part <= 4) ? &rec_->bytes_00_1a[static_cast<std::size_t>(0x0A + part)] : nullptr;
        return { ptr, a + nm::field::MatchInfo::attack_by_part + static_cast<u32>(part) };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::defence_by_part_t> defence_by_part() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x0F] : nullptr, a + nm::field::MatchInfo::defence_by_part };
    }
    nm::HybridNativeCell<u8> defence_by_part_at(s32 part) const noexcept {
        u8* ptr = (rec_ && part >= 0 && part <= 5) ? &rec_->bytes_00_1a[static_cast<std::size_t>(0x0F + part)] : nullptr;
        return { ptr, a + nm::field::MatchInfo::defence_by_part + static_cast<u32>(part) };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::weight_class_t> weight_class() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x15] : nullptr, a + nm::field::MatchInfo::weight_class };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::ability_bits_t> ability_bits() const noexcept {
        return { rec_ ? &rec_->ability_bits : nullptr, a + nm::field::MatchInfo::ability_bits };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::move_bits_t> move_bits() const noexcept {
        return { rec_ ? &rec_->move_bits : nullptr, a + nm::field::MatchInfo::move_bits };
    }
    nm::HybridNativeCell<nm::field::MatchInfo::special_move_bits_t> special_move_bits() const noexcept {
        return { rec_ ? &rec_->special_move_bits : nullptr, a + nm::field::MatchInfo::special_move_bits };
    }
    nm::HybridNativeBitCastCell<nm::field::MatchInfo::move_variant_table_s_t, nm::field::MatchInfo::move_variant_table_t> move_variant_table_s() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x01] : nullptr, a + nm::field::MatchInfo::move_variant_table_s };
    }
    nm::HybridNativeBitCastCell<nm::field::MatchInfo::byte_7_t, u8> byte_7() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x07] : nullptr, a + nm::field::MatchInfo::byte_7 };
    }
    nm::HybridNativeBitCastCell<nm::field::MatchInfo::byte_18_t, u8> byte_18() const noexcept {
        return { rec_ ? &rec_->bytes_00_1a[0x18] : nullptr, a + nm::field::MatchInfo::byte_18 };
    }
};

// MatchObjectView -- In-match object such as a weapon, ladder or prop: holder, kind, climbers, flags, wobble and placement.
// Covers everything that can be picked up, climbed or thrown during a match.
// Backed by native Tier2State::match_objects[7] in HybridMirror mode (with RDRAM fallback
// for non-table addresses).
struct MatchObjectView : ViewBase {
    NM_CACHED_VIEW_CTORS(MatchObjectView, nm::native_data::MatchObject, nm::state::match_object_at(a))
    static constexpr u32 kStride = 0xB4u;
    template <class I> inline MatchObjectView operator[](I idx) const noexcept { return MatchObjectView(a + static_cast<u32>(idx) * kStride); }
    nm::HybridNativeCell<nm::field::MatchObject::holder_t> holder() const noexcept {
        return { rec_ ? &rec_->holder : nullptr, a + nm::field::MatchObject::holder };
    }
    nm::HybridNativeCell<nm::field::MatchObject::kind_t> kind() const noexcept {
        return { rec_ ? &rec_->kind : nullptr, a + nm::field::MatchObject::kind };
    }
    nm::HybridNativeBeLowHalfCell<nm::field::MatchObject::kind_low_t, nm::field::MatchObject::kind_t> kind_low() const noexcept {
        return { rec_ ? &rec_->kind : nullptr, a + nm::field::MatchObject::kind_low };
    }
    nm::HybridNativeCell<nm::field::MatchObject::held_by_t> held_by() const noexcept {
        return { rec_ ? &rec_->held_by : nullptr, a + nm::field::MatchObject::held_by };
    }
    nm::HybridNativeBeLowHalfCell<nm::field::MatchObject::held_by_low_t, nm::field::MatchObject::held_by_t> held_by_low() const noexcept {
        return { rec_ ? &rec_->held_by : nullptr, a + nm::field::MatchObject::held_by_low };
    }
    nm::HybridNativeCell<nm::field::MatchObject::last_holder_t> last_holder() const noexcept {
        return { rec_ ? &rec_->last_holder : nullptr, a + nm::field::MatchObject::last_holder };
    }
    nm::HybridNativeCell<nm::field::MatchObject::link_10_t> link_10() const noexcept {
        return { rec_ ? &rec_->link_10 : nullptr, a + nm::field::MatchObject::link_10 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::climber_side_0_t> climber_side_0() const noexcept {
        return { rec_ ? &rec_->climber_side_0 : nullptr, a + nm::field::MatchObject::climber_side_0 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::climber_side_1_t> climber_side_1() const noexcept {
        return { rec_ ? &rec_->climber_side_1 : nullptr, a + nm::field::MatchObject::climber_side_1 };
    }
    nm::HybridNativeCell<s32> climber_side(s32 side) const noexcept {
        s32* ptr = nullptr;
        if (rec_) {
            if (side == 0) ptr = &rec_->climber_side_0;
            else if (side == 1) ptr = &rec_->climber_side_1;
        }
        return { ptr, a + nm::field::MatchObject::climber_side_0 + static_cast<u32>(side) * 4u };
    }
    nm::HybridNativeCell<nm::field::MatchObject::tip_count_t> tip_count() const noexcept {
        return { rec_ ? &rec_->tip_count : nullptr, a + nm::field::MatchObject::tip_count };
    }
    nm::HybridNativeCell<nm::field::MatchObject::flags_t> flags() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::MatchObject::flags };
    }
    nm::HybridNativeCell<nm::field::MatchObject::wobble_time_t> wobble_time() const noexcept {
        return { rec_ ? &rec_->wobble_time : nullptr, a + nm::field::MatchObject::wobble_time };
    }
    nm::HybridNativeCell<nm::field::MatchObject::wobble_x_t> wobble_x() const noexcept {
        return { rec_ ? &rec_->wobble_x : nullptr, a + nm::field::MatchObject::wobble_x };
    }
    nm::HybridNativeCell<nm::field::MatchObject::wobble_y_t> wobble_y() const noexcept {
        return { rec_ ? &rec_->wobble_y : nullptr, a + nm::field::MatchObject::wobble_y };
    }
    nm::HybridNativeCell<nm::field::MatchObject::wobble_z_t> wobble_z() const noexcept {
        return { rec_ ? &rec_->wobble_z : nullptr, a + nm::field::MatchObject::wobble_z };
    }
    nm::HybridNativeCell<nm::field::MatchObject::kept_angle_34_t> kept_angle_34() const noexcept {
        return { rec_ ? &rec_->kept_angle_34 : nullptr, a + nm::field::MatchObject::kept_angle_34 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::kept_angle_38_t> kept_angle_38() const noexcept {
        return { rec_ ? &rec_->kept_angle_38 : nullptr, a + nm::field::MatchObject::kept_angle_38 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::kept_angle_3c_t> kept_angle_3c() const noexcept {
        return { rec_ ? &rec_->kept_angle_3c : nullptr, a + nm::field::MatchObject::kept_angle_3c };
    }
    nm::HybridNativeCell<nm::field::MatchObject::kept_angle_40_t> kept_angle_40() const noexcept {
        return { rec_ ? &rec_->kept_angle_40 : nullptr, a + nm::field::MatchObject::kept_angle_40 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::x_t> x() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::MatchObject::x };
    }
    nm::HybridNativeCell<nm::field::MatchObject::y_t> y() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::MatchObject::y };
    }
    nm::HybridNativeCell<nm::field::MatchObject::z_t> z() const noexcept {
        return { rec_ ? &rec_->z : nullptr, a + nm::field::MatchObject::z };
    }
    nm::HybridNativeCell<nm::field::MatchObject::angle_50_t> angle_50() const noexcept {
        return { rec_ ? &rec_->angle_50 : nullptr, a + nm::field::MatchObject::angle_50 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::angle_54_t> angle_54() const noexcept {
        return { rec_ ? &rec_->angle_54 : nullptr, a + nm::field::MatchObject::angle_54 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::angle_58_t> angle_58() const noexcept {
        return { rec_ ? &rec_->angle_58 : nullptr, a + nm::field::MatchObject::angle_58 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::angle_5c_t> angle_5c() const noexcept {
        return { rec_ ? &rec_->angle_5c : nullptr, a + nm::field::MatchObject::angle_5c };
    }
    nm::HybridNativeCell<nm::field::MatchObject::velocity_x_t> velocity_x() const noexcept {
        return { rec_ ? &rec_->velocity_x : nullptr, a + nm::field::MatchObject::velocity_x };
    }
    nm::HybridNativeCell<nm::field::MatchObject::velocity_y_t> velocity_y() const noexcept {
        return { rec_ ? &rec_->velocity_y : nullptr, a + nm::field::MatchObject::velocity_y };
    }
    nm::HybridNativeCell<nm::field::MatchObject::velocity_z_t> velocity_z() const noexcept {
        return { rec_ ? &rec_->velocity_z : nullptr, a + nm::field::MatchObject::velocity_z };
    }
    nm::HybridNativeCell<nm::field::MatchObject::spin_6c_t> spin_6c() const noexcept {
        return { rec_ ? &rec_->spin_6c : nullptr, a + nm::field::MatchObject::spin_6c };
    }
    nm::HybridNativeCell<nm::field::MatchObject::spin_70_t> spin_70() const noexcept {
        return { rec_ ? &rec_->spin_70 : nullptr, a + nm::field::MatchObject::spin_70 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::spin_74_t> spin_74() const noexcept {
        return { rec_ ? &rec_->spin_74 : nullptr, a + nm::field::MatchObject::spin_74 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::spin_t> spin() const noexcept {
        return { rec_ ? &rec_->spin : nullptr, a + nm::field::MatchObject::spin };
    }
    nm::HybridNativeCell<nm::field::MatchObject::gravity_t> gravity() const noexcept {
        return { rec_ ? &rec_->gravity : nullptr, a + nm::field::MatchObject::gravity };
    }
    nm::HybridNativeCell<nm::field::MatchObject::unknown_80_t> unknown_80() const noexcept {
        return { rec_ ? &rec_->unknown_80 : nullptr, a + nm::field::MatchObject::unknown_80 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::unknown_84_t> unknown_84() const noexcept {
        return { rec_ ? &rec_->unknown_84 : nullptr, a + nm::field::MatchObject::unknown_84 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::spin_step_88_t> spin_step_88() const noexcept {
        return { rec_ ? &rec_->spin_step_88 : nullptr, a + nm::field::MatchObject::spin_step_88 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::spin_step_8c_t> spin_step_8c() const noexcept {
        return { rec_ ? &rec_->spin_step_8c : nullptr, a + nm::field::MatchObject::spin_step_8c };
    }
    nm::HybridNativeCell<nm::field::MatchObject::spin_step_90_t> spin_step_90() const noexcept {
        return { rec_ ? &rec_->spin_step_90 : nullptr, a + nm::field::MatchObject::spin_step_90 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::spin_94_t> spin_94() const noexcept {
        return { rec_ ? &rec_->spin_94 : nullptr, a + nm::field::MatchObject::spin_94 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::effect_speed_98_t> effect_speed_98() const noexcept {
        return { rec_ ? &rec_->effect_speed_98 : nullptr, a + nm::field::MatchObject::effect_speed_98 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::effect_speed_9c_t> effect_speed_9c() const noexcept {
        return { rec_ ? &rec_->effect_speed_9c : nullptr, a + nm::field::MatchObject::effect_speed_9c };
    }
    nm::HybridNativeCell<nm::field::MatchObject::effect_speed_a0_t> effect_speed_a0() const noexcept {
        return { rec_ ? &rec_->effect_speed_a0 : nullptr, a + nm::field::MatchObject::effect_speed_a0 };
    }
    nm::HybridNativeCell<nm::field::MatchObject::effect_speed_a0_step_t> effect_speed_a0_step() const noexcept {
        return { rec_ ? &rec_->effect_speed_a0_step : nullptr, a + nm::field::MatchObject::effect_speed_a0_step };
    }
    nm::HybridNativeCell<nm::field::MatchObject::kept_x_t> kept_x() const noexcept {
        return { rec_ ? &rec_->kept_x : nullptr, a + nm::field::MatchObject::kept_x };
    }
    nm::HybridNativeCell<nm::field::MatchObject::kept_y_t> kept_y() const noexcept {
        return { rec_ ? &rec_->kept_y : nullptr, a + nm::field::MatchObject::kept_y };
    }
    nm::HybridNativeCell<nm::field::MatchObject::kept_z_t> kept_z() const noexcept {
        return { rec_ ? &rec_->kept_z : nullptr, a + nm::field::MatchObject::kept_z };
    }
    nm::HybridNativeBeHalfAndBytesCell flags_w() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, rec_ ? &rec_->gap_022 : nullptr, a + nm::field::MatchObject::flags_w };
    }
    nm::HybridNativeBitCastCell<nm::field::MatchObject::x_i_t, nm::field::MatchObject::x_t> x_i() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::MatchObject::x_i };
    }
    nm::HybridNativeBitCastCell<s32, f32> y_i() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::MatchObject::y };
    }
    nm::HybridNativeBitCastCell<nm::field::MatchObject::z_i_t, nm::field::MatchObject::z_t> z_i() const noexcept {
        return { rec_ ? &rec_->z : nullptr, a + nm::field::MatchObject::z_i };
    }
    nm::HybridNativeBitCastCell<s32, f32> velocity_x_i() const noexcept {
        return { rec_ ? &rec_->velocity_x : nullptr, a + nm::field::MatchObject::velocity_x };
    }
    nm::HybridNativeBitCastCell<s32, f32> velocity_y_i() const noexcept {
        return { rec_ ? &rec_->velocity_y : nullptr, a + nm::field::MatchObject::velocity_y };
    }
    nm::HybridNativeBitCastCell<s32, f32> velocity_z_i() const noexcept {
        return { rec_ ? &rec_->velocity_z : nullptr, a + nm::field::MatchObject::velocity_z };
    }
    nm::HybridNativeBitCastCell<s32, f32> spin_i() const noexcept {
        return { rec_ ? &rec_->spin : nullptr, a + nm::field::MatchObject::spin };
    }
    nm::HybridNativeBitCastCell<s32, f32> spin_step_88_i() const noexcept {
        return { rec_ ? &rec_->spin_step_88 : nullptr, a + nm::field::MatchObject::spin_step_88 };
    }
    nm::HybridNativeBitCastCell<s32, f32> spin_step_8c_i() const noexcept {
        return { rec_ ? &rec_->spin_step_8c : nullptr, a + nm::field::MatchObject::spin_step_8c };
    }
    nm::HybridNativeBitCastCell<s32, f32> effect_speed_98_i() const noexcept {
        return { rec_ ? &rec_->effect_speed_98 : nullptr, a + nm::field::MatchObject::effect_speed_98 };
    }
    nm::HybridNativeBitCastCell<s32, f32> kept_x_i() const noexcept {
        return { rec_ ? &rec_->kept_x : nullptr, a + nm::field::MatchObject::kept_x };
    }
    nm::HybridNativeBitCastCell<s32, f32> kept_y_i() const noexcept {
        return { rec_ ? &rec_->kept_y : nullptr, a + nm::field::MatchObject::kept_y };
    }
    nm::HybridNativeBitCastCell<s32, f32> kept_z_i() const noexcept {
        return { rec_ ? &rec_->kept_z : nullptr, a + nm::field::MatchObject::kept_z };
    }
};

// MenuRowView -- Live menu row: position, slide offset, flags, current choice and value, animation state and help text.
// Rows live in a contiguous heap-allocated array (512 x 0x88) owned by the menu system.
// Backed by native Tier2State::menu_rows[512] in Pure Native mode for +0x40..+0x87
// (row_word_8/row_word_18 inside the +0x00..+0x3F RSP Mtx remain mirrored; RDRAM fallback
// applies for non-table addresses).
// Array element: stride 0x88 bytes (136); operator[] steps to the n-th record.
struct MenuRowView : ViewBase {
    NM_CACHED_VIEW_CTORS(MenuRowView, nm::native_data::MenuRow, nm::state::menu_row_at(a))
    static constexpr u32 kStride = 0x88u;
    template <class I> inline MenuRowView operator[](I idx) const noexcept { return MenuRowView(a + static_cast<u32>(idx) * kStride); }
    nm::HybridNativeCell<nm::field::MenuRow::x_t> x() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::MenuRow::x };
    }
    nm::HybridNativeCell<nm::field::MenuRow::y_t> y() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::MenuRow::y };
    }
    nm::HybridNativeCell<nm::field::MenuRow::slide_offset_t> slide_offset() const noexcept {
        return { rec_ ? &rec_->slide_offset : nullptr, a + nm::field::MenuRow::slide_offset };
    }
    nm::HybridNativeCell<nm::field::MenuRow::flags_t> flags() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::MenuRow::flags };
    }
    nm::HybridNativeCell<nm::field::MenuRow::choice_t> choice() const noexcept {
        return { rec_ ? &rec_->choice : nullptr, a + nm::field::MenuRow::choice };
    }
    nm::HybridNativeCell<nm::field::MenuRow::value_t> value() const noexcept {
        return { rec_ ? &rec_->value : nullptr, a + nm::field::MenuRow::value };
    }
    nm::HybridNativeCell<nm::field::MenuRow::stored_choice_t> stored_choice() const noexcept {
        return { rec_ ? &rec_->stored_choice : nullptr, a + nm::field::MenuRow::stored_choice };
    }
    nm::HybridNativeBitCastCell<s8, nm::field::MenuRow::stored_choice_t> stored_choice_s() const noexcept {
        return { rec_ ? &rec_->stored_choice : nullptr, a + nm::field::MenuRow::stored_choice };
    }
    nm::HybridNativeCell<nm::field::MenuRow::slide_speed_t> slide_speed() const noexcept {
        return { rec_ ? &rec_->slide_speed : nullptr, a + nm::field::MenuRow::slide_speed };
    }
    nm::HybridNativeCell<nm::field::MenuRow::bar_position_t> bar_position() const noexcept {
        return { rec_ ? &rec_->bar_position : nullptr, a + nm::field::MenuRow::bar_position };
    }
    nm::HybridNativeBeLowByteCell<nm::field::MenuRow::bar_position_t> bar_position_lo() const noexcept {
        return { rec_ ? &rec_->bar_position : nullptr, a + 0x51u };
    }
    nm::HybridNativeBeGapHalfCell<s16> bar_velocity() const noexcept {
        return { rec_ ? &rec_->gap_052 : nullptr, a + 0x52u };
    }
    nm::HybridNativeCell<nm::field::MenuRow::wobble_phase_t> wobble_phase() const noexcept {
        return { rec_ ? &rec_->wobble_phase : nullptr, a + nm::field::MenuRow::wobble_phase };
    }
    nm::HybridNativeCell<nm::field::MenuRow::alpha_t> alpha() const noexcept {
        return { rec_ ? &rec_->alpha : nullptr, a + nm::field::MenuRow::alpha };
    }
    nm::HybridNativeBeTwoBytesCell<u16, nm::field::MenuRow::alpha_t, nm::field::MenuRow::unlit_t> alpha_unlit_u16() const noexcept {
        return { rec_ ? &rec_->alpha : nullptr, rec_ ? &rec_->unlit : nullptr, a + nm::field::MenuRow::alpha };
    }
    nm::HybridNativeCell<nm::field::MenuRow::unlit_t> unlit() const noexcept {
        return { rec_ ? &rec_->unlit : nullptr, a + nm::field::MenuRow::unlit };
    }
    nm::HybridNativeBitCastCell<s8, u8> anim_byte_58() const noexcept {
        return { rec_ ? &rec_->gap_058[0] : nullptr, a + 0x58u };
    }
    nm::HybridNativeCell<u8> fade_step_59() const noexcept {
        return { rec_ ? &rec_->gap_058[1] : nullptr, a + 0x59u };
    }
    nm::HybridNativeCell<nm::field::MenuRow::help_text_t> help_text() const noexcept {
        return { rec_ ? &rec_->help_text : nullptr, a + nm::field::MenuRow::help_text };
    }
    nm::HybridNativeCell<nm::field::MenuRow::word_5c_t> word_5c() const noexcept {
        return { rec_ ? &rec_->word_5c : nullptr, a + nm::field::MenuRow::word_5c };
    }
    nm::HybridNativeCell<nm::field::MenuRow::layer_t> layer() const noexcept {
        return { rec_ ? &rec_->layer : nullptr, a + nm::field::MenuRow::layer };
    }
    nm::HybridNativeCell<nm::field::MenuRow::label_t> label() const noexcept {
        return { rec_ ? &rec_->label : nullptr, a + nm::field::MenuRow::label };
    }
    nm::HybridNativeBeLowByteCell<nm::field::MenuRow::label_t> label_index() const noexcept {
        return { rec_ ? &rec_->label : nullptr, a + nm::field::MenuRow::label_index };
    }
    nm::HybridNativeCell<nm::field::MenuRow::kind_data_t> kind_data() const noexcept {
        return { rec_ ? &rec_->kind_data : nullptr, a + nm::field::MenuRow::kind_data };
    }
    nm::HybridNativeGuestPtrCell def() const noexcept {
        return { rec_ ? &rec_->def.addr : nullptr, a + nm::field::MenuRow::def };
    }
    nm::HybridNativeGuestPtrCell style() const noexcept {
        return { rec_ ? &rec_->style.addr : nullptr, a + nm::field::MenuRow::style };
    }
    nm::HybridNativeCell<u32> style_u() const noexcept {
        return { rec_ ? &rec_->style.addr : nullptr, a + nm::field::MenuRow::style };
    }
    nm::HybridNativeCell<nm::field::MenuRow::draw_object_t> draw_object() const noexcept {
        return { rec_ ? &rec_->draw_object : nullptr, a + nm::field::MenuRow::draw_object };
    }
    nm::HybridNativeBeGapGuestPtrCell linked_row_70() const noexcept {
        return { rec_ ? &rec_->gap_070 : nullptr, a + 0x70u };
    }
    nm::HybridNativeCell<nm::field::MenuRow::list_top_t> list_top() const noexcept {
        return { rec_ ? &rec_->list_top : nullptr, a + nm::field::MenuRow::list_top };
    }
    nm::HybridNativeCell<nm::field::MenuRow::list_count_t> list_count() const noexcept {
        return { rec_ ? &rec_->list_count : nullptr, a + nm::field::MenuRow::list_count };
    }
    nm::HybridNativeCell<nm::field::MenuRow::word_78_t> word_78() const noexcept {
        return { rec_ ? &rec_->word_78 : nullptr, a + nm::field::MenuRow::word_78 };
    }
    nm::HybridNativeCell<nm::field::MenuRow::word_7a_t> word_7a() const noexcept {
        return { rec_ ? &rec_->word_7a : nullptr, a + nm::field::MenuRow::word_7a };
    }
    nm::HybridNativeCell<nm::field::MenuRow::word_7c_t> word_7c() const noexcept {
        return { rec_ ? &rec_->word_7c : nullptr, a + nm::field::MenuRow::word_7c };
    }
    nm::HybridNativeBeLowByteCell<nm::field::MenuRow::flags_t> flags_hi() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::MenuRow::flags_hi };
    }
    nm::HybridNativeBeLowByteCell<nm::field::MenuRow::kind_data_t> flag_63() const noexcept {
        return { rec_ ? &rec_->kind_data : nullptr, a + nm::field::MenuRow::flag_63 };
    }
    nm::HybridMirrorCell<nm::field::MenuRow::row_word_8_t> row_word_8() const noexcept {
        return { rec_ ? &rec_->row_word_8 : nullptr, a + nm::field::MenuRow::row_word_8 };
    }
    nm::HybridMirrorCell<nm::field::MenuRow::row_word_18_t> row_word_18() const noexcept {
        return { rec_ ? &rec_->row_word_18 : nullptr, a + nm::field::MenuRow::row_word_18 };
    }
    nm::HybridNativeBitCastCell<nm::field::MenuRow::word_5c_s_t, nm::field::MenuRow::word_5c_t> word_5c_s() const noexcept {
        return { rec_ ? &rec_->word_5c : nullptr, a + nm::field::MenuRow::word_5c_s };
    }
    nm::HybridNativeBitCastCell<nm::field::MenuRow::label_s_t, nm::field::MenuRow::label_t> label_s() const noexcept {
        return { rec_ ? &rec_->label : nullptr, a + nm::field::MenuRow::label_s };
    }
    nm::HybridNativeBeTwoHalvesCell<nm::field::MenuRow::label_w_t, nm::field::MenuRow::label_t, nm::field::MenuRow::kind_data_t> label_w() const noexcept {
        return { rec_ ? &rec_->label : nullptr, rec_ ? &rec_->kind_data : nullptr, a + nm::field::MenuRow::label_w };
    }
    nm::HybridNativeCell<nm::field::MenuRow::def_u_t> def_u() const noexcept {
        return { rec_ ? &rec_->def.addr : nullptr, a + nm::field::MenuRow::def_u };
    }
    nm::HybridNativeCell<nm::field::MenuRow::byte_4c_t> byte_4c() const noexcept {
        return { rec_ ? &rec_->choice : nullptr, a + nm::field::MenuRow::byte_4c };
    }
    nm::HybridNativeBitCastCell<nm::field::MenuRow::kind_data_s_t, nm::field::MenuRow::kind_data_t> kind_data_s() const noexcept {
        return { rec_ ? &rec_->kind_data : nullptr, a + nm::field::MenuRow::kind_data_s };
    }
    nm::HybridNativeBeLowByteCell<nm::field::MenuRow::word_78_t> field_79() const noexcept {
        return { rec_ ? &rec_->word_78 : nullptr, a + nm::field::MenuRow::field_79 };
    }
    nm::HybridNativeBeLowByteCell<nm::field::MenuRow::word_7a_t> field_7b() const noexcept {
        return { rec_ ? &rec_->word_7a : nullptr, a + nm::field::MenuRow::field_7b };
    }
    nm::HybridNativeCell<nm::field::MenuRow::word_74_t> word_74() const noexcept {
        return { rec_ ? &rec_->list_top : nullptr, a + nm::field::MenuRow::word_74 };
    }
    nm::HybridNativeBitCastCell<nm::field::MenuRow::word_4a_t, nm::field::MenuRow::flags_t> word_4a() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::MenuRow::word_4a };
    }
    nm::HybridNativeCell<nm::field::MenuRow::word_4a_u_t> word_4a_u() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::MenuRow::word_4a_u };
    }
    nm::HybridNativeBitCastCell<nm::field::MenuRow::byte_56_t, nm::field::MenuRow::alpha_t> byte_56() const noexcept {
        return { rec_ ? &rec_->alpha : nullptr, a + nm::field::MenuRow::byte_56 };
    }
    nm::HybridNativeCell<nm::field::MenuRow::byte_56_u_t> byte_56_u() const noexcept {
        return { rec_ ? &rec_->alpha : nullptr, a + nm::field::MenuRow::byte_56_u };
    }
    nm::HybridNativeBeLowByteCell<nm::field::MenuRow::list_count_t> byte_77() const noexcept {
        return { rec_ ? &rec_->list_count : nullptr, a + nm::field::MenuRow::byte_77 };
    }
    nm::HybridNativeBeLowByteCell<nm::field::MenuRow::list_top_t> byte_75() const noexcept {
        return { rec_ ? &rec_->list_top : nullptr, a + nm::field::MenuRow::byte_75 };
    }
};

// MenuRowDefView -- Static menu row definition: position, up/down/left/right links, label, help text, style and action.
struct MenuRowDefView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MenuRowDefView from(u32 addr) { return MenuRowDefView(addr); }
    static inline MenuRowDefView from(P<void> p) { return MenuRowDefView(p.a); }
    template <class T> static inline MenuRowDefView from(P<T> p) { return MenuRowDefView(p.a); }
    Ref<nm::field::MenuRowDef::x_t> x() const { return at<nm::field::MenuRowDef::x_t>(nm::field::MenuRowDef::x); }
    Ref<nm::field::MenuRowDef::y_t> y() const { return at<nm::field::MenuRowDef::y_t>(nm::field::MenuRowDef::y); }
    Ref<nm::field::MenuRowDef::word_4_t> word_4() const { return at<nm::field::MenuRowDef::word_4_t>(nm::field::MenuRowDef::word_4); }
    Ref<nm::field::MenuRowDef::up_t> up() const { return at<nm::field::MenuRowDef::up_t>(nm::field::MenuRowDef::up); }
    Ref<nm::field::MenuRowDef::down_t> down() const { return at<nm::field::MenuRowDef::down_t>(nm::field::MenuRowDef::down); }
    Ref<nm::field::MenuRowDef::left_t> left() const { return at<nm::field::MenuRowDef::left_t>(nm::field::MenuRowDef::left); }
    Ref<nm::field::MenuRowDef::right_t> right() const { return at<nm::field::MenuRowDef::right_t>(nm::field::MenuRowDef::right); }
    Ref<nm::field::MenuRowDef::label_t> label() const { return at<nm::field::MenuRowDef::label_t>(nm::field::MenuRowDef::label); }
    Ref<nm::field::MenuRowDef::help_text_t> help_text() const { return at<nm::field::MenuRowDef::help_text_t>(nm::field::MenuRowDef::help_text); }
    Ref<nm::field::MenuRowDef::style_t> style() const { return at<nm::field::MenuRowDef::style_t>(nm::field::MenuRowDef::style); }
    Ref<nm::field::MenuRowDef::anim_flags_t> anim_flags() const { return at<nm::field::MenuRowDef::anim_flags_t>(nm::field::MenuRowDef::anim_flags); }
    Ref<nm::field::MenuRowDef::linked_item_t> linked_item() const { return at<nm::field::MenuRowDef::linked_item_t>(nm::field::MenuRowDef::linked_item); }
    Ref<nm::field::MenuRowDef::action_t> action() const { return at<nm::field::MenuRowDef::action_t>(nm::field::MenuRowDef::action); }
    Ref<nm::field::MenuRowDef::flags_t> flags() const { return at<nm::field::MenuRowDef::flags_t>(nm::field::MenuRowDef::flags); }
};

// MenuScreenView -- Menu screen record: page entry, cursor, slide / ease state, row array, root bone and draw state.
// Owns the row array and the root bone that a menu page is drawn from.
// Backed by native Tier2State::menu_screens[43] (ovl_c BSS 0x80158360..0x8015B7C7) in HybridMirror mode
// with ActiveOverlay::OvlC exclusivity and RDRAM fallback for non-table addresses.
struct MenuScreenView : ViewBase {
    NM_CACHED_VIEW_CTORS(MenuScreenView, nm::native_data::MenuScreen, nm::state::menu_screen_at(a))
    static constexpr u32 kStride = 0x138u;
    template <class I> inline MenuScreenView operator[](I idx) const noexcept { return MenuScreenView(a + static_cast<u32>(idx) * kStride); }
    nm::HybridNativeGuestPtrCell page_entry() const noexcept {
        return { rec_ ? &rec_->page_entry.addr : nullptr, a + nm::field::MenuScreen::page_entry };
    }
    nm::HybridNativeCell<nm::field::MenuScreen::cursor_t> cursor() const noexcept {
        return { rec_ ? &rec_->cursor : nullptr, a + nm::field::MenuScreen::cursor };
    }
    nm::HybridNativeCell<nm::field::MenuScreen::cleared_at_start_t> cleared_at_start() const noexcept {
        return { rec_ ? &rec_->cleared_at_start : nullptr, a + nm::field::MenuScreen::cleared_at_start };
    }
    nm::HybridNativeCell<nm::field::MenuScreen::moving_t> moving() const noexcept {
        return { rec_ ? &rec_->moving : nullptr, a + nm::field::MenuScreen::moving };
    }
    nm::HybridNativeCell<nm::field::MenuScreen::x_offset_t> x_offset() const noexcept {
        return { rec_ ? &rec_->x_offset : nullptr, a + nm::field::MenuScreen::x_offset };
    }
    nm::HybridNativeCell<nm::field::MenuScreen::ease_value_t> ease_value() const noexcept {
        return { rec_ ? &rec_->ease_value : nullptr, a + nm::field::MenuScreen::ease_value };
    }
    nm::HybridNativeBeGapHalfCell<s16> z_offset_10() const noexcept {
        return { rec_ ? &rec_->gap_010 : nullptr, a + 0x10u };
    }
    nm::HybridNativeCell<nm::field::MenuScreen::ease_step_t> ease_step() const noexcept {
        return { rec_ ? &rec_->ease_step : nullptr, a + nm::field::MenuScreen::ease_step };
    }
    nm::HybridNativeGuestPtrCell rows() const noexcept {
        return { rec_ ? &rec_->rows.addr : nullptr, a + nm::field::MenuScreen::rows };
    }
    Ref<nm::field::MenuScreen::bone_t> bone() const { return at<nm::field::MenuScreen::bone_t>(nm::field::MenuScreen::bone); }
    nm::HybridMirrorCell<nm::field::MenuScreen::draw_state_t> draw_state() const noexcept {
        return { rec_ ? &rec_->draw_state : nullptr, a + nm::field::MenuScreen::draw_state };
    }
    Ref<nm::field::MenuScreen::matrix_t> matrix() const { return at<nm::field::MenuScreen::matrix_t>(nm::field::MenuScreen::matrix); }
    nm::HybridNativeCell<nm::field::MenuScreen::draw_state_134_t> draw_state_134() const noexcept {
        return { rec_ ? &rec_->draw_state_134 : nullptr, a + nm::field::MenuScreen::draw_state_134 };
    }
};

// MeshPoolView -- Point and command pool for built meshes (buffers, room and used counts).
struct MeshPoolView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MeshPoolView from(u32 addr) { return MeshPoolView(addr); }
    static inline MeshPoolView from(P<void> p) { return MeshPoolView(p.a); }
    template <class T> static inline MeshPoolView from(P<T> p) { return MeshPoolView(p.a); }
    Ref<nm::field::MeshPool::points_t> points() const { return at<nm::field::MeshPool::points_t>(nm::field::MeshPool::points); }
    Ref<nm::field::MeshPool::point_room_t> point_room() const { return at<nm::field::MeshPool::point_room_t>(nm::field::MeshPool::point_room); }
    Ref<nm::field::MeshPool::points_used_t> points_used() const { return at<nm::field::MeshPool::points_used_t>(nm::field::MeshPool::points_used); }
    Ref<nm::field::MeshPool::commands_t> commands() const { return at<nm::field::MeshPool::commands_t>(nm::field::MeshPool::commands); }
    Ref<nm::field::MeshPool::command_room_t> command_room() const { return at<nm::field::MeshPool::command_room_t>(nm::field::MeshPool::command_room); }
    Ref<nm::field::MeshPool::commands_used_t> commands_used() const { return at<nm::field::MeshPool::commands_used_t>(nm::field::MeshPool::commands_used); }
    Ref<nm::field::MeshPool::points_used_s_t> points_used_s() const { return at<nm::field::MeshPool::points_used_s_t>(nm::field::MeshPool::points_used_s); }
    Ref<nm::field::MeshPool::commands_used_s_t> commands_used_s() const { return at<nm::field::MeshPool::commands_used_s_t>(nm::field::MeshPool::commands_used_s); }
};

// ModelPartView -- Loaded model part: triangle and point counts, texture size, data block and command lists.
struct ModelPartView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ModelPartView from(u32 addr) { return ModelPartView(addr); }
    static inline ModelPartView from(P<void> p) { return ModelPartView(p.a); }
    template <class T> static inline ModelPartView from(P<T> p) { return ModelPartView(p.a); }
    Ref<nm::field::ModelPart::loaded_t> loaded() const { return at<nm::field::ModelPart::loaded_t>(nm::field::ModelPart::loaded); }
    Ref<nm::field::ModelPart::triangle_count_t> triangle_count() const { return at<nm::field::ModelPart::triangle_count_t>(nm::field::ModelPart::triangle_count); }
    Ref<nm::field::ModelPart::point_count_t> point_count() const { return at<nm::field::ModelPart::point_count_t>(nm::field::ModelPart::point_count); }
    Ref<nm::field::ModelPart::first_point_t> first_point() const { return at<nm::field::ModelPart::first_point_t>(nm::field::ModelPart::first_point); }
    Ref<nm::field::ModelPart::first_group_size_t> first_group_size() const { return at<nm::field::ModelPart::first_group_size_t>(nm::field::ModelPart::first_group_size); }
    Ref<nm::field::ModelPart::second_group_size_t> second_group_size() const { return at<nm::field::ModelPart::second_group_size_t>(nm::field::ModelPart::second_group_size); }
    Ref<nm::field::ModelPart::flag_6_t> flag_6() const { return at<nm::field::ModelPart::flag_6_t>(nm::field::ModelPart::flag_6); }
    Ref<nm::field::ModelPart::texture_width_t> texture_width() const { return at<nm::field::ModelPart::texture_width_t>(nm::field::ModelPart::texture_width); }
    Ref<nm::field::ModelPart::texture_height_t> texture_height() const { return at<nm::field::ModelPart::texture_height_t>(nm::field::ModelPart::texture_height); }
    Ref<nm::field::ModelPart::picture_size_t> picture_size() const { return at<nm::field::ModelPart::picture_size_t>(nm::field::ModelPart::picture_size); }
    Ref<nm::field::ModelPart::block_t> block() const { return at<nm::field::ModelPart::block_t>(nm::field::ModelPart::block); }
    Ref<nm::field::ModelPart::points_t> points() const { return at<nm::field::ModelPart::points_t>(nm::field::ModelPart::points); }
    Ref<nm::field::ModelPart::commands_t> commands() const { return at<nm::field::ModelPart::commands_t>(nm::field::ModelPart::commands); }
    Ref<nm::field::ModelPart::triangle_commands_t> triangle_commands() const { return at<nm::field::ModelPart::triangle_commands_t>(nm::field::ModelPart::triangle_commands); }
    Ref<nm::field::ModelPart::picture_t> picture() const { return at<nm::field::ModelPart::picture_t>(nm::field::ModelPart::picture); }
    Ref<nm::field::ModelPart::palette_t> palette() const { return at<nm::field::ModelPart::palette_t>(nm::field::ModelPart::palette); }
    Ref<nm::field::ModelPart::group_a_t> group_a() const { return at<nm::field::ModelPart::group_a_t>(nm::field::ModelPart::group_a); }
    Ref<nm::field::ModelPart::group_b_t> group_b() const { return at<nm::field::ModelPart::group_b_t>(nm::field::ModelPart::group_b); }
    Ref<nm::field::ModelPart::pool_t> pool() const { return at<nm::field::ModelPart::pool_t>(nm::field::ModelPart::pool); }
    Ref<nm::field::ModelPart::commands_u_t> commands_u() const { return at<nm::field::ModelPart::commands_u_t>(nm::field::ModelPart::commands_u); }
    Ref<nm::field::ModelPart::commands_b_t> commands_b() const { return at<nm::field::ModelPart::commands_b_t>(nm::field::ModelPart::commands_b); }
    Ref<nm::field::ModelPart::palette_u_t> palette_u() const { return at<nm::field::ModelPart::palette_u_t>(nm::field::ModelPart::palette_u); }
};

// MoveListEntryView -- Entry in a move list (kind, animation and parameter words).
struct MoveListEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveListEntryView from(u32 addr) { return MoveListEntryView(addr); }
    static inline MoveListEntryView from(P<void> p) { return MoveListEntryView(p.a); }
    template <class T> static inline MoveListEntryView from(P<T> p) { return MoveListEntryView(p.a); }
    Ref<nm::field::MoveListEntry::byte_0_t> byte_0() const { return at<nm::field::MoveListEntry::byte_0_t>(nm::field::MoveListEntry::byte_0); }
    Ref<nm::field::MoveListEntry::kind_t> kind() const { return at<nm::field::MoveListEntry::kind_t>(nm::field::MoveListEntry::kind); }
    Ref<nm::field::MoveListEntry::word_4_t> word_4() const { return at<nm::field::MoveListEntry::word_4_t>(nm::field::MoveListEntry::word_4); }
    Ref<nm::field::MoveListEntry::animation_t> animation() const { return at<nm::field::MoveListEntry::animation_t>(nm::field::MoveListEntry::animation); }
    Ref<nm::field::MoveListEntry::word_8_t> word_8() const { return at<nm::field::MoveListEntry::word_8_t>(nm::field::MoveListEntry::word_8); }
    Ref<nm::field::MoveListEntry::word_a_t> word_a() const { return at<nm::field::MoveListEntry::word_a_t>(nm::field::MoveListEntry::word_a); }
};

// MoveRecordView -- Move data record: reach, target body points, flags and damage bytes.
struct MoveRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveRecordView from(u32 addr) { return MoveRecordView(addr); }
    static inline MoveRecordView from(P<void> p) { return MoveRecordView(p.a); }
    template <class T> static inline MoveRecordView from(P<T> p) { return MoveRecordView(p.a); }
    nm::HybridNativeBeTwoBytesCell<nm::field::MoveRecord::reach_t, u8, u8> reach() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::reach);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), nm::state::native_wrestler_move_rec_u8_ptr(ga + 1u), ga};
    }
    nm::HybridNativeCell<nm::field::MoveRecord::body_point_t> body_point() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::body_point);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::MoveRecord::body_point_10_t> body_point_10() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::body_point_10);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::MoveRecord::flags_t> flags() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::flags);
        return {nm::state::native_wrestler_move_rec_flags_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::MoveRecord::byte_c_t, u8> byte_c() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::byte_c);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::MoveRecord::b6_t> b6() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::b6);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::MoveRecord::b9_t> b9() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::b9);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::MoveRecord::b10_t> b10() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::b10);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::MoveRecord::body_point_10_s_t, u8> body_point_10_s() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::body_point_10_s);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::MoveRecord::byte_7_t, u8> byte_7() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::byte_7);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::MoveRecord::b9_s_t, u8> b9_s() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::b9_s);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::MoveRecord::b10_s_t, u8> b10_s() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::b10_s);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::MoveRecord::byte_18_t, u8> byte_18() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::byte_18);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::MoveRecord::byte_11_t> byte_11() const {
        const u32 ga = a + static_cast<u32>(nm::field::MoveRecord::byte_11);
        return {nm::state::native_wrestler_move_rec_u8_ptr(ga), ga};
    }
    Ref<nm::field::MoveRecord::word_66_t> word_66() const { return at<nm::field::MoveRecord::word_66_t>(nm::field::MoveRecord::word_66); }
};

// MtxFView -- 4x4 floating-point matrix (m00 .. m33).
struct MtxFView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MtxFView from(u32 addr) { return MtxFView(addr); }
    static inline MtxFView from(P<void> p) { return MtxFView(p.a); }
    template <class T> static inline MtxFView from(P<T> p) { return MtxFView(p.a); }
    Ref<nm::field::MtxF::m00_t> m00() const { return at<nm::field::MtxF::m00_t>(nm::field::MtxF::m00); }
    Ref<nm::field::MtxF::m01_t> m01() const { return at<nm::field::MtxF::m01_t>(nm::field::MtxF::m01); }
    Ref<nm::field::MtxF::m02_t> m02() const { return at<nm::field::MtxF::m02_t>(nm::field::MtxF::m02); }
    Ref<nm::field::MtxF::m03_t> m03() const { return at<nm::field::MtxF::m03_t>(nm::field::MtxF::m03); }
    Ref<nm::field::MtxF::m10_t> m10() const { return at<nm::field::MtxF::m10_t>(nm::field::MtxF::m10); }
    Ref<nm::field::MtxF::m11_t> m11() const { return at<nm::field::MtxF::m11_t>(nm::field::MtxF::m11); }
    Ref<nm::field::MtxF::m12_t> m12() const { return at<nm::field::MtxF::m12_t>(nm::field::MtxF::m12); }
    Ref<nm::field::MtxF::m13_t> m13() const { return at<nm::field::MtxF::m13_t>(nm::field::MtxF::m13); }
    Ref<nm::field::MtxF::m20_t> m20() const { return at<nm::field::MtxF::m20_t>(nm::field::MtxF::m20); }
    Ref<nm::field::MtxF::m21_t> m21() const { return at<nm::field::MtxF::m21_t>(nm::field::MtxF::m21); }
    Ref<nm::field::MtxF::m22_t> m22() const { return at<nm::field::MtxF::m22_t>(nm::field::MtxF::m22); }
    Ref<nm::field::MtxF::m23_t> m23() const { return at<nm::field::MtxF::m23_t>(nm::field::MtxF::m23); }
    Ref<nm::field::MtxF::m30_t> m30() const { return at<nm::field::MtxF::m30_t>(nm::field::MtxF::m30); }
    Ref<nm::field::MtxF::m31_t> m31() const { return at<nm::field::MtxF::m31_t>(nm::field::MtxF::m31); }
    Ref<nm::field::MtxF::m32_t> m32() const { return at<nm::field::MtxF::m32_t>(nm::field::MtxF::m32); }
    Ref<nm::field::MtxF::m33_t> m33() const { return at<nm::field::MtxF::m33_t>(nm::field::MtxF::m33); }
};

// NALVoiceView -- n_audio virtual voice (links, physical voice, wave table, state, priority, fx bus, unity pitch).
struct NALVoiceView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr NALVoiceView from(u32 addr) { return NALVoiceView(addr); }
    static inline NALVoiceView from(P<void> p) { return NALVoiceView(p.a); }
    template <class T> static inline NALVoiceView from(P<T> p) { return NALVoiceView(p.a); }
    Ref<nm::field::NALVoice::next_t> next() const { return at<nm::field::NALVoice::next_t>(nm::field::NALVoice::next); }
    Ref<nm::field::NALVoice::prev_t> prev() const { return at<nm::field::NALVoice::prev_t>(nm::field::NALVoice::prev); }
    Ref<nm::field::NALVoice::pvoice_t> pvoice() const { return at<nm::field::NALVoice::pvoice_t>(nm::field::NALVoice::pvoice); }
    Ref<nm::field::NALVoice::table_t> table() const { return at<nm::field::NALVoice::table_t>(nm::field::NALVoice::table); }
    Ref<nm::field::NALVoice::client_private_t> client_private() const { return at<nm::field::NALVoice::client_private_t>(nm::field::NALVoice::client_private); }
    Ref<nm::field::NALVoice::state_t> state() const { return at<nm::field::NALVoice::state_t>(nm::field::NALVoice::state); }
    Ref<nm::field::NALVoice::priority_t> priority() const { return at<nm::field::NALVoice::priority_t>(nm::field::NALVoice::priority); }
    Ref<nm::field::NALVoice::fx_bus_t> fx_bus() const { return at<nm::field::NALVoice::fx_bus_t>(nm::field::NALVoice::fx_bus); }
    Ref<nm::field::NALVoice::unity_pitch_t> unity_pitch() const { return at<nm::field::NALVoice::unity_pitch_t>(nm::field::NALVoice::unity_pitch); }
};

// NAuxBusView -- n_audio auxiliary (effects) bus: source list and effect unit.
struct NAuxBusView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr NAuxBusView from(u32 addr) { return NAuxBusView(addr); }
    static inline NAuxBusView from(P<void> p) { return NAuxBusView(p.a); }
    template <class T> static inline NAuxBusView from(P<T> p) { return NAuxBusView(p.a); }
    Ref<nm::field::NAuxBus::source_count_t> source_count() const { return at<nm::field::NAuxBus::source_count_t>(nm::field::NAuxBus::source_count); }
    Ref<nm::field::NAuxBus::max_sources_t> max_sources() const { return at<nm::field::NAuxBus::max_sources_t>(nm::field::NAuxBus::max_sources); }
    Ref<nm::field::NAuxBus::sources_t> sources() const { return at<nm::field::NAuxBus::sources_t>(nm::field::NAuxBus::sources); }
    Ref<nm::field::NAuxBus::fx_t> fx() const { return at<nm::field::NAuxBus::fx_t>(nm::field::NAuxBus::fx); }
    Ref<nm::field::NAuxBus::fx_array_t> fx_array() const { return at<nm::field::NAuxBus::fx_array_t>(nm::field::NAuxBus::fx_array); }
    Ref<nm::field::NAuxBus::sources_u_t> sources_u() const { return at<nm::field::NAuxBus::sources_u_t>(nm::field::NAuxBus::sources_u); }
};

// NPVoiceView -- n_audio physical voice: decoder loop state plus resampler and envelope-mixer state.
struct NPVoiceView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr NPVoiceView from(u32 addr) { return NPVoiceView(addr); }
    static inline NPVoiceView from(P<void> p) { return NPVoiceView(p.a); }
    template <class T> static inline NPVoiceView from(P<T> p) { return NPVoiceView(p.a); }
    Ref<nm::field::NPVoice::next_t> next() const { return at<nm::field::NPVoice::next_t>(nm::field::NPVoice::next); }
    Ref<nm::field::NPVoice::prev_t> prev() const { return at<nm::field::NPVoice::prev_t>(nm::field::NPVoice::prev); }
    Ref<nm::field::NPVoice::voice_t> voice() const { return at<nm::field::NPVoice::voice_t>(nm::field::NPVoice::voice); }
    Ref<nm::field::NPVoice::state_t> state() const { return at<nm::field::NPVoice::state_t>(nm::field::NPVoice::state); }
    Ref<nm::field::NPVoice::loop_state_t> loop_state() const { return at<nm::field::NPVoice::loop_state_t>(nm::field::NPVoice::loop_state); }
    Ref<nm::field::NPVoice::loop_start_t> loop_start() const { return at<nm::field::NPVoice::loop_start_t>(nm::field::NPVoice::loop_start); }
    Ref<nm::field::NPVoice::loop_end_t> loop_end() const { return at<nm::field::NPVoice::loop_end_t>(nm::field::NPVoice::loop_end); }
    Ref<nm::field::NPVoice::loop_count_t> loop_count() const { return at<nm::field::NPVoice::loop_count_t>(nm::field::NPVoice::loop_count); }
    Ref<nm::field::NPVoice::table_t> table() const { return at<nm::field::NPVoice::table_t>(nm::field::NPVoice::table); }
    Ref<nm::field::NPVoice::book_size_t> book_size() const { return at<nm::field::NPVoice::book_size_t>(nm::field::NPVoice::book_size); }
    Ref<nm::field::NPVoice::dma_t> dma() const { return at<nm::field::NPVoice::dma_t>(nm::field::NPVoice::dma); }
    Ref<nm::field::NPVoice::dma_state_t> dma_state() const { return at<nm::field::NPVoice::dma_state_t>(nm::field::NPVoice::dma_state); }
    Ref<nm::field::NPVoice::sample_t> sample() const { return at<nm::field::NPVoice::sample_t>(nm::field::NPVoice::sample); }
    Ref<nm::field::NPVoice::last_sample_t> last_sample() const { return at<nm::field::NPVoice::last_sample_t>(nm::field::NPVoice::last_sample); }
    Ref<nm::field::NPVoice::first_t> first() const { return at<nm::field::NPVoice::first_t>(nm::field::NPVoice::first); }
    Ref<nm::field::NPVoice::mem_in_t> mem_in() const { return at<nm::field::NPVoice::mem_in_t>(nm::field::NPVoice::mem_in); }
    Ref<nm::field::NPVoice::rs_state_t> rs_state() const { return at<nm::field::NPVoice::rs_state_t>(nm::field::NPVoice::rs_state); }
    Ref<nm::field::NPVoice::ratio_t> ratio() const { return at<nm::field::NPVoice::ratio_t>(nm::field::NPVoice::ratio); }
    Ref<nm::field::NPVoice::unity_pitch_t> unity_pitch() const { return at<nm::field::NPVoice::unity_pitch_t>(nm::field::NPVoice::unity_pitch); }
    Ref<nm::field::NPVoice::rs_delta_t> rs_delta() const { return at<nm::field::NPVoice::rs_delta_t>(nm::field::NPVoice::rs_delta); }
    Ref<nm::field::NPVoice::rs_first_t> rs_first() const { return at<nm::field::NPVoice::rs_first_t>(nm::field::NPVoice::rs_first); }
    Ref<nm::field::NPVoice::em_state_t> em_state() const { return at<nm::field::NPVoice::em_state_t>(nm::field::NPVoice::em_state); }
    Ref<nm::field::NPVoice::pan_t> pan() const { return at<nm::field::NPVoice::pan_t>(nm::field::NPVoice::pan); }
    Ref<nm::field::NPVoice::volume_t> volume() const { return at<nm::field::NPVoice::volume_t>(nm::field::NPVoice::volume); }
    Ref<nm::field::NPVoice::cvol_l_t> cvol_l() const { return at<nm::field::NPVoice::cvol_l_t>(nm::field::NPVoice::cvol_l); }
    Ref<nm::field::NPVoice::cvol_r_t> cvol_r() const { return at<nm::field::NPVoice::cvol_r_t>(nm::field::NPVoice::cvol_r); }
    Ref<nm::field::NPVoice::dry_amount_t> dry_amount() const { return at<nm::field::NPVoice::dry_amount_t>(nm::field::NPVoice::dry_amount); }
    Ref<nm::field::NPVoice::wet_amount_t> wet_amount() const { return at<nm::field::NPVoice::wet_amount_t>(nm::field::NPVoice::wet_amount); }
    Ref<nm::field::NPVoice::lratl_t> lratl() const { return at<nm::field::NPVoice::lratl_t>(nm::field::NPVoice::lratl); }
    Ref<nm::field::NPVoice::lratm_t> lratm() const { return at<nm::field::NPVoice::lratm_t>(nm::field::NPVoice::lratm); }
    Ref<nm::field::NPVoice::ltgt_t> ltgt() const { return at<nm::field::NPVoice::ltgt_t>(nm::field::NPVoice::ltgt); }
    Ref<nm::field::NPVoice::rratl_t> rratl() const { return at<nm::field::NPVoice::rratl_t>(nm::field::NPVoice::rratl); }
    Ref<nm::field::NPVoice::rratm_t> rratm() const { return at<nm::field::NPVoice::rratm_t>(nm::field::NPVoice::rratm); }
    Ref<nm::field::NPVoice::rtgt_t> rtgt() const { return at<nm::field::NPVoice::rtgt_t>(nm::field::NPVoice::rtgt); }
    Ref<nm::field::NPVoice::em_delta_t> em_delta() const { return at<nm::field::NPVoice::em_delta_t>(nm::field::NPVoice::em_delta); }
    Ref<nm::field::NPVoice::segment_end_t> segment_end() const { return at<nm::field::NPVoice::segment_end_t>(nm::field::NPVoice::segment_end); }
    Ref<nm::field::NPVoice::em_first_t> em_first() const { return at<nm::field::NPVoice::em_first_t>(nm::field::NPVoice::em_first); }
    Ref<nm::field::NPVoice::ctrl_list_t> ctrl_list() const { return at<nm::field::NPVoice::ctrl_list_t>(nm::field::NPVoice::ctrl_list); }
    Ref<nm::field::NPVoice::ctrl_tail_t> ctrl_tail() const { return at<nm::field::NPVoice::ctrl_tail_t>(nm::field::NPVoice::ctrl_tail); }
    Ref<nm::field::NPVoice::motion_t> motion() const { return at<nm::field::NPVoice::motion_t>(nm::field::NPVoice::motion); }
    Ref<nm::field::NPVoice::offset_t> offset() const { return at<nm::field::NPVoice::offset_t>(nm::field::NPVoice::offset); }
};

// NSynthView -- n_audio synthesizer driver state (players, voice lists, timing, parameter pool, buses).
struct NSynthView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr NSynthView from(u32 addr) { return NSynthView(addr); }
    static inline NSynthView from(P<void> p) { return NSynthView(p.a); }
    template <class T> static inline NSynthView from(P<T> p) { return NSynthView(p.a); }
    Ref<nm::field::NSynth::player_list_t> player_list() const { return at<nm::field::NSynth::player_list_t>(nm::field::NSynth::player_list); }
    Ref<nm::field::NSynth::free_voices_t> free_voices() const { return at<nm::field::NSynth::free_voices_t>(nm::field::NSynth::free_voices); }
    Ref<nm::field::NSynth::free_voices_prev_t> free_voices_prev() const { return at<nm::field::NSynth::free_voices_prev_t>(nm::field::NSynth::free_voices_prev); }
    Ref<nm::field::NSynth::used_voices_t> used_voices() const { return at<nm::field::NSynth::used_voices_t>(nm::field::NSynth::used_voices); }
    Ref<nm::field::NSynth::used_voices_prev_t> used_voices_prev() const { return at<nm::field::NSynth::used_voices_prev_t>(nm::field::NSynth::used_voices_prev); }
    Ref<nm::field::NSynth::waiting_voices_t> waiting_voices() const { return at<nm::field::NSynth::waiting_voices_t>(nm::field::NSynth::waiting_voices); }
    Ref<nm::field::NSynth::waiting_voices_prev_t> waiting_voices_prev() const { return at<nm::field::NSynth::waiting_voices_prev_t>(nm::field::NSynth::waiting_voices_prev); }
    Ref<nm::field::NSynth::current_time_t> current_time() const { return at<nm::field::NSynth::current_time_t>(nm::field::NSynth::current_time); }
    Ref<nm::field::NSynth::next_call_time_t> next_call_time() const { return at<nm::field::NSynth::next_call_time_t>(nm::field::NSynth::next_call_time); }
    Ref<nm::field::NSynth::dma_new_t> dma_new() const { return at<nm::field::NSynth::dma_new_t>(nm::field::NSynth::dma_new); }
    Ref<nm::field::NSynth::free_params_t> free_params() const { return at<nm::field::NSynth::free_params_t>(nm::field::NSynth::free_params); }
    Ref<nm::field::NSynth::record_30_t> record_30() const { return at<nm::field::NSynth::record_30_t>(nm::field::NSynth::record_30); }
    Ref<nm::field::NSynth::main_bus_t> main_bus() const { return at<nm::field::NSynth::main_bus_t>(nm::field::NSynth::main_bus); }
    Ref<nm::field::NSynth::voice_count_t> voice_count() const { return at<nm::field::NSynth::voice_count_t>(nm::field::NSynth::voice_count); }
    Ref<nm::field::NSynth::output_rate_t> output_rate() const { return at<nm::field::NSynth::output_rate_t>(nm::field::NSynth::output_rate); }
    Ref<nm::field::NSynth::max_out_samples_t> max_out_samples() const { return at<nm::field::NSynth::max_out_samples_t>(nm::field::NSynth::max_out_samples); }
    Ref<nm::field::NSynth::output_buffer_t> output_buffer() const { return at<nm::field::NSynth::output_buffer_t>(nm::field::NSynth::output_buffer); }
    Ref<nm::field::NSynth::first_frame_t> first_frame() const { return at<nm::field::NSynth::first_frame_t>(nm::field::NSynth::first_frame); }
    Ref<nm::field::NSynth::head_28_t> head_28() const { return at<nm::field::NSynth::head_28_t>(nm::field::NSynth::head_28); }
    Ref<nm::field::NSynth::tail_3c_t> tail_3c() const { return at<nm::field::NSynth::tail_3c_t>(nm::field::NSynth::tail_3c); }
    Ref<nm::field::NSynth::main_bus_30_t> main_bus_30() const { return at<nm::field::NSynth::main_bus_30_t>(nm::field::NSynth::main_bus_30); }
};

// OSDevMgrView -- libultra device manager record (thread, command / event / access queues, DMA functions).
struct OSDevMgrView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSDevMgrView from(u32 addr) { return OSDevMgrView(addr); }
    static inline OSDevMgrView from(P<void> p) { return OSDevMgrView(p.a); }
    template <class T> static inline OSDevMgrView from(P<T> p) { return OSDevMgrView(p.a); }
    Ref<nm::field::OSDevMgr::active_t> active() const { return at<nm::field::OSDevMgr::active_t>(nm::field::OSDevMgr::active); }
    Ref<nm::field::OSDevMgr::thread_t> thread() const { return at<nm::field::OSDevMgr::thread_t>(nm::field::OSDevMgr::thread); }
    Ref<nm::field::OSDevMgr::command_queue_t> command_queue() const { return at<nm::field::OSDevMgr::command_queue_t>(nm::field::OSDevMgr::command_queue); }
    Ref<nm::field::OSDevMgr::event_queue_t> event_queue() const { return at<nm::field::OSDevMgr::event_queue_t>(nm::field::OSDevMgr::event_queue); }
    Ref<nm::field::OSDevMgr::access_queue_t> access_queue() const { return at<nm::field::OSDevMgr::access_queue_t>(nm::field::OSDevMgr::access_queue); }
    Ref<nm::field::OSDevMgr::dma_t> dma() const { return at<nm::field::OSDevMgr::dma_t>(nm::field::OSDevMgr::dma); }
    Ref<nm::field::OSDevMgr::edma_t> edma() const { return at<nm::field::OSDevMgr::edma_t>(nm::field::OSDevMgr::edma); }
};

// OSPackIdView -- Controller Pak ID block (serial numbers, device id, bank count, version, checksums).
struct OSPackIdView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSPackIdView from(u32 addr) { return OSPackIdView(addr); }
    static inline OSPackIdView from(P<void> p) { return OSPackIdView(p.a); }
    template <class T> static inline OSPackIdView from(P<T> p) { return OSPackIdView(p.a); }
    Ref<nm::field::OSPackId::repaired_t> repaired() const { return at<nm::field::OSPackId::repaired_t>(nm::field::OSPackId::repaired); }
    Ref<nm::field::OSPackId::random_t> random() const { return at<nm::field::OSPackId::random_t>(nm::field::OSPackId::random); }
    Ref<nm::field::OSPackId::serial_mid_high_t> serial_mid_high() const { return at<nm::field::OSPackId::serial_mid_high_t>(nm::field::OSPackId::serial_mid_high); }
    Ref<nm::field::OSPackId::serial_mid_low_t> serial_mid_low() const { return at<nm::field::OSPackId::serial_mid_low_t>(nm::field::OSPackId::serial_mid_low); }
    Ref<nm::field::OSPackId::serial_low_high_t> serial_low_high() const { return at<nm::field::OSPackId::serial_low_high_t>(nm::field::OSPackId::serial_low_high); }
    Ref<nm::field::OSPackId::serial_low_low_t> serial_low_low() const { return at<nm::field::OSPackId::serial_low_low_t>(nm::field::OSPackId::serial_low_low); }
    Ref<nm::field::OSPackId::device_id_t> device_id() const { return at<nm::field::OSPackId::device_id_t>(nm::field::OSPackId::device_id); }
    Ref<nm::field::OSPackId::banks_t> banks() const { return at<nm::field::OSPackId::banks_t>(nm::field::OSPackId::banks); }
    Ref<nm::field::OSPackId::version_t> version() const { return at<nm::field::OSPackId::version_t>(nm::field::OSPackId::version); }
    Ref<nm::field::OSPackId::checksum_t> checksum() const { return at<nm::field::OSPackId::checksum_t>(nm::field::OSPackId::checksum); }
    Ref<nm::field::OSPackId::inverted_checksum_t> inverted_checksum() const { return at<nm::field::OSPackId::inverted_checksum_t>(nm::field::OSPackId::inverted_checksum); }
};

// OSPfsView -- Controller Pak file-system handle (status, queue, channel, label, directory and inode layout).
struct OSPfsView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSPfsView from(u32 addr) { return OSPfsView(addr); }
    static inline OSPfsView from(P<void> p) { return OSPfsView(p.a); }
    template <class T> static inline OSPfsView from(P<T> p) { return OSPfsView(p.a); }
    Ref<nm::field::OSPfs::status_t> status() const { return at<nm::field::OSPfs::status_t>(nm::field::OSPfs::status); }
    Ref<nm::field::OSPfs::queue_t> queue() const { return at<nm::field::OSPfs::queue_t>(nm::field::OSPfs::queue); }
    Ref<nm::field::OSPfs::channel_t> channel() const { return at<nm::field::OSPfs::channel_t>(nm::field::OSPfs::channel); }
    Ref<nm::field::OSPfs::id_t> id() const { return at<nm::field::OSPfs::id_t>(nm::field::OSPfs::id); }
    Ref<nm::field::OSPfs::label_t> label() const { return at<nm::field::OSPfs::label_t>(nm::field::OSPfs::label); }
    Ref<nm::field::OSPfs::version_t> version() const { return at<nm::field::OSPfs::version_t>(nm::field::OSPfs::version); }
    Ref<nm::field::OSPfs::dir_size_t> dir_size() const { return at<nm::field::OSPfs::dir_size_t>(nm::field::OSPfs::dir_size); }
    Ref<nm::field::OSPfs::inode_table_t> inode_table() const { return at<nm::field::OSPfs::inode_table_t>(nm::field::OSPfs::inode_table); }
    Ref<nm::field::OSPfs::minode_table_t> minode_table() const { return at<nm::field::OSPfs::minode_table_t>(nm::field::OSPfs::minode_table); }
    Ref<nm::field::OSPfs::dir_table_t> dir_table() const { return at<nm::field::OSPfs::dir_table_t>(nm::field::OSPfs::dir_table); }
    Ref<nm::field::OSPfs::inode_start_page_t> inode_start_page() const { return at<nm::field::OSPfs::inode_start_page_t>(nm::field::OSPfs::inode_start_page); }
    Ref<nm::field::OSPfs::banks_t> banks() const { return at<nm::field::OSPfs::banks_t>(nm::field::OSPfs::banks); }
    Ref<nm::field::OSPfs::activebank_t> activebank() const { return at<nm::field::OSPfs::activebank_t>(nm::field::OSPfs::activebank); }
};

// OSPiHandleView -- libultra peripheral-interface handle (bus timing, domain, base address, transfer info).
struct OSPiHandleView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSPiHandleView from(u32 addr) { return OSPiHandleView(addr); }
    static inline OSPiHandleView from(P<void> p) { return OSPiHandleView(p.a); }
    template <class T> static inline OSPiHandleView from(P<T> p) { return OSPiHandleView(p.a); }
    Ref<nm::field::OSPiHandle::next_t> next() const { return at<nm::field::OSPiHandle::next_t>(nm::field::OSPiHandle::next); }
    Ref<nm::field::OSPiHandle::type_t> type() const { return at<nm::field::OSPiHandle::type_t>(nm::field::OSPiHandle::type); }
    Ref<nm::field::OSPiHandle::latency_t> latency() const { return at<nm::field::OSPiHandle::latency_t>(nm::field::OSPiHandle::latency); }
    Ref<nm::field::OSPiHandle::page_size_t> page_size() const { return at<nm::field::OSPiHandle::page_size_t>(nm::field::OSPiHandle::page_size); }
    Ref<nm::field::OSPiHandle::release_duration_t> release_duration() const { return at<nm::field::OSPiHandle::release_duration_t>(nm::field::OSPiHandle::release_duration); }
    Ref<nm::field::OSPiHandle::pulse_width_t> pulse_width() const { return at<nm::field::OSPiHandle::pulse_width_t>(nm::field::OSPiHandle::pulse_width); }
    Ref<nm::field::OSPiHandle::domain_t> domain() const { return at<nm::field::OSPiHandle::domain_t>(nm::field::OSPiHandle::domain); }
    Ref<nm::field::OSPiHandle::base_address_t> base_address() const { return at<nm::field::OSPiHandle::base_address_t>(nm::field::OSPiHandle::base_address); }
    Ref<nm::field::OSPiHandle::transfer_count_t> transfer_count() const { return at<nm::field::OSPiHandle::transfer_count_t>(nm::field::OSPiHandle::transfer_count); }
    Ref<nm::field::OSPiHandle::cmd_kind_t> cmd_kind() const { return at<nm::field::OSPiHandle::cmd_kind_t>(nm::field::OSPiHandle::cmd_kind); }
    Ref<nm::field::OSPiHandle::cmd_index_t> cmd_index() const { return at<nm::field::OSPiHandle::cmd_index_t>(nm::field::OSPiHandle::cmd_index); }
    Ref<nm::field::OSPiHandle::status_t> status() const { return at<nm::field::OSPiHandle::status_t>(nm::field::OSPiHandle::status); }
    Ref<nm::field::OSPiHandle::transfer_domain_t> transfer_domain() const { return at<nm::field::OSPiHandle::transfer_domain_t>(nm::field::OSPiHandle::transfer_domain); }
};

// OSTimerView -- libultra timer list node (interval, remaining value, message queue and message).
struct OSTimerView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSTimerView from(u32 addr) { return OSTimerView(addr); }
    static inline OSTimerView from(P<void> p) { return OSTimerView(p.a); }
    template <class T> static inline OSTimerView from(P<T> p) { return OSTimerView(p.a); }
    Ref<nm::field::OSTimer::next_t> next() const { return at<nm::field::OSTimer::next_t>(nm::field::OSTimer::next); }
    Ref<nm::field::OSTimer::prev_t> prev() const { return at<nm::field::OSTimer::prev_t>(nm::field::OSTimer::prev); }
    Ref<nm::field::OSTimer::interval_high_t> interval_high() const { return at<nm::field::OSTimer::interval_high_t>(nm::field::OSTimer::interval_high); }
    Ref<nm::field::OSTimer::interval_low_t> interval_low() const { return at<nm::field::OSTimer::interval_low_t>(nm::field::OSTimer::interval_low); }
    Ref<nm::field::OSTimer::value_high_t> value_high() const { return at<nm::field::OSTimer::value_high_t>(nm::field::OSTimer::value_high); }
    Ref<nm::field::OSTimer::value_low_t> value_low() const { return at<nm::field::OSTimer::value_low_t>(nm::field::OSTimer::value_low); }
    Ref<nm::field::OSTimer::queue_t> queue() const { return at<nm::field::OSTimer::queue_t>(nm::field::OSTimer::queue); }
    Ref<nm::field::OSTimer::message_t> message() const { return at<nm::field::OSTimer::message_t>(nm::field::OSTimer::message); }
};

// OSViContextView -- libultra video-interface context (state, retrace count, framebuffer, mode, scaling).
struct OSViContextView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSViContextView from(u32 addr) { return OSViContextView(addr); }
    static inline OSViContextView from(P<void> p) { return OSViContextView(p.a); }
    template <class T> static inline OSViContextView from(P<T> p) { return OSViContextView(p.a); }
    Ref<nm::field::OSViContext::state_t> state() const { return at<nm::field::OSViContext::state_t>(nm::field::OSViContext::state); }
    Ref<nm::field::OSViContext::retrace_count_t> retrace_count() const { return at<nm::field::OSViContext::retrace_count_t>(nm::field::OSViContext::retrace_count); }
    Ref<nm::field::OSViContext::frame_buffer_t> frame_buffer() const { return at<nm::field::OSViContext::frame_buffer_t>(nm::field::OSViContext::frame_buffer); }
    Ref<nm::field::OSViContext::mode_t> mode() const { return at<nm::field::OSViContext::mode_t>(nm::field::OSViContext::mode); }
    Ref<nm::field::OSViContext::control_t> control() const { return at<nm::field::OSViContext::control_t>(nm::field::OSViContext::control); }
    Ref<nm::field::OSViContext::message_queue_t> message_queue() const { return at<nm::field::OSViContext::message_queue_t>(nm::field::OSViContext::message_queue); }
    Ref<nm::field::OSViContext::message_t> message() const { return at<nm::field::OSViContext::message_t>(nm::field::OSViContext::message); }
    Ref<nm::field::OSViContext::x_factor_t> x_factor() const { return at<nm::field::OSViContext::x_factor_t>(nm::field::OSViContext::x_factor); }
    Ref<nm::field::OSViContext::x_offset_t> x_offset() const { return at<nm::field::OSViContext::x_offset_t>(nm::field::OSViContext::x_offset); }
    Ref<nm::field::OSViContext::x_scale_t> x_scale() const { return at<nm::field::OSViContext::x_scale_t>(nm::field::OSViContext::x_scale); }
    Ref<nm::field::OSViContext::y_factor_t> y_factor() const { return at<nm::field::OSViContext::y_factor_t>(nm::field::OSViContext::y_factor); }
    Ref<nm::field::OSViContext::y_offset_t> y_offset() const { return at<nm::field::OSViContext::y_offset_t>(nm::field::OSViContext::y_offset); }
    Ref<nm::field::OSViContext::y_scale_t> y_scale() const { return at<nm::field::OSViContext::y_scale_t>(nm::field::OSViContext::y_scale); }
};

// OSViModeView -- libultra video mode descriptor (type plus common and per-field register values).
struct OSViModeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSViModeView from(u32 addr) { return OSViModeView(addr); }
    static inline OSViModeView from(P<void> p) { return OSViModeView(p.a); }
    template <class T> static inline OSViModeView from(P<T> p) { return OSViModeView(p.a); }
    Ref<nm::field::OSViMode::type_t> type() const { return at<nm::field::OSViMode::type_t>(nm::field::OSViMode::type); }
    Ref<nm::field::OSViMode::control_t> control() const { return at<nm::field::OSViMode::control_t>(nm::field::OSViMode::control); }
    Ref<nm::field::OSViMode::width_t> width() const { return at<nm::field::OSViMode::width_t>(nm::field::OSViMode::width); }
    Ref<nm::field::OSViMode::burst_t> burst() const { return at<nm::field::OSViMode::burst_t>(nm::field::OSViMode::burst); }
    Ref<nm::field::OSViMode::v_sync_t> v_sync() const { return at<nm::field::OSViMode::v_sync_t>(nm::field::OSViMode::v_sync); }
    Ref<nm::field::OSViMode::h_sync_t> h_sync() const { return at<nm::field::OSViMode::h_sync_t>(nm::field::OSViMode::h_sync); }
    Ref<nm::field::OSViMode::leap_t> leap() const { return at<nm::field::OSViMode::leap_t>(nm::field::OSViMode::leap); }
    Ref<nm::field::OSViMode::h_start_t> h_start() const { return at<nm::field::OSViMode::h_start_t>(nm::field::OSViMode::h_start); }
    Ref<nm::field::OSViMode::x_scale_t> x_scale() const { return at<nm::field::OSViMode::x_scale_t>(nm::field::OSViMode::x_scale); }
    Ref<nm::field::OSViMode::v_current_t> v_current() const { return at<nm::field::OSViMode::v_current_t>(nm::field::OSViMode::v_current); }
    Ref<nm::field::OSViMode::origin_t> origin() const { return at<nm::field::OSViMode::origin_t>(nm::field::OSViMode::origin); }
    Ref<nm::field::OSViMode::y_scale_t> y_scale() const { return at<nm::field::OSViMode::y_scale_t>(nm::field::OSViMode::y_scale); }
    Ref<nm::field::OSViMode::v_start_t> v_start() const { return at<nm::field::OSViMode::v_start_t>(nm::field::OSViMode::v_start); }
    Ref<nm::field::OSViMode::v_burst_t> v_burst() const { return at<nm::field::OSViMode::v_burst_t>(nm::field::OSViMode::v_burst); }
    Ref<nm::field::OSViMode::v_intr_t> v_intr() const { return at<nm::field::OSViMode::v_intr_t>(nm::field::OSViMode::v_intr); }
};

// ObjectShapeView -- Placement record for an object shape (holder, kind, position, three angles).
struct ObjectShapeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ObjectShapeView from(u32 addr) { return ObjectShapeView(addr); }
    static inline ObjectShapeView from(P<void> p) { return ObjectShapeView(p.a); }
    template <class T> static inline ObjectShapeView from(P<T> p) { return ObjectShapeView(p.a); }
    Ref<nm::field::ObjectShape::done_t> done() const { return at<nm::field::ObjectShape::done_t>(nm::field::ObjectShape::done); }
    Ref<nm::field::ObjectShape::kind_entry_t> kind_entry() const { return at<nm::field::ObjectShape::kind_entry_t>(nm::field::ObjectShape::kind_entry); }
    Ref<nm::field::ObjectShape::holder_t> holder() const { return at<nm::field::ObjectShape::holder_t>(nm::field::ObjectShape::holder); }
    Ref<nm::field::ObjectShape::kind_t> kind() const { return at<nm::field::ObjectShape::kind_t>(nm::field::ObjectShape::kind); }
    Ref<nm::field::ObjectShape::x_t> x() const { return at<nm::field::ObjectShape::x_t>(nm::field::ObjectShape::x); }
    Ref<nm::field::ObjectShape::y_t> y() const { return at<nm::field::ObjectShape::y_t>(nm::field::ObjectShape::y); }
    Ref<nm::field::ObjectShape::z_t> z() const { return at<nm::field::ObjectShape::z_t>(nm::field::ObjectShape::z); }
    Ref<nm::field::ObjectShape::angle_1_t> angle_1() const { return at<nm::field::ObjectShape::angle_1_t>(nm::field::ObjectShape::angle_1); }
    Ref<nm::field::ObjectShape::angle_2_t> angle_2() const { return at<nm::field::ObjectShape::angle_2_t>(nm::field::ObjectShape::angle_2); }
    Ref<nm::field::ObjectShape::angle_3_t> angle_3() const { return at<nm::field::ObjectShape::angle_3_t>(nm::field::ObjectShape::angle_3); }
};

// PageEntryView -- Menu page entry: pointer to its row definitions and their count.
struct PageEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PageEntryView from(u32 addr) { return PageEntryView(addr); }
    static inline PageEntryView from(P<void> p) { return PageEntryView(p.a); }
    template <class T> static inline PageEntryView from(P<T> p) { return PageEntryView(p.a); }
    Ref<nm::field::PageEntry::defs_t> defs() const { return at<nm::field::PageEntry::defs_t>(nm::field::PageEntry::defs); }
    Ref<nm::field::PageEntry::count_t> count() const { return at<nm::field::PageEntry::count_t>(nm::field::PageEntry::count); }
};

// ParticleEmitterView -- Particle emitter settings (rate, spread, position).
struct ParticleEmitterView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ParticleEmitterView from(u32 addr) { return ParticleEmitterView(addr); }
    static inline ParticleEmitterView from(P<void> p) { return ParticleEmitterView(p.a); }
    template <class T> static inline ParticleEmitterView from(P<T> p) { return ParticleEmitterView(p.a); }
    Ref<nm::field::ParticleEmitter::every_t> every() const { return at<nm::field::ParticleEmitter::every_t>(nm::field::ParticleEmitter::every); }
    Ref<nm::field::ParticleEmitter::spread_t> spread() const { return at<nm::field::ParticleEmitter::spread_t>(nm::field::ParticleEmitter::spread); }
    Ref<nm::field::ParticleEmitter::x_t> x() const { return at<nm::field::ParticleEmitter::x_t>(nm::field::ParticleEmitter::x); }
    Ref<nm::field::ParticleEmitter::y_t> y() const { return at<nm::field::ParticleEmitter::y_t>(nm::field::ParticleEmitter::y); }
    Ref<nm::field::ParticleEmitter::z_t> z() const { return at<nm::field::ParticleEmitter::z_t>(nm::field::ParticleEmitter::z); }
};

// PftView -- Internal printf formatting state (value, digit counts, precision, width, flags, qualifier).
struct PftView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PftView from(u32 addr) { return PftView(addr); }
    static inline PftView from(P<void> p) { return PftView(p.a); }
    template <class T> static inline PftView from(P<T> p) { return PftView(p.a); }
    Ref<nm::field::Pft::value_t> value() const { return at<nm::field::Pft::value_t>(nm::field::Pft::value); }
    Ref<nm::field::Pft::value_low_t> value_low() const { return at<nm::field::Pft::value_low_t>(nm::field::Pft::value_low); }
    Ref<nm::field::Pft::s_t> s() const { return at<nm::field::Pft::s_t>(nm::field::Pft::s); }
    Ref<nm::field::Pft::n0_t> n0() const { return at<nm::field::Pft::n0_t>(nm::field::Pft::n0); }
    Ref<nm::field::Pft::nz0_t> nz0() const { return at<nm::field::Pft::nz0_t>(nm::field::Pft::nz0); }
    Ref<nm::field::Pft::n1_t> n1() const { return at<nm::field::Pft::n1_t>(nm::field::Pft::n1); }
    Ref<nm::field::Pft::nz1_t> nz1() const { return at<nm::field::Pft::nz1_t>(nm::field::Pft::nz1); }
    Ref<nm::field::Pft::n2_t> n2() const { return at<nm::field::Pft::n2_t>(nm::field::Pft::n2); }
    Ref<nm::field::Pft::nz2_t> nz2() const { return at<nm::field::Pft::nz2_t>(nm::field::Pft::nz2); }
    Ref<nm::field::Pft::precision_t> precision() const { return at<nm::field::Pft::precision_t>(nm::field::Pft::precision); }
    Ref<nm::field::Pft::width_t> width() const { return at<nm::field::Pft::width_t>(nm::field::Pft::width); }
    Ref<nm::field::Pft::nchar_t> nchar() const { return at<nm::field::Pft::nchar_t>(nm::field::Pft::nchar); }
    Ref<nm::field::Pft::flags_t> flags() const { return at<nm::field::Pft::flags_t>(nm::field::Pft::flags); }
    Ref<nm::field::Pft::qualifier_t> qualifier() const { return at<nm::field::Pft::qualifier_t>(nm::field::Pft::qualifier); }
    Ref<nm::field::Pft::word_6_t> word_6() const { return at<nm::field::Pft::word_6_t>(nm::field::Pft::word_6); }
};

// PictureFileView -- Picture file header (width, height, bit depth, colour count, palette).
struct PictureFileView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PictureFileView from(u32 addr) { return PictureFileView(addr); }
    static inline PictureFileView from(P<void> p) { return PictureFileView(p.a); }
    template <class T> static inline PictureFileView from(P<T> p) { return PictureFileView(p.a); }
    Ref<nm::field::PictureFile::width_t> width() const { return at<nm::field::PictureFile::width_t>(nm::field::PictureFile::width); }
    Ref<nm::field::PictureFile::height_t> height() const { return at<nm::field::PictureFile::height_t>(nm::field::PictureFile::height); }
    Ref<nm::field::PictureFile::bits_t> bits() const { return at<nm::field::PictureFile::bits_t>(nm::field::PictureFile::bits); }
    Ref<nm::field::PictureFile::colour_count_t> colour_count() const { return at<nm::field::PictureFile::colour_count_t>(nm::field::PictureFile::colour_count); }
    Ref<nm::field::PictureFile::palette_t> palette() const { return at<nm::field::PictureFile::palette_t>(nm::field::PictureFile::palette); }
};

// PictureHandleView -- Loaded picture handle (picture and palette pointers).
struct PictureHandleView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PictureHandleView from(u32 addr) { return PictureHandleView(addr); }
    static inline PictureHandleView from(P<void> p) { return PictureHandleView(p.a); }
    template <class T> static inline PictureHandleView from(P<T> p) { return PictureHandleView(p.a); }
    Ref<nm::field::PictureHandle::picture_t> picture() const { return at<nm::field::PictureHandle::picture_t>(nm::field::PictureHandle::picture); }
    Ref<nm::field::PictureHandle::palette_t> palette() const { return at<nm::field::PictureHandle::palette_t>(nm::field::PictureHandle::palette); }
};

// PlacementView -- Position plus three angles, with alternate integer / float typed overlays of the same slots.
struct PlacementView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PlacementView from(u32 addr) { return PlacementView(addr); }
    static inline PlacementView from(P<void> p) { return PlacementView(p.a); }
    template <class T> static inline PlacementView from(P<T> p) { return PlacementView(p.a); }
    nm::HybridNativeCell<nm::field::Placement::x_t> x() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Placement::x), a + nm::field::Placement::x };
    }
    nm::HybridNativeCell<nm::field::Placement::y_t> y() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Placement::y), a + nm::field::Placement::y };
    }
    nm::HybridNativeCell<nm::field::Placement::z_t> z() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Placement::z), a + nm::field::Placement::z };
    }
    nm::HybridNativeCell<nm::field::Placement::angle_c_t> angle_c() const noexcept {
        return { nm::state::native_s32_angle_ptr(a + nm::field::Placement::angle_c), a + nm::field::Placement::angle_c };
    }
    nm::HybridNativeCell<nm::field::Placement::angle_10_t> angle_10() const noexcept {
        return { nm::state::native_s32_angle_ptr(a + nm::field::Placement::angle_10), a + nm::field::Placement::angle_10 };
    }
    nm::HybridNativeCell<nm::field::Placement::angle_14_t> angle_14() const noexcept {
        return { nm::state::native_s32_angle_ptr(a + nm::field::Placement::angle_14), a + nm::field::Placement::angle_14 };
    }
    nm::HybridNativeBitCastCell<nm::field::Placement::word_18_t, s32> word_18() const noexcept {
        return { nm::state::native_s32_angle_ptr(a + nm::field::Placement::word_18), a + nm::field::Placement::word_18 };
    }
    nm::HybridNativeCell<nm::field::Placement::word_18_i_t> word_18_i() const noexcept {
        return { nm::state::native_s32_angle_ptr(a + nm::field::Placement::word_18_i), a + nm::field::Placement::word_18_i };
    }
    nm::HybridNativeBitCastCell<nm::field::Placement::x_i_t, f32> x_i() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Placement::x_i), a + nm::field::Placement::x_i };
    }
    nm::HybridNativeBitCastCell<nm::field::Placement::y_i_t, f32> y_i() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Placement::y_i), a + nm::field::Placement::y_i };
    }
    nm::HybridNativeBitCastCell<nm::field::Placement::z_i_t, f32> z_i() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Placement::z_i), a + nm::field::Placement::z_i };
    }
    nm::HybridNativeBitCastCell<nm::field::Placement::angle_c_f_t, s32> angle_c_f() const noexcept {
        return { nm::state::native_s32_angle_ptr(a + nm::field::Placement::angle_c_f), a + nm::field::Placement::angle_c_f };
    }
};

// PoseMeshView -- Posed mesh such as a hand pose: counts, points, commands and pool.
struct PoseMeshView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PoseMeshView from(u32 addr) { return PoseMeshView(addr); }
    static inline PoseMeshView from(P<void> p) { return PoseMeshView(p.a); }
    template <class T> static inline PoseMeshView from(P<T> p) { return PoseMeshView(p.a); }
    Ref<nm::field::PoseMesh::loaded_t> loaded() const { return at<nm::field::PoseMesh::loaded_t>(nm::field::PoseMesh::loaded); }
    Ref<nm::field::PoseMesh::triangle_count_t> triangle_count() const { return at<nm::field::PoseMesh::triangle_count_t>(nm::field::PoseMesh::triangle_count); }
    Ref<nm::field::PoseMesh::point_count_t> point_count() const { return at<nm::field::PoseMesh::point_count_t>(nm::field::PoseMesh::point_count); }
    Ref<nm::field::PoseMesh::points_t> points() const { return at<nm::field::PoseMesh::points_t>(nm::field::PoseMesh::points); }
    Ref<nm::field::PoseMesh::commands_t> commands() const { return at<nm::field::PoseMesh::commands_t>(nm::field::PoseMesh::commands); }
    Ref<nm::field::PoseMesh::pool_t> pool() const { return at<nm::field::PoseMesh::pool_t>(nm::field::PoseMesh::pool); }
};

// RopePushView -- Ring-rope push state (kind, frames, current and target offsets, per-frame step).
struct RopePushView : ViewBase {
    nm::native_data::RopePush* rec_;
    inline RopePushView() noexcept : ViewBase(0u), rec_(&nm::state::rope_push_ref(0u)) {}
    RopePushView(const RopePushView&) noexcept = default;
    RopePushView(RopePushView&&) noexcept = default;
    RopePushView& operator=(const RopePushView&) noexcept = default;
    RopePushView& operator=(RopePushView&&) noexcept = default;
    template <class X>
        requires (!std::is_base_of_v<RopePushView, std::remove_cvref_t<X>> && std::is_constructible_v<ViewBase, X>)
    explicit(!std::is_convertible_v<X, ViewBase>)
    inline RopePushView(X&& x) noexcept : ViewBase(std::forward<X>(x)), rec_(&nm::state::rope_push_ref(a)) {}
    static inline RopePushView from(u32 addr) noexcept { return RopePushView(addr); }
    static inline RopePushView from(P<void> p) noexcept { return RopePushView(p.a); }
    template <class T> static inline RopePushView from(P<T> p) noexcept { return RopePushView(p.a); }
    // Phase C: RopePush (12 records at 0x80084410..0x800845EF) lives 100% in native host memory.
    nm::Cell<nm::field::RopePush::kind_t, nm::CellMode::Native> kind() const noexcept {
        return nm::Cell<nm::field::RopePush::kind_t, nm::CellMode::Native>(&rec_->kind);
    }
    nm::Cell<nm::field::RopePush::frames_t, nm::CellMode::Native> frames() const noexcept {
        return nm::Cell<nm::field::RopePush::frames_t, nm::CellMode::Native>(&rec_->frames);
    }
    nm::Cell<nm::field::RopePush::place_t, nm::CellMode::Native> place() const noexcept {
        return nm::Cell<nm::field::RopePush::place_t, nm::CellMode::Native>(&rec_->place);
    }
    nm::Cell<nm::field::RopePush::current_y_t, nm::CellMode::Native> current_y() const noexcept {
        return nm::Cell<nm::field::RopePush::current_y_t, nm::CellMode::Native>(&rec_->current_y);
    }
    nm::Cell<nm::field::RopePush::current_z_t, nm::CellMode::Native> current_z() const noexcept {
        return nm::Cell<nm::field::RopePush::current_z_t, nm::CellMode::Native>(&rec_->current_z);
    }
    nm::Cell<nm::field::RopePush::target_y_t, nm::CellMode::Native> target_y() const noexcept {
        return nm::Cell<nm::field::RopePush::target_y_t, nm::CellMode::Native>(&rec_->target_y);
    }
    nm::Cell<nm::field::RopePush::target_z_t, nm::CellMode::Native> target_z() const noexcept {
        return nm::Cell<nm::field::RopePush::target_z_t, nm::CellMode::Native>(&rec_->target_z);
    }
    nm::Cell<nm::field::RopePush::step_y_t, nm::CellMode::Native> step_y() const noexcept {
        return nm::Cell<nm::field::RopePush::step_y_t, nm::CellMode::Native>(&rec_->step_y);
    }
    nm::Cell<nm::field::RopePush::step_z_t, nm::CellMode::Native> step_z() const noexcept {
        return nm::Cell<nm::field::RopePush::step_z_t, nm::CellMode::Native>(&rec_->step_z);
    }
    nm::BitCastCell<nm::field::RopePush::place_f_t, nm::field::RopePush::place_t> place_f() const noexcept {
        return nm::BitCastCell<nm::field::RopePush::place_f_t, nm::field::RopePush::place_t>(&rec_->place);
    }
};

// RosterRecordView -- Roster entry: name, short name, nickname, packed looks, weight and video.
struct RosterRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr RosterRecordView from(u32 addr) { return RosterRecordView(addr); }
    static inline RosterRecordView from(P<void> p) { return RosterRecordView(p.a); }
    template <class T> static inline RosterRecordView from(P<T> p) { return RosterRecordView(p.a); }
    Ref<nm::field::RosterRecord::name_t> name() const { return at<nm::field::RosterRecord::name_t>(nm::field::RosterRecord::name); }
    Ref<nm::field::RosterRecord::short_name_t> short_name() const { return at<nm::field::RosterRecord::short_name_t>(nm::field::RosterRecord::short_name); }
    Ref<nm::field::RosterRecord::nickname_t> nickname() const { return at<nm::field::RosterRecord::nickname_t>(nm::field::RosterRecord::nickname); }
    Ref<nm::field::RosterRecord::packed_looks_t> packed_looks() const { return at<nm::field::RosterRecord::packed_looks_t>(nm::field::RosterRecord::packed_looks); }
    Ref<nm::field::RosterRecord::weight_t> weight() const { return at<nm::field::RosterRecord::weight_t>(nm::field::RosterRecord::weight); }
    Ref<nm::field::RosterRecord::video_t> video() const { return at<nm::field::RosterRecord::video_t>(nm::field::RosterRecord::video); }
};

// RowObjectView -- Pooled menu-row scene object: embedded bone plus an in-use flag.
struct RowObjectView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr RowObjectView from(u32 addr) { return RowObjectView(addr); }
    static inline RowObjectView from(P<void> p) { return RowObjectView(p.a); }
    template <class T> static inline RowObjectView from(P<T> p) { return RowObjectView(p.a); }
    Ref<nm::field::RowObject::bone_parent_t> bone_parent() const { return at<nm::field::RowObject::bone_parent_t>(nm::field::RowObject::bone_parent); }
    Ref<nm::field::RowObject::bone_next_t> bone_next() const { return at<nm::field::RowObject::bone_next_t>(nm::field::RowObject::bone_next); }
    Ref<nm::field::RowObject::bone_vertices_t> bone_vertices() const { return at<nm::field::RowObject::bone_vertices_t>(nm::field::RowObject::bone_vertices); }
    Ref<nm::field::RowObject::bone_display_list_t> bone_display_list() const { return at<nm::field::RowObject::bone_display_list_t>(nm::field::RowObject::bone_display_list); }
    Ref<nm::field::RowObject::bone_draw_object_t> bone_draw_object() const { return at<nm::field::RowObject::bone_draw_object_t>(nm::field::RowObject::bone_draw_object); }
    Ref<nm::field::RowObject::bone_hidden_t> bone_hidden() const { return at<nm::field::RowObject::bone_hidden_t>(nm::field::RowObject::bone_hidden); }
    Ref<nm::field::RowObject::in_use_t> in_use() const { return at<nm::field::RowObject::in_use_t>(nm::field::RowObject::in_use); }
};

// RowStyleView -- Menu row style: point list, point count and layer.
struct RowStyleView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr RowStyleView from(u32 addr) { return RowStyleView(addr); }
    static inline RowStyleView from(P<void> p) { return RowStyleView(p.a); }
    template <class T> static inline RowStyleView from(P<T> p) { return RowStyleView(p.a); }
    Ref<nm::field::RowStyle::points_t> points() const { return at<nm::field::RowStyle::points_t>(nm::field::RowStyle::points); }
    Ref<nm::field::RowStyle::count_t> count() const { return at<nm::field::RowStyle::count_t>(nm::field::RowStyle::count); }
    Ref<nm::field::RowStyle::layer_t> layer() const { return at<nm::field::RowStyle::layer_t>(nm::field::RowStyle::layer); }
};

// RowStylePointView -- One point / rectangle of a menu row style.
// Array element: stride 0x8 bytes (8); operator[] steps to the n-th record.
struct RowStylePointView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x8u;
    template <class I> constexpr RowStylePointView operator[](I idx) const { return RowStylePointView(a + static_cast<u32>(idx) * kStride); }
    static constexpr RowStylePointView from(u32 addr) { return RowStylePointView(addr); }
    static inline RowStylePointView from(P<void> p) { return RowStylePointView(p.a); }
    template <class T> static inline RowStylePointView from(P<T> p) { return RowStylePointView(p.a); }
    Ref<nm::field::RowStylePoint::x_t> x() const { return at<nm::field::RowStylePoint::x_t>(nm::field::RowStylePoint::x); }
    Ref<nm::field::RowStylePoint::y_t> y() const { return at<nm::field::RowStylePoint::y_t>(nm::field::RowStylePoint::y); }
    Ref<nm::field::RowStylePoint::x2_t> x2() const { return at<nm::field::RowStylePoint::x2_t>(nm::field::RowStylePoint::x2); }
    Ref<nm::field::RowStylePoint::y2_t> y2() const { return at<nm::field::RowStylePoint::y2_t>(nm::field::RowStylePoint::y2); }
    Ref<nm::field::RowStylePoint::word_10_t> word_10() const { return at<nm::field::RowStylePoint::word_10_t>(nm::field::RowStylePoint::word_10); }
};

// SampleBankView -- Sound sample bank header (flags, instrument count, tables).
struct SampleBankView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SampleBankView from(u32 addr) { return SampleBankView(addr); }
    static inline SampleBankView from(P<void> p) { return SampleBankView(p.a); }
    template <class T> static inline SampleBankView from(P<T> p) { return SampleBankView(p.a); }
    Ref<nm::field::SampleBank::flags_t> flags() const { return at<nm::field::SampleBank::flags_t>(nm::field::SampleBank::flags); }
    Ref<nm::field::SampleBank::instrument_count_t> instrument_count() const { return at<nm::field::SampleBank::instrument_count_t>(nm::field::SampleBank::instrument_count); }
    Ref<nm::field::SampleBank::table_24_t> table_24() const { return at<nm::field::SampleBank::table_24_t>(nm::field::SampleBank::table_24); }
    Ref<nm::field::SampleBank::word_28_t> word_28() const { return at<nm::field::SampleBank::word_28_t>(nm::field::SampleBank::word_28); }
    Ref<nm::field::SampleBank::table_2c_t> table_2c() const { return at<nm::field::SampleBank::table_2c_t>(nm::field::SampleBank::table_2c); }
};

// SaveImageView -- Complete save-data image: edited superstars and movesets, options, button layouts, money, story progress and rule presets.
// This is the block written to and read from the cartridge save memory.
struct SaveImageView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SaveImageView from(u32 addr) { return SaveImageView(addr); }
    static inline SaveImageView from(P<void> p) { return SaveImageView(p.a); }
    template <class T> static inline SaveImageView from(P<T> p) { return SaveImageView(p.a); }
    Ref<nm::field::SaveImage::edit_record_t> edit_record() const { return at<nm::field::SaveImage::edit_record_t>(nm::field::SaveImage::edit_record); }
    Ref<nm::field::SaveImage::edit_moveset_t> edit_moveset() const { return at<nm::field::SaveImage::edit_moveset_t>(nm::field::SaveImage::edit_moveset); }
    Ref<nm::field::SaveImage::options_packed_0_t> options_packed_0() const { return at<nm::field::SaveImage::options_packed_0_t>(nm::field::SaveImage::options_packed_0); }
    Ref<nm::field::SaveImage::options_packed_1_t> options_packed_1() const { return at<nm::field::SaveImage::options_packed_1_t>(nm::field::SaveImage::options_packed_1); }
    Ref<nm::field::SaveImage::options_packed_2_t> options_packed_2() const { return at<nm::field::SaveImage::options_packed_2_t>(nm::field::SaveImage::options_packed_2); }
    Ref<nm::field::SaveImage::button_layouts_t> button_layouts() const { return at<nm::field::SaveImage::button_layouts_t>(nm::field::SaveImage::button_layouts); }
    Ref<nm::field::SaveImage::settings_t> settings() const { return at<nm::field::SaveImage::settings_t>(nm::field::SaveImage::settings); }
    Ref<nm::field::SaveImage::byte_6b83_t> byte_6b83() const { return at<nm::field::SaveImage::byte_6b83_t>(nm::field::SaveImage::byte_6b83); }
    Ref<nm::field::SaveImage::money_t> money() const { return at<nm::field::SaveImage::money_t>(nm::field::SaveImage::money); }
    Ref<nm::field::SaveImage::remembered_choices_t> remembered_choices() const { return at<nm::field::SaveImage::remembered_choices_t>(nm::field::SaveImage::remembered_choices); }
    Ref<nm::field::SaveImage::story_in_progress_t> story_in_progress() const { return at<nm::field::SaveImage::story_in_progress_t>(nm::field::SaveImage::story_in_progress); }
    Ref<nm::field::SaveImage::rules_t> rules() const { return at<nm::field::SaveImage::rules_t>(nm::field::SaveImage::rules); }
    Ref<nm::field::SaveImage::preset_name_1_t> preset_name_1() const { return at<nm::field::SaveImage::preset_name_1_t>(nm::field::SaveImage::preset_name_1); }
    Ref<nm::field::SaveImage::preset_name_2_t> preset_name_2() const { return at<nm::field::SaveImage::preset_name_2_t>(nm::field::SaveImage::preset_name_2); }
    Ref<nm::field::SaveImage::presets_t> presets() const { return at<nm::field::SaveImage::presets_t>(nm::field::SaveImage::presets); }
    Ref<nm::field::SaveImage::preset_byte_0_t> preset_byte_0() const { return at<nm::field::SaveImage::preset_byte_0_t>(nm::field::SaveImage::preset_byte_0); }
    Ref<nm::field::SaveImage::preset_byte_1_t> preset_byte_1() const { return at<nm::field::SaveImage::preset_byte_1_t>(nm::field::SaveImage::preset_byte_1); }
    Ref<nm::field::SaveImage::preset_byte_2_t> preset_byte_2() const { return at<nm::field::SaveImage::preset_byte_2_t>(nm::field::SaveImage::preset_byte_2); }
    Ref<nm::field::SaveImage::story_t> story() const { return at<nm::field::SaveImage::story_t>(nm::field::SaveImage::story); }
    Ref<nm::field::SaveImage::saved_progress_kind_t> saved_progress_kind() const { return at<nm::field::SaveImage::saved_progress_kind_t>(nm::field::SaveImage::saved_progress_kind); }
    Ref<nm::field::SaveImage::progress_byte_2_t> progress_byte_2() const { return at<nm::field::SaveImage::progress_byte_2_t>(nm::field::SaveImage::progress_byte_2); }
    Ref<nm::field::SaveImage::entrant_count_less_1_t> entrant_count_less_1() const { return at<nm::field::SaveImage::entrant_count_less_1_t>(nm::field::SaveImage::entrant_count_less_1); }
    Ref<nm::field::SaveImage::titles_t> titles() const { return at<nm::field::SaveImage::titles_t>(nm::field::SaveImage::titles); }
};

// SceneActorView -- Wrestler actor used in menus and cut-scenes: placement, wanted / loaded superstar, costume, built looks and animation.
// Used wherever wrestlers appear outside a match: select screens, the editor, entrances and story scenes.
// Backed by native Tier2State::scene_actors[4] (dynamic heap 4 x 0x318) in HybridMirror mode
// (with RDRAM fallback for non-table addresses).
// Array element: stride 0x318 bytes (792); operator[] steps to the n-th record.
struct SceneActorView : ViewBase {
    NM_CACHED_VIEW_CTORS(SceneActorView, nm::native_data::SceneActor, nm::state::scene_actor_at(a))
    static constexpr u32 kStride = 0x318u;
    template <class I> inline SceneActorView operator[](I idx) const noexcept { return SceneActorView(a + static_cast<u32>(idx) * kStride); }
    nm::HybridNativeCell<nm::field::SceneActor::moveset_flags_t> moveset_flags() const noexcept {
        return { rec_ ? &rec_->moveset_flags : nullptr, a + nm::field::SceneActor::moveset_flags };
    }
    nm::HybridNativeCell<nm::field::SceneActor::move_flags_t> move_flags() const noexcept {
        return { rec_ ? &rec_->move_flags : nullptr, a + nm::field::SceneActor::move_flags };
    }
    nm::HybridNativeCell<nm::field::SceneActor::x_t> x() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::SceneActor::x };
    }
    nm::HybridNativeCell<nm::field::SceneActor::y_t> y() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::SceneActor::y };
    }
    nm::HybridNativeCell<nm::field::SceneActor::z_t> z() const noexcept {
        return { rec_ ? &rec_->z : nullptr, a + nm::field::SceneActor::z };
    }
    nm::HybridNativeBitCastCell<s32, f32> x_i() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::SceneActor::x };
    }
    nm::HybridNativeBitCastCell<s32, f32> y_i() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::SceneActor::y };
    }
    nm::HybridNativeBitCastCell<s32, f32> z_i() const noexcept {
        return { rec_ ? &rec_->z : nullptr, a + nm::field::SceneActor::z };
    }
    nm::HybridNativeCell<nm::field::SceneActor::facing_t> facing() const noexcept {
        return { rec_ ? &rec_->facing : nullptr, a + nm::field::SceneActor::facing };
    }
    nm::HybridNativeCell<nm::field::SceneActor::wanted_superstar_t> wanted_superstar() const noexcept {
        return { rec_ ? &rec_->wanted_superstar : nullptr, a + nm::field::SceneActor::wanted_superstar };
    }
    nm::HybridNativeCell<nm::field::SceneActor::loaded_superstar_t> loaded_superstar() const noexcept {
        return { rec_ ? &rec_->loaded_superstar : nullptr, a + nm::field::SceneActor::loaded_superstar };
    }
    nm::HybridNativeCell<nm::field::SceneActor::mode_value_268_t> mode_value_268() const noexcept {
        return { rec_ ? &rec_->mode_value_268 : nullptr, a + nm::field::SceneActor::mode_value_268 };
    }
    nm::HybridNativeCell<nm::field::SceneActor::item_flags_t> item_flags() const noexcept {
        return { rec_ ? &rec_->item_flags : nullptr, a + nm::field::SceneActor::item_flags };
    }
    nm::HybridNativeCell<nm::field::SceneActor::costume_t> costume() const noexcept {
        return { rec_ ? &rec_->costume : nullptr, a + nm::field::SceneActor::costume };
    }
    nm::HybridNativeCell<nm::field::SceneActor::mode_value_26e_t> mode_value_26e() const noexcept {
        return { rec_ ? &rec_->mode_value_26e : nullptr, a + nm::field::SceneActor::mode_value_26e };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::built_looks_t> built_looks() const noexcept {
        return { rec_ ? &rec_->built_looks : nullptr, a + nm::field::SceneActor::built_looks };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::built_weapon_t> built_weapon() const noexcept {
        return { rec_ ? &rec_->built_weapon : nullptr, a + nm::field::SceneActor::built_weapon };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::built_photo_t> built_photo() const noexcept {
        return { rec_ ? &rec_->built_photo : nullptr, a + nm::field::SceneActor::built_photo };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_looks_t> wanted_looks() const noexcept {
        return { rec_ ? &rec_->wanted_looks : nullptr, a + nm::field::SceneActor::wanted_looks };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_ring_attire_t> wanted_ring_attire() const noexcept {
        return { rec_ ? &rec_->wanted_ring_attire : nullptr, a + nm::field::SceneActor::wanted_ring_attire };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_ring_attire_colour_1_t> wanted_ring_attire_colour_1() const noexcept {
        return { rec_ ? &rec_->wanted_ring_attire_colour_1 : nullptr, a + nm::field::SceneActor::wanted_ring_attire_colour_1 };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_ring_attire_colour_2_t> wanted_ring_attire_colour_2() const noexcept {
        return { rec_ ? &rec_->wanted_ring_attire_colour_2 : nullptr, a + nm::field::SceneActor::wanted_ring_attire_colour_2 };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_upper_body_t> wanted_upper_body() const noexcept {
        return { rec_ ? &rec_->wanted_upper_body : nullptr, a + nm::field::SceneActor::wanted_upper_body };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_entrance_attire_t> wanted_entrance_attire() const noexcept {
        return { rec_ ? &rec_->wanted_entrance_attire : nullptr, a + nm::field::SceneActor::wanted_entrance_attire };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::weapon_t> weapon() const noexcept {
        return { rec_ ? &rec_->weapon : nullptr, a + nm::field::SceneActor::weapon };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_looks_3a_t> wanted_looks_3a() const noexcept {
        return { rec_ ? &rec_->wanted_looks_3a : nullptr, a + nm::field::SceneActor::wanted_looks_3a };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_looks_3b_t> wanted_looks_3b() const noexcept {
        return { rec_ ? &rec_->wanted_looks_3b : nullptr, a + nm::field::SceneActor::wanted_looks_3b };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_photo_t> wanted_photo() const noexcept {
        return { rec_ ? &rec_->wanted_photo : nullptr, a + nm::field::SceneActor::wanted_photo };
    }
    nm::HybridNativeCell<nm::field::SceneActor::built_size_t> built_size() const noexcept {
        return { rec_ ? &rec_->built_size : nullptr, a + nm::field::SceneActor::built_size };
    }
    nm::HybridNativeCell<nm::field::SceneActor::wanted_size_t> wanted_size() const noexcept {
        return { rec_ ? &rec_->wanted_size : nullptr, a + nm::field::SceneActor::wanted_size };
    }
    nm::HybridNativeCell<nm::field::SceneActor::animation_t> animation() const noexcept {
        return { rec_ ? &rec_->animation : nullptr, a + nm::field::SceneActor::animation };
    }
    nm::HybridNativeCell<nm::field::SceneActor::anim_file_t> anim_file() const noexcept {
        return { rec_ ? &rec_->anim_file : nullptr, a + nm::field::SceneActor::anim_file };
    }
    nm::HybridNativeCell<nm::field::SceneActor::frame_t> frame() const noexcept {
        return { rec_ ? &rec_->frame : nullptr, a + nm::field::SceneActor::frame };
    }
    nm::HybridNativeCell<nm::field::SceneActor::start_frame_t> start_frame() const noexcept {
        return { rec_ ? &rec_->start_frame : nullptr, a + nm::field::SceneActor::start_frame };
    }
    nm::HybridNativeCell<nm::field::SceneActor::length_t> length() const noexcept {
        return { rec_ ? &rec_->length : nullptr, a + nm::field::SceneActor::length };
    }
    nm::HybridNativeCell<nm::field::SceneActor::load_countdown_t> load_countdown() const noexcept {
        return { rec_ ? &rec_->load_countdown : nullptr, a + nm::field::SceneActor::load_countdown };
    }
    nm::HybridNativeCell<nm::field::SceneActor::wanted_animation_t> wanted_animation() const noexcept {
        return { rec_ ? &rec_->wanted_animation : nullptr, a + nm::field::SceneActor::wanted_animation };
    }
    nm::HybridNativeCell<nm::field::SceneActor::anim_change_t> anim_change() const noexcept {
        return { rec_ ? &rec_->anim_change : nullptr, a + nm::field::SceneActor::anim_change };
    }
    nm::HybridNativeCell<nm::field::SceneActor::last_file_t> last_file() const noexcept {
        return { rec_ ? &rec_->last_file : nullptr, a + nm::field::SceneActor::last_file };
    }
    nm::HybridNativeCell<nm::field::SceneActor::show_request_t> show_request() const noexcept {
        return { rec_ ? &rec_->show_request : nullptr, a + nm::field::SceneActor::show_request };
    }
    nm::HybridNativeCell<nm::field::SceneActor::draw_flags_t> draw_flags() const noexcept {
        return { rec_ ? &rec_->draw_flags : nullptr, a + nm::field::SceneActor::draw_flags };
    }
    nm::HybridNativeCell<nm::field::SceneActor::light_request_t> light_request() const noexcept {
        return { rec_ ? &rec_->light_request : nullptr, a + nm::field::SceneActor::light_request };
    }
    nm::HybridNativeCell<nm::field::SceneActor::light_310_t> light_310() const noexcept {
        return { rec_ ? &rec_->light_310 : nullptr, a + nm::field::SceneActor::light_310 };
    }
    nm::HybridNativeCell<nm::field::SceneActor::light_311_t> light_311() const noexcept {
        return { rec_ ? &rec_->light_311 : nullptr, a + nm::field::SceneActor::light_311 };
    }
    nm::HybridNativeCell<s16> light_dir_x() const noexcept {
        return { rec_ ? &rec_->light_dir_x : nullptr, a + 0x312u };
    }
    nm::HybridNativeCell<s16> light_dir_y() const noexcept {
        return { rec_ ? &rec_->light_dir_y : nullptr, a + 0x314u };
    }
    nm::HybridNativeCell<s16> light_dir_z() const noexcept {
        return { rec_ ? &rec_->light_dir_z : nullptr, a + 0x316u };
    }
    nm::HybridNativeCell<nm::field::SceneActor::move_slot_0_t> move_slot_0() const noexcept {
        return { rec_ ? &rec_->move_slot_0 : nullptr, a + nm::field::SceneActor::move_slot_0 };
    }
    nm::HybridNativeCell<nm::field::SceneActor::move_slot_1_t> move_slot_1() const noexcept {
        return { rec_ ? &rec_->move_slot_1 : nullptr, a + nm::field::SceneActor::move_slot_1 };
    }
    nm::HybridNativeCell<nm::field::SceneActor::move_slot_2_t> move_slot_2() const noexcept {
        return { rec_ ? &rec_->move_slot_2 : nullptr, a + nm::field::SceneActor::move_slot_2 };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_left_elbow_t> wanted_left_elbow() const noexcept {
        return { rec_ ? &rec_->wanted_left_elbow : nullptr, a + nm::field::SceneActor::wanted_left_elbow };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_left_elbow_colour_t> wanted_left_elbow_colour() const noexcept {
        return { rec_ ? &rec_->wanted_left_elbow_colour : nullptr, a + nm::field::SceneActor::wanted_left_elbow_colour };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_left_elbow_2_t> wanted_left_elbow_2() const noexcept {
        return { rec_ ? &rec_->wanted_left_elbow_2 : nullptr, a + nm::field::SceneActor::wanted_left_elbow_2 };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_right_elbow_t> wanted_right_elbow() const noexcept {
        return { rec_ ? &rec_->wanted_right_elbow : nullptr, a + nm::field::SceneActor::wanted_right_elbow };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_right_elbow_colour_t> wanted_right_elbow_colour() const noexcept {
        return { rec_ ? &rec_->wanted_right_elbow_colour : nullptr, a + nm::field::SceneActor::wanted_right_elbow_colour };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_right_elbow_2_t> wanted_right_elbow_2() const noexcept {
        return { rec_ ? &rec_->wanted_right_elbow_2 : nullptr, a + nm::field::SceneActor::wanted_right_elbow_2 };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_left_knee_t> wanted_left_knee() const noexcept {
        return { rec_ ? &rec_->wanted_left_knee : nullptr, a + nm::field::SceneActor::wanted_left_knee };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_left_knee_colour_t> wanted_left_knee_colour() const noexcept {
        return { rec_ ? &rec_->wanted_left_knee_colour : nullptr, a + nm::field::SceneActor::wanted_left_knee_colour };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_left_knee_2_t> wanted_left_knee_2() const noexcept {
        return { rec_ ? &rec_->wanted_left_knee_2 : nullptr, a + nm::field::SceneActor::wanted_left_knee_2 };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_right_knee_t> wanted_right_knee() const noexcept {
        return { rec_ ? &rec_->wanted_right_knee : nullptr, a + nm::field::SceneActor::wanted_right_knee };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_right_knee_colour_t> wanted_right_knee_colour() const noexcept {
        return { rec_ ? &rec_->wanted_right_knee_colour : nullptr, a + nm::field::SceneActor::wanted_right_knee_colour };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::wanted_right_knee_2_t> wanted_right_knee_2() const noexcept {
        return { rec_ ? &rec_->wanted_right_knee_2 : nullptr, a + nm::field::SceneActor::wanted_right_knee_2 };
    }
    nm::HybridMirrorCell<nm::field::SceneActor::byte_2ac_t> byte_2ac() const noexcept {
        return { rec_ ? &rec_->built_photo : nullptr, a + nm::field::SceneActor::byte_2ac };
    }
};

// ScenePlaceView -- Scene placement (x, y, z, facing).
struct ScenePlaceView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ScenePlaceView from(u32 addr) { return ScenePlaceView(addr); }
    static inline ScenePlaceView from(P<void> p) { return ScenePlaceView(p.a); }
    template <class T> static inline ScenePlaceView from(P<T> p) { return ScenePlaceView(p.a); }
    Ref<nm::field::ScenePlace::x_t> x() const { return at<nm::field::ScenePlace::x_t>(nm::field::ScenePlace::x); }
    Ref<nm::field::ScenePlace::y_t> y() const { return at<nm::field::ScenePlace::y_t>(nm::field::ScenePlace::y); }
    Ref<nm::field::ScenePlace::z_t> z() const { return at<nm::field::ScenePlace::z_t>(nm::field::ScenePlace::z); }
    Ref<nm::field::ScenePlace::facing_t> facing() const { return at<nm::field::ScenePlace::facing_t>(nm::field::ScenePlace::facing); }
};

// SharedFileView -- Reference-counted shared file entry (next, data, file id, users).
struct SharedFileView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SharedFileView from(u32 addr) { return SharedFileView(addr); }
    static inline SharedFileView from(P<void> p) { return SharedFileView(p.a); }
    template <class T> static inline SharedFileView from(P<T> p) { return SharedFileView(p.a); }
    Ref<nm::field::SharedFile::next_t> next() const { return at<nm::field::SharedFile::next_t>(nm::field::SharedFile::next); }
    Ref<nm::field::SharedFile::data_t> data() const { return at<nm::field::SharedFile::data_t>(nm::field::SharedFile::data); }
    Ref<nm::field::SharedFile::file_t> file() const { return at<nm::field::SharedFile::file_t>(nm::field::SharedFile::file); }
    Ref<nm::field::SharedFile::users_t> users() const { return at<nm::field::SharedFile::users_t>(nm::field::SharedFile::users); }
};

// SlotPairView -- Pair of slot numbers.
struct SlotPairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SlotPairView from(u32 addr) { return SlotPairView(addr); }
    static inline SlotPairView from(P<void> p) { return SlotPairView(p.a); }
    template <class T> static inline SlotPairView from(P<T> p) { return SlotPairView(p.a); }
    Ref<nm::field::SlotPair::first_t> first() const { return at<nm::field::SlotPair::first_t>(nm::field::SlotPair::first); }
    Ref<nm::field::SlotPair::second_t> second() const { return at<nm::field::SlotPair::second_t>(nm::field::SlotPair::second); }
};

// SongDataView -- Music song header (track count, track tables, master script, relocated flag).
struct SongDataView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SongDataView from(u32 addr) { return SongDataView(addr); }
    static inline SongDataView from(P<void> p) { return SongDataView(p.a); }
    template <class T> static inline SongDataView from(P<T> p) { return SongDataView(p.a); }
    Ref<nm::field::SongData::track_count_t> track_count() const { return at<nm::field::SongData::track_count_t>(nm::field::SongData::track_count); }
    Ref<nm::field::SongData::track_table_c_t> track_table_c() const { return at<nm::field::SongData::track_table_c_t>(nm::field::SongData::track_table_c); }
    Ref<nm::field::SongData::track_table_10_t> track_table_10() const { return at<nm::field::SongData::track_table_10_t>(nm::field::SongData::track_table_10); }
    Ref<nm::field::SongData::track_table_14_t> track_table_14() const { return at<nm::field::SongData::track_table_14_t>(nm::field::SongData::track_table_14); }
    Ref<nm::field::SongData::master_script_t> master_script() const { return at<nm::field::SongData::master_script_t>(nm::field::SongData::master_script); }
    Ref<nm::field::SongData::relocated_t> relocated() const { return at<nm::field::SongData::relocated_t>(nm::field::SongData::relocated); }
};

// SoundChannelView -- Sound driver channel state: script pointer, wave table, clocks, pitch, bend, vibrato and level tracks.
// One per playing voice; stepped by the sound driver each audio frame.
// Backed by Pure Native host storage in nm::state::Tier2State::sound_channels[64] (zero RDRAM I/O).
struct SoundChannelView : ViewBase {
    NM_CACHED_VIEW_CTORS(SoundChannelView, nm::native_data::SoundChannel, nm::state::sound_channel_at(a))
    nm::HybridNativeCell<nm::field::SoundChannel::flags_t> flags() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::SoundChannel::flags };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::script_t> script() const noexcept {
        return { rec_ ? &rec_->script : nullptr, a + nm::field::SoundChannel::script };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::wave_table_t> wave_table() const noexcept {
        return { rec_ ? &rec_->wave_table : nullptr, a + nm::field::SoundChannel::wave_table };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::clock_t> clock() const noexcept {
        return { rec_ ? &rec_->clock : nullptr, a + nm::field::SoundChannel::clock };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::stop_countdown_t> stop_countdown() const noexcept {
        return { rec_ ? &rec_->stop_countdown : nullptr, a + nm::field::SoundChannel::stop_countdown };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::level_track_clock_t> level_track_clock() const noexcept {
        return { rec_ ? &rec_->level_track_clock : nullptr, a + nm::field::SoundChannel::level_track_clock };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::bend_track_clock_t> bend_track_clock() const noexcept {
        return { rec_ ? &rec_->bend_track_clock : nullptr, a + nm::field::SoundChannel::bend_track_clock };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::fade_frames_t> fade_frames() const noexcept {
        return { rec_ ? &rec_->fade_frames : nullptr, a + nm::field::SoundChannel::fade_frames };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::vibrato_depth_t> vibrato_depth() const noexcept {
        return { rec_ ? &rec_->vibrato_depth : nullptr, a + nm::field::SoundChannel::vibrato_depth };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::bend_t> bend() const noexcept {
        return { rec_ ? &rec_->bend : nullptr, a + nm::field::SoundChannel::bend };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::last_pitch_t> last_pitch() const noexcept {
        return { rec_ ? &rec_->last_pitch : nullptr, a + nm::field::SoundChannel::last_pitch };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::note_pitch_t> note_pitch() const noexcept {
        return { rec_ ? &rec_->note_pitch : nullptr, a + nm::field::SoundChannel::note_pitch };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::pitch_offset_t> pitch_offset() const noexcept {
        return { rec_ ? &rec_->pitch_offset : nullptr, a + nm::field::SoundChannel::pitch_offset };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::bend_track_t> bend_track() const noexcept {
        return { rec_ ? &rec_->bend_track : nullptr, a + nm::field::SoundChannel::bend_track };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::level_track_t> level_track() const noexcept {
        return { rec_ ? &rec_->level_track : nullptr, a + nm::field::SoundChannel::level_track };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::note_end_t> note_end() const noexcept {
        return { rec_ ? &rec_->note_end : nullptr, a + nm::field::SoundChannel::note_end };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::note_start_t> note_start() const noexcept {
        return { rec_ ? &rec_->note_start : nullptr, a + nm::field::SoundChannel::note_start };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::handle_t> handle() const noexcept {
        return { rec_ ? &rec_->handle : nullptr, a + nm::field::SoundChannel::handle };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::priority_t> priority() const noexcept {
        return { rec_ ? &rec_->priority : nullptr, a + nm::field::SoundChannel::priority };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::glide_from_t> glide_from() const noexcept {
        return { rec_ ? &rec_->glide_from : nullptr, a + nm::field::SoundChannel::glide_from };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::glide_pitch_t> glide_pitch() const noexcept {
        return { rec_ ? &rec_->glide_pitch : nullptr, a + nm::field::SoundChannel::glide_pitch };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::release_time_t> release_time() const noexcept {
        return { rec_ ? &rec_->release_time : nullptr, a + nm::field::SoundChannel::release_time };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::attack_rate_t> attack_rate() const noexcept {
        return { rec_ ? &rec_->attack_rate : nullptr, a + nm::field::SoundChannel::attack_rate };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::decay_rate_t> decay_rate() const noexcept {
        return { rec_ ? &rec_->decay_rate : nullptr, a + nm::field::SoundChannel::decay_rate };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::release_rate_t> release_rate() const noexcept {
        return { rec_ ? &rec_->release_rate : nullptr, a + nm::field::SoundChannel::release_rate };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::time_scale_t> time_scale() const noexcept {
        return { rec_ ? &rec_->time_scale : nullptr, a + nm::field::SoundChannel::time_scale };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::vibrato_value_t> vibrato_value() const noexcept {
        return { rec_ ? &rec_->vibrato_value : nullptr, a + nm::field::SoundChannel::vibrato_value };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::bend_range_t> bend_range() const noexcept {
        return { rec_ ? &rec_->bend_range : nullptr, a + nm::field::SoundChannel::bend_range };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::bend_value_t> bend_value() const noexcept {
        return { rec_ ? &rec_->bend_value : nullptr, a + nm::field::SoundChannel::bend_value };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::song_t> song() const noexcept {
        return { rec_ ? &rec_->song : nullptr, a + nm::field::SoundChannel::song };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::bank_t> bank() const noexcept {
        return { rec_ ? &rec_->bank : nullptr, a + nm::field::SoundChannel::bank };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::wave_data_t> wave_data() const noexcept {
        return { rec_ ? &rec_->wave_data : nullptr, a + nm::field::SoundChannel::wave_data };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::script_start_t> script_start() const noexcept {
        return { rec_ ? &rec_->script_start : nullptr, a + nm::field::SoundChannel::script_start };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::drum_map_t> drum_map() const noexcept {
        return { rec_ ? &rec_->drum_map : nullptr, a + nm::field::SoundChannel::drum_map };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::bend_track_base_t> bend_track_base() const noexcept {
        return { rec_ ? &rec_->bend_track_base : nullptr, a + nm::field::SoundChannel::bend_track_base };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::level_track_base_t> level_track_base() const noexcept {
        return { rec_ ? &rec_->level_track_base : nullptr, a + nm::field::SoundChannel::level_track_base };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::fine_tune_t> fine_tune() const noexcept {
        return { rec_ ? &rec_->fine_tune : nullptr, a + nm::field::SoundChannel::fine_tune };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::auto_pan_clock_t> auto_pan_clock() const noexcept {
        return { rec_ ? &rec_->auto_pan_clock : nullptr, a + nm::field::SoundChannel::auto_pan_clock };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::tempo_scale_t> tempo_scale() const noexcept {
        return { rec_ ? &rec_->tempo_scale : nullptr, a + nm::field::SoundChannel::tempo_scale };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::note_length_t> note_length() const noexcept {
        return { rec_ ? &rec_->note_length : nullptr, a + nm::field::SoundChannel::note_length };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::clock_step_t> clock_step() const noexcept {
        return { rec_ ? &rec_->clock_step : nullptr, a + nm::field::SoundChannel::clock_step };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::volume_t> volume() const noexcept {
        return { rec_ ? &rec_->volume : nullptr, a + nm::field::SoundChannel::volume };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::last_volume_t> last_volume() const noexcept {
        return { rec_ ? &rec_->last_volume : nullptr, a + nm::field::SoundChannel::last_volume };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::level_track_counter_t> level_track_counter() const noexcept {
        return { rec_ ? &rec_->level_track_counter : nullptr, a + nm::field::SoundChannel::level_track_counter };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::bend_track_counter_t> bend_track_counter() const noexcept {
        return { rec_ ? &rec_->bend_track_counter : nullptr, a + nm::field::SoundChannel::bend_track_counter };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::sound_t> sound() const noexcept {
        return { rec_ ? &rec_->sound : nullptr, a + nm::field::SoundChannel::sound };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::base_tempo_t> base_tempo() const noexcept {
        return { rec_ ? &rec_->base_tempo : nullptr, a + nm::field::SoundChannel::base_tempo };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::frames_played_t> frames_played() const noexcept {
        return { rec_ ? &rec_->frames_played : nullptr, a + nm::field::SoundChannel::frames_played };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::fixed_note_length_t> fixed_note_length() const noexcept {
        return { rec_ ? &rec_->fixed_note_length : nullptr, a + nm::field::SoundChannel::fixed_note_length };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::instrument_t> instrument() const noexcept {
        return { rec_ ? &rec_->instrument : nullptr, a + nm::field::SoundChannel::instrument };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::pan_scale_t> pan_scale() const noexcept {
        return { rec_ ? &rec_->pan_scale : nullptr, a + nm::field::SoundChannel::pan_scale };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::hold_time_t> hold_time() const noexcept {
        return { rec_ ? &rec_->hold_time : nullptr, a + nm::field::SoundChannel::hold_time };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::release_gap_t> release_gap() const noexcept {
        return { rec_ ? &rec_->release_gap : nullptr, a + nm::field::SoundChannel::release_gap };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::vibrato_delay_t> vibrato_delay() const noexcept {
        return { rec_ ? &rec_->vibrato_delay : nullptr, a + nm::field::SoundChannel::vibrato_delay };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::next_note_has_length_t> next_note_has_length() const noexcept {
        return { rec_ ? &rec_->next_note_has_length : nullptr, a + nm::field::SoundChannel::next_note_has_length };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::glide_frames_t> glide_frames() const noexcept {
        return { rec_ ? &rec_->glide_frames : nullptr, a + nm::field::SoundChannel::glide_frames };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::transpose_t> transpose() const noexcept {
        return { rec_ ? &rec_->transpose : nullptr, a + nm::field::SoundChannel::transpose };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::ignore_transpose_t> ignore_transpose() const noexcept {
        return { rec_ ? &rec_->ignore_transpose : nullptr, a + nm::field::SoundChannel::ignore_transpose };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::velocity_t> velocity() const noexcept {
        return { rec_ ? &rec_->velocity : nullptr, a + nm::field::SoundChannel::velocity };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::level_t> level() const noexcept {
        return { rec_ ? &rec_->level : nullptr, a + nm::field::SoundChannel::level };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::pan_t> pan() const noexcept {
        return { rec_ ? &rec_->pan : nullptr, a + nm::field::SoundChannel::pan };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::last_pan_t> last_pan() const noexcept {
        return { rec_ ? &rec_->last_pan : nullptr, a + nm::field::SoundChannel::last_pan };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::envelope_time_scale_t> envelope_time_scale() const noexcept {
        return { rec_ ? &rec_->envelope_time_scale : nullptr, a + nm::field::SoundChannel::envelope_time_scale };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::envelope_start_t> envelope_start() const noexcept {
        return { rec_ ? &rec_->envelope_start : nullptr, a + nm::field::SoundChannel::envelope_start };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::envelope_peak_t> envelope_peak() const noexcept {
        return { rec_ ? &rec_->envelope_peak : nullptr, a + nm::field::SoundChannel::envelope_peak };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::envelope_sustain_t> envelope_sustain() const noexcept {
        return { rec_ ? &rec_->envelope_sustain : nullptr, a + nm::field::SoundChannel::envelope_sustain };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::envelope_stage_t> envelope_stage() const noexcept {
        return { rec_ ? &rec_->envelope_stage : nullptr, a + nm::field::SoundChannel::envelope_stage };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::envelope_level_t> envelope_level() const noexcept {
        return { rec_ ? &rec_->envelope_level : nullptr, a + nm::field::SoundChannel::envelope_level };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::envelope_counter_t> envelope_counter() const noexcept {
        return { rec_ ? &rec_->envelope_counter : nullptr, a + nm::field::SoundChannel::envelope_counter };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::attack_frames_t> attack_frames() const noexcept {
        return { rec_ ? &rec_->attack_frames : nullptr, a + nm::field::SoundChannel::attack_frames };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::decay_frames_t> decay_frames() const noexcept {
        return { rec_ ? &rec_->decay_frames : nullptr, a + nm::field::SoundChannel::decay_frames };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::release_frames_t> release_frames() const noexcept {
        return { rec_ ? &rec_->release_frames : nullptr, a + nm::field::SoundChannel::release_frames };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::voice_playing_t> voice_playing() const noexcept {
        return { rec_ ? &rec_->voice_playing : nullptr, a + nm::field::SoundChannel::voice_playing };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::script_reverb_t> script_reverb() const noexcept {
        return { rec_ ? &rec_->script_reverb : nullptr, a + nm::field::SoundChannel::script_reverb };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::reverb_send_t> reverb_send() const noexcept {
        return { rec_ ? &rec_->reverb_send : nullptr, a + nm::field::SoundChannel::reverb_send };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::last_reverb_t> last_reverb() const noexcept {
        return { rec_ ? &rec_->last_reverb : nullptr, a + nm::field::SoundChannel::last_reverb };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::release_level_t> release_level() const noexcept {
        return { rec_ ? &rec_->release_level : nullptr, a + nm::field::SoundChannel::release_level };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::gate_on_frames_t> gate_on_frames() const noexcept {
        return { rec_ ? &rec_->gate_on_frames : nullptr, a + nm::field::SoundChannel::gate_on_frames };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::gate_off_frames_t> gate_off_frames() const noexcept {
        return { rec_ ? &rec_->gate_off_frames : nullptr, a + nm::field::SoundChannel::gate_off_frames };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::gate_timer_t> gate_timer() const noexcept {
        return { rec_ ? &rec_->gate_timer : nullptr, a + nm::field::SoundChannel::gate_timer };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::gate_state_t> gate_state() const noexcept {
        return { rec_ ? &rec_->gate_state : nullptr, a + nm::field::SoundChannel::gate_state };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::velocity_per_note_t> velocity_per_note() const noexcept {
        return { rec_ ? &rec_->velocity_per_note : nullptr, a + nm::field::SoundChannel::velocity_per_note };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::fixed_velocity_t> fixed_velocity() const noexcept {
        return { rec_ ? &rec_->fixed_velocity : nullptr, a + nm::field::SoundChannel::fixed_velocity };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::auto_pan_speed_t> auto_pan_speed() const noexcept {
        return { rec_ ? &rec_->auto_pan_speed : nullptr, a + nm::field::SoundChannel::auto_pan_speed };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::vibrato_period_t> vibrato_period() const noexcept {
        return { rec_ ? &rec_->vibrato_period : nullptr, a + nm::field::SoundChannel::vibrato_period };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::envelope_hold_t> envelope_hold() const noexcept {
        return { rec_ ? &rec_->envelope_hold : nullptr, a + nm::field::SoundChannel::envelope_hold };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::tie_t> tie() const noexcept {
        return { rec_ ? &rec_->tie : nullptr, a + nm::field::SoundChannel::tie };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::gate_on_level_t> gate_on_level() const noexcept {
        return { rec_ ? &rec_->gate_on_level : nullptr, a + nm::field::SoundChannel::gate_on_level };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::auto_pan_fraction_t> auto_pan_fraction() const noexcept {
        return { rec_ ? &rec_->auto_pan_fraction : nullptr, a + nm::field::SoundChannel::auto_pan_fraction };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::auto_pan_direction_t> auto_pan_direction() const noexcept {
        return { rec_ ? &rec_->auto_pan_direction : nullptr, a + nm::field::SoundChannel::auto_pan_direction };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::loop_depth_t> loop_depth() const noexcept {
        return { rec_ ? &rec_->loop_depth : nullptr, a + nm::field::SoundChannel::loop_depth };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::vibrato_rate_t> vibrato_rate() const noexcept {
        return { rec_ ? &rec_->vibrato_rate : nullptr, a + nm::field::SoundChannel::vibrato_rate };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::loop_return_t> loop_return() const noexcept {
        return { nm::state::sound_channel_loop_elem(a, nm::field::SoundChannel::loop_return, 0xE0u, &nm::native_data::SoundChannel::loop_return), a + nm::field::SoundChannel::loop_return };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::loop_count_t> loop_count() const noexcept {
        return { nm::state::sound_channel_loop_elem(a, nm::field::SoundChannel::loop_count, 0x120u, &nm::native_data::SoundChannel::loop_count), a + nm::field::SoundChannel::loop_count };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::loop_track_0_t> loop_track_0() const noexcept {
        return { nm::state::sound_channel_loop_elem(a, nm::field::SoundChannel::loop_track_0, 0x110u, &nm::native_data::SoundChannel::loop_level_track_counter), a + nm::field::SoundChannel::loop_track_0 };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::loop_track_1_t> loop_track_1() const noexcept {
        return { nm::state::sound_channel_loop_elem(a, nm::field::SoundChannel::loop_track_1, 0x118u, &nm::native_data::SoundChannel::loop_bend_track_counter), a + nm::field::SoundChannel::loop_track_1 };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::loop_count_0_t> loop_count_0() const noexcept {
        return { nm::state::sound_channel_loop_elem(a, nm::field::SoundChannel::loop_count_0, 0x120u, &nm::native_data::SoundChannel::loop_count), a + nm::field::SoundChannel::loop_count_0 };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::loop_count_1_t> loop_count_1() const noexcept {
        return { nm::state::sound_channel_loop_elem(a, nm::field::SoundChannel::loop_count_1, 0x124u, &nm::native_data::SoundChannel::loop_level), a + nm::field::SoundChannel::loop_count_1 };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::level_bc_t> level_bc() const noexcept {
        return { rec_ ? &rec_->level : nullptr, a + nm::field::SoundChannel::level_bc };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::reverb_amount_t> reverb_amount() const noexcept {
        return { rec_ ? &rec_->script_reverb : nullptr, a + nm::field::SoundChannel::reverb_amount };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::transpose_s_t> transpose_s() const noexcept {
        return { rec_ ? &rec_->transpose : nullptr, a + nm::field::SoundChannel::transpose_s };
    }
    nm::HybridNativeBitCastCell<nm::field::SoundChannel::level_bc_s_t, u8> level_bc_s() const noexcept {
        return { rec_ ? &rec_->level : nullptr, a + nm::field::SoundChannel::level_bc_s };
    }
    nm::HybridNativeCell<nm::field::SoundChannel::pan_bd_t> pan_bd() const noexcept {
        return { rec_ ? &rec_->pan : nullptr, a + nm::field::SoundChannel::pan_bd };
    }
    // Indexed 4-deep sound script loop stack accessors (+0xE0..+0x137).
    nm::HybridNativeCell<s32> loop_return_at(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->loop_return[i] : nullptr, a + 0xE0u + i * 4u };
    }
    nm::HybridNativeCell<s32> loop_level_track_at(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->loop_level_track[i] : nullptr, a + 0xF0u + i * 4u };
    }
    nm::HybridNativeCell<s32> loop_bend_track_at(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->loop_bend_track[i] : nullptr, a + 0x100u + i * 4u };
    }
    nm::HybridNativeCell<u16> loop_level_track_counter_at(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->loop_level_track_counter[i] : nullptr, a + 0x110u + i * 2u };
    }
    nm::HybridNativeCell<u16> loop_bend_track_counter_at(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->loop_bend_track_counter[i] : nullptr, a + 0x118u + i * 2u };
    }
    nm::HybridNativeCell<u8> loop_count_at(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->loop_count[i] : nullptr, a + 0x120u + i };
    }
    nm::HybridNativeCell<u8> loop_level_at(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->loop_level[i] : nullptr, a + 0x124u + i };
    }
    nm::HybridNativeCell<f32> loop_bend_value_at(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->loop_bend_value[i] : nullptr, a + 0x128u + i * 4u };
    }
};

// SoundEffectBankView -- Sound-effect bank header (entry count, flags, wave data, entries).
struct SoundEffectBankView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SoundEffectBankView from(u32 addr) { return SoundEffectBankView(addr); }
    static inline SoundEffectBankView from(P<void> p) { return SoundEffectBankView(p.a); }
    template <class T> static inline SoundEffectBankView from(P<T> p) { return SoundEffectBankView(p.a); }
    Ref<nm::field::SoundEffectBank::entry_count_t> entry_count() const { return at<nm::field::SoundEffectBank::entry_count_t>(nm::field::SoundEffectBank::entry_count); }
    Ref<nm::field::SoundEffectBank::flags_t> flags() const { return at<nm::field::SoundEffectBank::flags_t>(nm::field::SoundEffectBank::flags); }
    Ref<nm::field::SoundEffectBank::wave_data_t> wave_data() const { return at<nm::field::SoundEffectBank::wave_data_t>(nm::field::SoundEffectBank::wave_data); }
    Ref<nm::field::SoundEffectBank::entries_t> entries() const { return at<nm::field::SoundEffectBank::entries_t>(nm::field::SoundEffectBank::entries); }
};

// SpriteCacheEntryView -- Cached sprite picture (file, picture, keep flag, flags).
struct SpriteCacheEntryView : ViewBase {
    NM_CACHED_VIEW_CTORS(SpriteCacheEntryView, nm::native_data::SpriteCacheEntry, nm::state::sprite_cache_at(a))
    nm::HybridNativeCell<nm::field::SpriteCacheEntry::file_t> file() const {
        return {rec_ ? &rec_->file : nullptr, a + static_cast<u32>(nm::field::SpriteCacheEntry::file)};
    }
    nm::HybridNativeGuestPtrCell picture() const {
        return {rec_ ? &rec_->picture.addr : nullptr, a + static_cast<u32>(nm::field::SpriteCacheEntry::picture)};
    }
    nm::HybridNativeCell<nm::field::SpriteCacheEntry::keep_t> keep() const {
        return {rec_ ? &rec_->keep : nullptr, a + static_cast<u32>(nm::field::SpriteCacheEntry::keep)};
    }
    nm::HybridNativeCell<nm::field::SpriteCacheEntry::flags_t> flags() const {
        return {rec_ ? &rec_->flags : nullptr, a + static_cast<u32>(nm::field::SpriteCacheEntry::flags)};
    }
};

// StepContextView -- Per-frame wrestler step context: acting slot, target slot, sampled controls, and pointers to his, the target's and the other wrestlers' records.
// Filled once per wrestler per frame so step routines can reach every record without recomputing addresses.
struct StepContextView : ViewBase {
    NM_CACHED_VIEW_CTORS(StepContextView, nm::native_data::StepContext, nm::state::step_context_at(a))
    // Phase C Step 3: StepContext at 0x80159080 runs in HybridMirror mode over nm::state::tier2().step_ctx.
    nm::HybridNativeCell<nm::field::StepContext::slot_t> slot() const noexcept {
        return { rec_ ? &rec_->slot : nullptr, a + nm::field::StepContext::slot };
    }
    nm::HybridNativeCell<nm::field::StepContext::target_slot_t> target_slot() const noexcept {
        return { rec_ ? &rec_->target_slot : nullptr, a + nm::field::StepContext::target_slot };
    }
    nm::HybridNativeCell<nm::field::StepContext::taunt_input_t> taunt_input() const noexcept {
        return { rec_ ? &rec_->taunt_input : nullptr, a + nm::field::StepContext::taunt_input };
    }
    nm::HybridNativeCell<nm::field::StepContext::controls_held_t> controls_held() const noexcept {
        return { rec_ ? &rec_->controls_held : nullptr, a + nm::field::StepContext::controls_held };
    }
    nm::HybridNativeCell<nm::field::StepContext::controls_pressed_t> controls_pressed() const noexcept {
        return { rec_ ? &rec_->controls_pressed : nullptr, a + nm::field::StepContext::controls_pressed };
    }
    nm::HybridNativeCell<nm::field::StepContext::stick_heading_t> stick_heading() const noexcept {
        return { rec_ ? &rec_->stick_heading : nullptr, a + nm::field::StepContext::stick_heading };
    }
    nm::HybridNativeBeHighHalfCell<u16, nm::field::StepContext::stick_heading_t> controls_held_recent() const noexcept {
        return { rec_ ? &rec_->stick_heading : nullptr, a + nm::field::StepContext::stick_heading };
    }
    nm::HybridNativeBeLowHalfCell<nm::field::StepContext::buttons_t, nm::field::StepContext::stick_heading_t> buttons() const noexcept {
        return { rec_ ? &rec_->stick_heading : nullptr, a + nm::field::StepContext::buttons };
    }
    nm::HybridNativeGuestPtrCell his_record() const noexcept {
        return { rec_ ? &rec_->his_record.addr : nullptr, a + nm::field::StepContext::his_record };
    }
    nm::HybridNativeGuestPtrCell target_record() const noexcept {
        return { rec_ ? &rec_->target_record.addr : nullptr, a + nm::field::StepContext::target_record };
    }
    nm::HybridNativeGuestPtrCell other_record_1() const noexcept {
        return { rec_ ? &rec_->other_record_1.addr : nullptr, a + nm::field::StepContext::other_record_1 };
    }
    nm::HybridNativeGuestPtrCell other_record_2() const noexcept {
        return { rec_ ? &rec_->other_record_2.addr : nullptr, a + nm::field::StepContext::other_record_2 };
    }
    nm::HybridNativeGuestPtrCell other_record_3() const noexcept {
        return { rec_ ? &rec_->other_record_3.addr : nullptr, a + nm::field::StepContext::other_record_3 };
    }
    nm::HybridNativeBeLowHalfCell<nm::field::StepContext::slot_hi_t, nm::field::StepContext::slot_t> slot_hi() const noexcept {
        return { rec_ ? &rec_->slot : nullptr, a + nm::field::StepContext::slot_hi };
    }
    nm::HybridNativeCell<nm::field::StepContext::word_28_t> word_28() const noexcept {
        return { rec_ ? &rec_->word_28 : nullptr, a + nm::field::StepContext::word_28 };
    }
};

// StoryPanelView -- Sliding story panel (position, targets, counter).
struct StoryPanelView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr StoryPanelView from(u32 addr) { return StoryPanelView(addr); }
    static inline StoryPanelView from(P<void> p) { return StoryPanelView(p.a); }
    template <class T> static inline StoryPanelView from(P<T> p) { return StoryPanelView(p.a); }
    Ref<nm::field::StoryPanel::x_t> x() const { return at<nm::field::StoryPanel::x_t>(nm::field::StoryPanel::x); }
    Ref<nm::field::StoryPanel::target_t> target() const { return at<nm::field::StoryPanel::target_t>(nm::field::StoryPanel::target); }
    Ref<nm::field::StoryPanel::y_t> y() const { return at<nm::field::StoryPanel::y_t>(nm::field::StoryPanel::y); }
    Ref<nm::field::StoryPanel::target_y_t> target_y() const { return at<nm::field::StoryPanel::target_y_t>(nm::field::StoryPanel::target_y); }
    Ref<nm::field::StoryPanel::counter_t> counter() const { return at<nm::field::StoryPanel::counter_t>(nm::field::StoryPanel::counter); }
};

// TextRecordView -- Text record: string plus key text and key style.
struct TextRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TextRecordView from(u32 addr) { return TextRecordView(addr); }
    static inline TextRecordView from(P<void> p) { return TextRecordView(p.a); }
    template <class T> static inline TextRecordView from(P<T> p) { return TextRecordView(p.a); }
    Ref<nm::field::TextRecord::string_t> string() const { return at<nm::field::TextRecord::string_t>(nm::field::TextRecord::string); }
    Ref<nm::field::TextRecord::key_text_t> key_text() const { return at<nm::field::TextRecord::key_text_t>(nm::field::TextRecord::key_text); }
    Ref<nm::field::TextRecord::key_style_t> key_style() const { return at<nm::field::TextRecord::key_style_t>(nm::field::TextRecord::key_style); }
};

// TextTextureView -- Rendered text texture cache entry (string, picture, size, style, length, hash).
struct TextTextureView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TextTextureView from(u32 addr) { return TextTextureView(addr); }
    static inline TextTextureView from(P<void> p) { return TextTextureView(p.a); }
    template <class T> static inline TextTextureView from(P<T> p) { return TextTextureView(p.a); }
    Ref<nm::field::TextTexture::string_t> string() const { return at<nm::field::TextTexture::string_t>(nm::field::TextTexture::string); }
    Ref<nm::field::TextTexture::picture_t> picture() const { return at<nm::field::TextTexture::picture_t>(nm::field::TextTexture::picture); }
    Ref<nm::field::TextTexture::byte_size_t> byte_size() const { return at<nm::field::TextTexture::byte_size_t>(nm::field::TextTexture::byte_size); }
    Ref<nm::field::TextTexture::pitch_t> pitch() const { return at<nm::field::TextTexture::pitch_t>(nm::field::TextTexture::pitch); }
    Ref<nm::field::TextTexture::height_t> height() const { return at<nm::field::TextTexture::height_t>(nm::field::TextTexture::height); }
    Ref<nm::field::TextTexture::width_t> width() const { return at<nm::field::TextTexture::width_t>(nm::field::TextTexture::width); }
    Ref<nm::field::TextTexture::style_t> style() const { return at<nm::field::TextTexture::style_t>(nm::field::TextTexture::style); }
    Ref<nm::field::TextTexture::length_t> length() const { return at<nm::field::TextTexture::length_t>(nm::field::TextTexture::length); }
    Ref<nm::field::TextTexture::hash_t> hash() const { return at<nm::field::TextTexture::hash_t>(nm::field::TextTexture::hash); }
    Ref<nm::field::TextTexture::picture_i_t> picture_i() const { return at<nm::field::TextTexture::picture_i_t>(nm::field::TextTexture::picture_i); }
    Ref<nm::field::TextTexture::picture_u_t> picture_u() const { return at<nm::field::TextTexture::picture_u_t>(nm::field::TextTexture::picture_u); }
    Ref<nm::field::TextTexture::pitch_u_t> pitch_u() const { return at<nm::field::TextTexture::pitch_u_t>(nm::field::TextTexture::pitch_u); }
    Ref<nm::field::TextTexture::height_u_t> height_u() const { return at<nm::field::TextTexture::height_u_t>(nm::field::TextTexture::height_u); }
};

// TitleRecordView -- Championship title record: holder, partner, their costumes and title state.
struct TitleRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TitleRecordView from(u32 addr) { return TitleRecordView(addr); }
    static inline TitleRecordView from(P<void> p) { return TitleRecordView(p.a); }
    template <class T> static inline TitleRecordView from(P<T> p) { return TitleRecordView(p.a); }
    nm::HybridNativeCell<nm::field::TitleRecord::holder_t> holder() const noexcept {
        auto* e = nm::state::title_history_entry_at(a);
        return { e ? &e->b2 : nullptr, a + nm::field::TitleRecord::holder };
    }
    nm::HybridNativeCell<nm::field::TitleRecord::partner_t> partner() const noexcept {
        auto* e = nm::state::title_history_entry_at(a);
        return { e ? &e->b3 : nullptr, a + nm::field::TitleRecord::partner };
    }
    nm::HybridNativeCell<nm::field::TitleRecord::holder_costume_t> holder_costume() const noexcept {
        auto* e = nm::state::title_history_entry_at(a);
        return { e ? &e->b4 : nullptr, a + nm::field::TitleRecord::holder_costume };
    }
    nm::HybridNativeCell<nm::field::TitleRecord::partner_costume_t> partner_costume() const noexcept {
        auto* e = nm::state::title_history_entry_at(a);
        return { e ? &e->b5 : nullptr, a + nm::field::TitleRecord::partner_costume };
    }
    nm::HybridNativeCell<nm::field::TitleRecord::state_t> state() const noexcept {
        auto* rec = nm::state::title_record_at(a);
        return { rec ? &rec->state : nullptr, a + nm::field::TitleRecord::state };
    }
    nm::HybridNativeBitCastCell<nm::field::TitleRecord::state_s_t, u16> state_s() const noexcept {
        auto* rec = nm::state::title_record_at(a);
        return { rec ? &rec->state : nullptr, a + nm::field::TitleRecord::state_s };
    }
    nm::HybridNativeBeLowByteCell<u16> flag_31() const noexcept {
        auto* rec = nm::state::title_record_at(a);
        return { rec ? &rec->holder_u : nullptr, a + nm::field::TitleRecord::flag_31 };
    }
    nm::HybridNativeCell<nm::field::TitleRecord::holder_u_t> holder_u() const noexcept {
        auto* rec = nm::state::title_record_at(a);
        return { rec ? &rec->holder_u : nullptr, a + nm::field::TitleRecord::holder_u };
    }
    // +0x24 is byte 4 of history entry 4 (entries are 8 bytes each from +0x00), so it is the same native
    // byte that TitleHistoryRecordView reaches as that entry's b4.
    nm::HybridNativeCell<nm::field::TitleRecord::save_byte_24_t> save_byte_24() const noexcept {
        auto* e = nm::state::title_history_entry_at(a + 0x20u);
        return { e ? &e->b4 : nullptr, a + nm::field::TitleRecord::save_byte_24 };
    }
    nm::HybridNativeBitCastCell<nm::field::TitleRecord::save_byte_24_s_t, u8> save_byte_24_s() const noexcept {
        auto* e = nm::state::title_history_entry_at(a + 0x20u);
        return { e ? &e->b4 : nullptr, a + nm::field::TitleRecord::save_byte_24_s };
    }
};

// Vec3fView -- Three-float vector (x, y, z) with alternate typed overlays of the same words.
// Array element: stride 0xC bytes (12); operator[] steps to the n-th record.
struct Vec3fView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0xCu;
    template <class I> constexpr Vec3fView operator[](I idx) const { return Vec3fView(a + static_cast<u32>(idx) * kStride); }
    static constexpr Vec3fView from(u32 addr) { return Vec3fView(addr); }
    static inline Vec3fView from(P<void> p) { return Vec3fView(p.a); }
    template <class T> static inline Vec3fView from(P<T> p) { return Vec3fView(p.a); }
    nm::HybridNativeCell<nm::field::Vec3f::x_t> x() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Vec3f::x), a + nm::field::Vec3f::x };
    }
    nm::HybridNativeCell<nm::field::Vec3f::y_t> y() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Vec3f::y), a + nm::field::Vec3f::y };
    }
    nm::HybridNativeCell<nm::field::Vec3f::z_t> z() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Vec3f::z), a + nm::field::Vec3f::z };
    }
    Ref<nm::field::Vec3f::s1_t> s1() const { return at<nm::field::Vec3f::s1_t>(nm::field::Vec3f::s1); }
    Ref<nm::field::Vec3f::s2_t> s2() const { return at<nm::field::Vec3f::s2_t>(nm::field::Vec3f::s2); }
    nm::HybridNativeBitCastCell<nm::field::Vec3f::y_i_t, f32> y_i() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Vec3f::y_i), a + nm::field::Vec3f::y_i };
    }
    nm::HybridNativeBitCastCell<nm::field::Vec3f::z_i_t, f32> z_i() const noexcept {
        return { nm::state::native_f32_ptr(a + nm::field::Vec3f::z_i), a + nm::field::Vec3f::z_i };
    }
};

// VertexView -- Model vertex: position, flag, texture coordinates and RGBA.
// Array element: stride 0x10 bytes (16); operator[] steps to the n-th record.
struct VertexView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x10u;
    template <class I> constexpr VertexView operator[](I idx) const { return VertexView(a + static_cast<u32>(idx) * kStride); }
    static constexpr VertexView from(u32 addr) { return VertexView(addr); }
    static inline VertexView from(P<void> p) { return VertexView(p.a); }
    template <class T> static inline VertexView from(P<T> p) { return VertexView(p.a); }
    Ref<nm::field::Vertex::x_t> x() const { return at<nm::field::Vertex::x_t>(nm::field::Vertex::x); }
    Ref<nm::field::Vertex::y_t> y() const { return at<nm::field::Vertex::y_t>(nm::field::Vertex::y); }
    Ref<nm::field::Vertex::z_t> z() const { return at<nm::field::Vertex::z_t>(nm::field::Vertex::z); }
    Ref<nm::field::Vertex::flag_t> flag() const { return at<nm::field::Vertex::flag_t>(nm::field::Vertex::flag); }
    Ref<nm::field::Vertex::s_t> s() const { return at<nm::field::Vertex::s_t>(nm::field::Vertex::s); }
    Ref<nm::field::Vertex::t_t> t() const { return at<nm::field::Vertex::t_t>(nm::field::Vertex::t); }
    Ref<nm::field::Vertex::r_t> r() const { return at<nm::field::Vertex::r_t>(nm::field::Vertex::r); }
    Ref<nm::field::Vertex::g_t> g() const { return at<nm::field::Vertex::g_t>(nm::field::Vertex::g); }
    Ref<nm::field::Vertex::b_t> b() const { return at<nm::field::Vertex::b_t>(nm::field::Vertex::b); }
    Ref<nm::field::Vertex::a_t> a_() const { return at<nm::field::Vertex::a_t>(nm::field::Vertex::a); }
};

// WallRecordView -- Collision wall segment: corner points, normal, wall number, kind, flags and next link.
struct WallRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WallRecordView from(u32 addr) { return WallRecordView(addr); }
    static inline WallRecordView from(P<void> p) { return WallRecordView(p.a); }
    template <class T> static inline WallRecordView from(P<T> p) { return WallRecordView(p.a); }
    Ref<nm::field::WallRecord::corner_x_t> corner_x() const { return at<nm::field::WallRecord::corner_x_t>(nm::field::WallRecord::corner_x); }
    Ref<nm::field::WallRecord::corner0_y_t> corner0_y() const { return at<nm::field::WallRecord::corner0_y_t>(nm::field::WallRecord::corner0_y); }
    Ref<nm::field::WallRecord::corner1_y_t> corner1_y() const { return at<nm::field::WallRecord::corner1_y_t>(nm::field::WallRecord::corner1_y); }
    Ref<nm::field::WallRecord::corner2_y_t> corner2_y() const { return at<nm::field::WallRecord::corner2_y_t>(nm::field::WallRecord::corner2_y); }
    Ref<nm::field::WallRecord::corner3_y_t> corner3_y() const { return at<nm::field::WallRecord::corner3_y_t>(nm::field::WallRecord::corner3_y); }
    Ref<nm::field::WallRecord::normal_x_t> normal_x() const { return at<nm::field::WallRecord::normal_x_t>(nm::field::WallRecord::normal_x); }
    Ref<nm::field::WallRecord::normal_y_t> normal_y() const { return at<nm::field::WallRecord::normal_y_t>(nm::field::WallRecord::normal_y); }
    Ref<nm::field::WallRecord::normal_z_t> normal_z() const { return at<nm::field::WallRecord::normal_z_t>(nm::field::WallRecord::normal_z); }
    Ref<nm::field::WallRecord::wall_number_t> wall_number() const { return at<nm::field::WallRecord::wall_number_t>(nm::field::WallRecord::wall_number); }
    Ref<nm::field::WallRecord::kind_t> kind() const { return at<nm::field::WallRecord::kind_t>(nm::field::WallRecord::kind); }
    Ref<nm::field::WallRecord::flags_t> flags() const { return at<nm::field::WallRecord::flags_t>(nm::field::WallRecord::flags); }
    Ref<nm::field::WallRecord::next_t> next() const { return at<nm::field::WallRecord::next_t>(nm::field::WallRecord::next); }
};

// WidgetView -- Front-end widget node: child / sibling links, geometry, picture and palette, position, angle and animation.
// Widgets form the tree used to lay out and animate front-end screens.
// Header (+0x00..+0x07) and tail (+0xE4..+0x138) backed by Pure Native Tier2State::widgets[239]
// (ovl_d BSS: 238 pooled widgets + widget_root_sprite) with ActiveOverlay::OvlD exclusivity;
// mode (+0x20) is HybridMirrored so embedded Bone::hidden stays synced for Classic RT64;
// remainder of embedded Bone (+0x08..+0xE3) stays in RDRAM.
struct WidgetView : ViewBase {
    NM_CACHED_VIEW_CTORS(WidgetView, nm::native_data::Widget, nm::state::widget_at(a))
    nm::HybridNativeGuestPtrCell first_child() const noexcept {
        return { rec_ ? &rec_->first_child.addr : nullptr, a + nm::field::Widget::first_child };
    }
    nm::HybridNativeGuestPtrCell next() const noexcept {
        return { rec_ ? &rec_->next.addr : nullptr, a + nm::field::Widget::next };
    }
    Ref<nm::field::Widget::vertices_t> vertices() const { return at<nm::field::Widget::vertices_t>(nm::field::Widget::vertices); }
    Ref<nm::field::Widget::display_list_t> display_list() const { return at<nm::field::Widget::display_list_t>(nm::field::Widget::display_list); }
    Ref<nm::field::Widget::draw_object_t> draw_object() const { return at<nm::field::Widget::draw_object_t>(nm::field::Widget::draw_object); }
    nm::HybridMirrorCell<nm::field::Widget::mode_t, true> mode() const noexcept {
        return { rec_ ? &rec_->mode : nullptr, a + nm::field::Widget::mode };
    }
    Ref<nm::field::Widget::unknown_21_t> unknown_21() const { return at<nm::field::Widget::unknown_21_t>(nm::field::Widget::unknown_21); }
    Ref<nm::field::Widget::vertex_count_t> vertex_count() const { return at<nm::field::Widget::vertex_count_t>(nm::field::Widget::vertex_count); }
    Ref<nm::field::Widget::matrix_t> matrix() const { return at<nm::field::Widget::matrix_t>(nm::field::Widget::matrix); }
    nm::HybridNativeGuestPtrCell picture() const noexcept {
        return { rec_ ? &rec_->picture.addr : nullptr, a + nm::field::Widget::picture };
    }
    nm::HybridNativeCell<nm::field::Widget::palette_t> palette() const noexcept {
        return { rec_ ? &rec_->palette : nullptr, a + nm::field::Widget::palette };
    }
    nm::HybridNativeCell<nm::field::Widget::x_t> x() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::Widget::x };
    }
    nm::HybridNativeCell<nm::field::Widget::y_t> y() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::Widget::y };
    }
    nm::HybridNativeCell<nm::field::Widget::angle_t> angle() const noexcept {
        return { rec_ ? &rec_->angle : nullptr, a + nm::field::Widget::angle };
    }
    nm::HybridNativeCell<nm::field::Widget::scale_x_t> scale_x() const noexcept {
        return { rec_ ? &rec_->scale_x : nullptr, a + nm::field::Widget::scale_x };
    }
    nm::HybridNativeCell<nm::field::Widget::scale_y_t> scale_y() const noexcept {
        return { rec_ ? &rec_->scale_y : nullptr, a + nm::field::Widget::scale_y };
    }
    nm::HybridNativeCell<nm::field::Widget::alpha_t> alpha() const noexcept {
        return { rec_ ? &rec_->alpha : nullptr, a + nm::field::Widget::alpha };
    }
    nm::HybridNativeCell<nm::field::Widget::effects_t> effects() const noexcept {
        return { rec_ ? &rec_->effects : nullptr, a + nm::field::Widget::effects };
    }
    nm::HybridNativeCell<nm::field::Widget::step_x_t> step_x() const noexcept {
        return { rec_ ? &rec_->step_x : nullptr, a + nm::field::Widget::step_x };
    }
    nm::HybridNativeCell<nm::field::Widget::step_y_t> step_y() const noexcept {
        return { rec_ ? &rec_->step_y : nullptr, a + nm::field::Widget::step_y };
    }
    nm::HybridNativeCell<nm::field::Widget::spin_step_t> spin_step() const noexcept {
        return { rec_ ? &rec_->spin_step : nullptr, a + nm::field::Widget::spin_step };
    }
    nm::HybridNativeCell<nm::field::Widget::scale_step_x_t> scale_step_x() const noexcept {
        return { rec_ ? &rec_->scale_step_x : nullptr, a + nm::field::Widget::scale_step_x };
    }
    nm::HybridNativeCell<nm::field::Widget::scale_step_y_t> scale_step_y() const noexcept {
        return { rec_ ? &rec_->scale_step_y : nullptr, a + nm::field::Widget::scale_step_y };
    }
    nm::HybridNativeCell<nm::field::Widget::fade_step_t> fade_step() const noexcept {
        return { rec_ ? &rec_->fade_step : nullptr, a + nm::field::Widget::fade_step };
    }
    nm::HybridNativeCell<nm::field::Widget::target_x_t> target_x() const noexcept {
        return { rec_ ? &rec_->target_x : nullptr, a + nm::field::Widget::target_x };
    }
    nm::HybridNativeCell<nm::field::Widget::target_y_t> target_y() const noexcept {
        return { rec_ ? &rec_->target_y : nullptr, a + nm::field::Widget::target_y };
    }
    nm::HybridNativeCell<nm::field::Widget::target_scale_x_t> target_scale_x() const noexcept {
        return { rec_ ? &rec_->target_scale_x : nullptr, a + nm::field::Widget::target_scale_x };
    }
    nm::HybridNativeCell<nm::field::Widget::target_scale_y_t> target_scale_y() const noexcept {
        return { rec_ ? &rec_->target_scale_y : nullptr, a + nm::field::Widget::target_scale_y };
    }
    nm::HybridNativeCell<nm::field::Widget::shattering_t> shattering() const noexcept {
        return { rec_ ? &rec_->shattering : nullptr, a + nm::field::Widget::shattering };
    }
    nm::HybridNativeCell<nm::field::Widget::picture_file_t> picture_file() const noexcept {
        return { rec_ ? &rec_->picture_file : nullptr, a + nm::field::Widget::picture_file };
    }
    nm::HybridNativeCell<nm::field::Widget::palette_file_t> palette_file() const noexcept {
        return { rec_ ? &rec_->palette_file : nullptr, a + nm::field::Widget::palette_file };
    }
    nm::HybridNativeCell<nm::field::Widget::delay_t> delay() const noexcept {
        return { rec_ ? &rec_->delay : nullptr, a + nm::field::Widget::delay };
    }
};

// WrestlerView -- Live in-match wrestler record: state, flags, position, body points, health, spirit, animation and walls.
// Backed by native Tier2State::wrestlers[16] (ovl_e BSS 0x8017FEF0..0x8018346F) in HybridMirror mode
// with ActiveOverlay::OvlE exclusivity and RDRAM fallback for non-table addresses.
// Array element: stride 0x358 bytes (856); operator[] steps to the n-th record.
struct WrestlerView : ViewBase {
    NM_CACHED_VIEW_CTORS(WrestlerView, nm::native_data::Wrestler, nm::state::wrestler_at(a))
    static constexpr u32 kStride = 0x358u;
    template <class I> inline WrestlerView operator[](I idx) const noexcept { return WrestlerView(a + static_cast<u32>(idx) * kStride); }
    nm::HybridNativeCell<nm::field::Wrestler::link_slot_t> link_slot() const noexcept {
        return { rec_ ? &rec_->link_slot : nullptr, a + nm::field::Wrestler::link_slot };
    }
    nm::HybridNativeCell<nm::field::Wrestler::partner_slot_t> partner_slot() const noexcept {
        return { rec_ ? &rec_->partner_slot : nullptr, a + nm::field::Wrestler::partner_slot };
    }
    nm::HybridNativeCell<nm::field::Wrestler::target_slot_t> target_slot() const noexcept {
        return { rec_ ? &rec_->target_slot : nullptr, a + nm::field::Wrestler::target_slot };
    }
    nm::HybridNativeCell<nm::field::Wrestler::partner_slot_c_t> partner_slot_c() const noexcept {
        return { rec_ ? &rec_->partner_slot_c : nullptr, a + nm::field::Wrestler::partner_slot_c };
    }
    nm::HybridNativeCell<nm::field::Wrestler::last_hopped_t> last_hopped() const noexcept {
        return { rec_ ? &rec_->last_hopped : nullptr, a + nm::field::Wrestler::last_hopped };
    }
    nm::HybridNativeCell<nm::field::Wrestler::state_t> state() const noexcept {
        return { rec_ ? &rec_->state : nullptr, a + nm::field::Wrestler::state };
    }
    nm::HybridNativeCell<nm::field::Wrestler::phase_t> phase() const noexcept {
        return { rec_ ? &rec_->phase : nullptr, a + nm::field::Wrestler::phase };
    }
    nm::HybridNativeCell<nm::field::Wrestler::prev_state_t> prev_state() const noexcept {
        return { rec_ ? &rec_->prev_state : nullptr, a + nm::field::Wrestler::prev_state };
    }
    nm::HybridNativeCell<nm::field::Wrestler::prev_phase_t> prev_phase() const noexcept {
        return { rec_ ? &rec_->prev_phase : nullptr, a + nm::field::Wrestler::prev_phase };
    }
    nm::HybridNativeCell<nm::field::Wrestler::travel_angle_t> travel_angle() const noexcept {
        return { rec_ ? &rec_->travel_angle : nullptr, a + nm::field::Wrestler::travel_angle };
    }
    nm::HybridNativeCell<nm::field::Wrestler::run_heading_t> run_heading() const noexcept {
        return { rec_ ? &rec_->run_heading : nullptr, a + nm::field::Wrestler::run_heading };
    }
    nm::HybridNativeCell<nm::field::Wrestler::wanted_facing_t> wanted_facing() const noexcept {
        return { rec_ ? &rec_->wanted_facing : nullptr, a + nm::field::Wrestler::wanted_facing };
    }
    nm::HybridNativeCell<nm::field::Wrestler::team_partner_slot_t> team_partner_slot() const noexcept {
        return { rec_ ? &rec_->team_partner_slot : nullptr, a + nm::field::Wrestler::team_partner_slot };
    }
    nm::HybridNativeCell<nm::field::Wrestler::team_man_slot_t> team_man_slot() const noexcept {
        return { rec_ ? &rec_->team_man_slot : nullptr, a + nm::field::Wrestler::team_man_slot };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_tally_index_t> move_tally_index() const noexcept {
        return { rec_ ? &rec_->move_tally_index : nullptr, a + nm::field::Wrestler::move_tally_index };
    }
    nm::HybridNativeCell<nm::field::Wrestler::ladder_t> ladder() const noexcept {
        return { rec_ ? &rec_->ladder : nullptr, a + nm::field::Wrestler::ladder };
    }
    nm::HybridNativeCell<nm::field::Wrestler::side_t> side() const noexcept {
        return { rec_ ? &rec_->side : nullptr, a + nm::field::Wrestler::side };
    }
    nm::HybridNativeCell<nm::field::Wrestler::contact_44_t> contact_44() const noexcept {
        return { rec_ ? &rec_->contact_44 : nullptr, a + nm::field::Wrestler::contact_44 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::rung_t> rung() const noexcept {
        return { rec_ ? &rec_->rung : nullptr, a + nm::field::Wrestler::rung };
    }
    nm::HybridNativeCell<nm::field::Wrestler::apron_turn_steps_t> apron_turn_steps() const noexcept {
        return { rec_ ? &rec_->apron_turn_steps : nullptr, a + nm::field::Wrestler::apron_turn_steps };
    }
    nm::HybridNativeCell<nm::field::Wrestler::dive_target_t> dive_target() const noexcept {
        return { rec_ ? &rec_->dive_target : nullptr, a + nm::field::Wrestler::dive_target };
    }
    nm::HybridNativeCell<nm::field::Wrestler::out_of_place_count_t> out_of_place_count() const noexcept {
        return { rec_ ? &rec_->out_of_place_count : nullptr, a + nm::field::Wrestler::out_of_place_count };
    }
    nm::HybridNativeCell<nm::field::Wrestler::unknown_58_t> unknown_58() const noexcept {
        return { rec_ ? &rec_->unknown_58 : nullptr, a + nm::field::Wrestler::unknown_58 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::state_file_t> state_file() const noexcept {
        return { rec_ ? &rec_->state_file : nullptr, a + nm::field::Wrestler::state_file };
    }
    nm::HybridNativeCell<nm::field::Wrestler::zone_index_t> zone_index() const noexcept {
        return { rec_ ? &rec_->zone_index : nullptr, a + nm::field::Wrestler::zone_index };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_quadrant_t> body_quadrant() const noexcept {
        return { rec_ ? &rec_->body_quadrant : nullptr, a + nm::field::Wrestler::body_quadrant };
    }
    nm::HybridNativeCell<nm::field::Wrestler::touching_t> touching() const noexcept {
        return { rec_ ? &rec_->touching : nullptr, a + nm::field::Wrestler::touching };
    }
    nm::HybridNativeCell<nm::field::Wrestler::fouled_slot_t> fouled_slot() const noexcept {
        return { rec_ ? &rec_->fouled_slot : nullptr, a + nm::field::Wrestler::fouled_slot };
    }
    nm::HybridNativeCell<nm::field::Wrestler::reversal_flags_t> reversal_flags() const noexcept {
        return { rec_ ? &rec_->reversal_flags : nullptr, a + nm::field::Wrestler::reversal_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::hit_flags_t> hit_flags() const noexcept {
        return { rec_ ? &rec_->hit_flags : nullptr, a + nm::field::Wrestler::hit_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::grab_flags_t> grab_flags() const noexcept {
        return { rec_ ? &rec_->grab_flags : nullptr, a + nm::field::Wrestler::grab_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::reversed_move_bits_t> reversed_move_bits() const noexcept {
        return { rec_ ? &rec_->reversed_move_bits : nullptr, a + nm::field::Wrestler::reversed_move_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::flags_80_t> flags_80() const noexcept {
        return { rec_ ? &rec_->flags_80 : nullptr, a + nm::field::Wrestler::flags_80 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::area_bits_t> area_bits() const noexcept {
        return { rec_ ? &rec_->area_bits : nullptr, a + nm::field::Wrestler::area_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::state_counter_t> state_counter() const noexcept {
        return { rec_ ? &rec_->state_counter : nullptr, a + nm::field::Wrestler::state_counter };
    }
    nm::HybridNativeCell<nm::field::Wrestler::run_flags_t> run_flags() const noexcept {
        return { rec_ ? &rec_->run_flags : nullptr, a + nm::field::Wrestler::run_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::flags_88_t> flags_88() const noexcept {
        return { rec_ ? &rec_->flags_88 : nullptr, a + nm::field::Wrestler::flags_88 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::flags_8a_t> flags_8a() const noexcept {
        return { rec_ ? &rec_->flags_8a : nullptr, a + nm::field::Wrestler::flags_8a };
    }
    nm::HybridNativeCell<nm::field::Wrestler::flags_8c_t> flags_8c() const noexcept {
        return { rec_ ? &rec_->flags_8c : nullptr, a + nm::field::Wrestler::flags_8c };
    }
    nm::HybridNativeCell<nm::field::Wrestler::flags_8e_t> flags_8e() const noexcept {
        return { rec_ ? &rec_->flags_8e : nullptr, a + nm::field::Wrestler::flags_8e };
    }
    nm::HybridNativeCell<nm::field::Wrestler::flags_90_t> flags_90() const noexcept {
        return { rec_ ? &rec_->flags_90 : nullptr, a + nm::field::Wrestler::flags_90 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::aftermath_bits_t> aftermath_bits() const noexcept {
        return { rec_ ? &rec_->aftermath_bits : nullptr, a + nm::field::Wrestler::aftermath_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::match_flags_t> match_flags() const noexcept {
        return { rec_ ? &rec_->match_flags : nullptr, a + nm::field::Wrestler::match_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::tag_bits_t> tag_bits() const noexcept {
        return { rec_ ? &rec_->tag_bits : nullptr, a + nm::field::Wrestler::tag_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::apron_stick_bits_t> apron_stick_bits() const noexcept {
        return { rec_ ? &rec_->apron_stick_bits : nullptr, a + nm::field::Wrestler::apron_stick_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::dive_side_mask_t> dive_side_mask() const noexcept {
        return { rec_ ? &rec_->dive_side_mask : nullptr, a + nm::field::Wrestler::dive_side_mask };
    }
    nm::HybridNativeCell<nm::field::Wrestler::break_flags_t> break_flags() const noexcept {
        return { rec_ ? &rec_->break_flags : nullptr, a + nm::field::Wrestler::break_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::slot_t> slot() const noexcept {
        return { rec_ ? &rec_->slot : nullptr, a + nm::field::Wrestler::slot };
    }
    nm::HybridNativeCell<nm::field::Wrestler::superstar_t> superstar() const noexcept {
        return { rec_ ? &rec_->superstar : nullptr, a + nm::field::Wrestler::superstar };
    }
    nm::HybridNativeCell<nm::field::Wrestler::anim_frames_left_t> anim_frames_left() const noexcept {
        return { rec_ ? &rec_->anim_frames_left : nullptr, a + nm::field::Wrestler::anim_frames_left };
    }
    nm::HybridNativeCell<nm::field::Wrestler::anim_frame_t> anim_frame() const noexcept {
        return { rec_ ? &rec_->anim_frame : nullptr, a + nm::field::Wrestler::anim_frame };
    }
    nm::HybridNativeCell<nm::field::Wrestler::anim_file_t> anim_file() const noexcept {
        return { rec_ ? &rec_->anim_file : nullptr, a + nm::field::Wrestler::anim_file };
    }
    nm::HybridNativeCell<nm::field::Wrestler::state_steps_t> state_steps() const noexcept {
        return { rec_ ? &rec_->state_steps : nullptr, a + nm::field::Wrestler::state_steps };
    }
    nm::HybridNativeCell<nm::field::Wrestler::stamina_t> stamina() const noexcept {
        return { rec_ ? &rec_->stamina : nullptr, a + nm::field::Wrestler::stamina };
    }
    nm::HybridNativeCell<nm::field::Wrestler::stamina_max_t> stamina_max() const noexcept {
        return { rec_ ? &rec_->stamina_max : nullptr, a + nm::field::Wrestler::stamina_max };
    }
    nm::HybridNativeCell<nm::field::Wrestler::spirit_t> spirit() const noexcept {
        return { rec_ ? &rec_->spirit : nullptr, a + nm::field::Wrestler::spirit };
    }
    nm::HybridNativeCell<nm::field::Wrestler::special_timer_t> special_timer() const noexcept {
        return { rec_ ? &rec_->special_timer : nullptr, a + nm::field::Wrestler::special_timer };
    }
    nm::HybridNativeCell<nm::field::Wrestler::slide_steps_t> slide_steps() const noexcept {
        return { rec_ ? &rec_->slide_steps : nullptr, a + nm::field::Wrestler::slide_steps };
    }
    nm::HybridNativeCell<nm::field::Wrestler::down_timer_t> down_timer() const noexcept {
        return { rec_ ? &rec_->down_timer : nullptr, a + nm::field::Wrestler::down_timer };
    }
    nm::HybridNativeCell<nm::field::Wrestler::spirit_floor_t> spirit_floor() const noexcept {
        return { rec_ ? &rec_->spirit_floor : nullptr, a + nm::field::Wrestler::spirit_floor };
    }
    nm::HybridNativeCell<nm::field::Wrestler::unknown_b8_t> unknown_b8() const noexcept {
        return { rec_ ? &rec_->unknown_b8 : nullptr, a + nm::field::Wrestler::unknown_b8 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::times_pinned_t> times_pinned() const noexcept {
        return { rec_ ? &rec_->times_pinned : nullptr, a + nm::field::Wrestler::times_pinned };
    }
    nm::HybridNativeCell<nm::field::Wrestler::unknown_bc_t> unknown_bc() const noexcept {
        return { rec_ ? &rec_->unknown_bc : nullptr, a + nm::field::Wrestler::unknown_bc };
    }
    nm::HybridNativeCell<nm::field::Wrestler::punishment_count_t> punishment_count() const noexcept {
        return { rec_ ? &rec_->punishment_count : nullptr, a + nm::field::Wrestler::punishment_count };
    }
    nm::HybridNativeCell<nm::field::Wrestler::meter_bit5_timer_t> meter_bit5_timer() const noexcept {
        return { rec_ ? &rec_->meter_bit5_timer : nullptr, a + nm::field::Wrestler::meter_bit5_timer };
    }
    nm::HybridNativeCell<nm::field::Wrestler::unknown_c4_t> unknown_c4() const noexcept {
        return { rec_ ? &rec_->unknown_c4 : nullptr, a + nm::field::Wrestler::unknown_c4 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::rest_counter_t> rest_counter() const noexcept {
        return { rec_ ? &rec_->rest_counter : nullptr, a + nm::field::Wrestler::rest_counter };
    }
    nm::HybridNativeCell<nm::field::Wrestler::lying_hit_total_t> lying_hit_total() const noexcept {
        return { rec_ ? &rec_->lying_hit_total : nullptr, a + nm::field::Wrestler::lying_hit_total };
    }
    nm::HybridNativeCell<nm::field::Wrestler::corner_t> corner() const noexcept {
        return { rec_ ? &rec_->corner : nullptr, a + nm::field::Wrestler::corner };
    }
    nm::HybridNativeCell<nm::field::Wrestler::recovery_level_t> recovery_level() const noexcept {
        return { rec_ ? &rec_->recovery_level : nullptr, a + nm::field::Wrestler::recovery_level };
    }
    nm::HybridNativeCell<nm::field::Wrestler::flight_frames_t> flight_frames() const noexcept {
        return { rec_ ? &rec_->flight_frames : nullptr, a + nm::field::Wrestler::flight_frames };
    }
    nm::HybridNativeCell<nm::field::Wrestler::turn_steps_t> turn_steps() const noexcept {
        return { rec_ ? &rec_->turn_steps : nullptr, a + nm::field::Wrestler::turn_steps };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_value_t> move_value() const noexcept {
        return { rec_ ? &rec_->move_value : nullptr, a + nm::field::Wrestler::move_value };
    }
    nm::HybridNativeCell<nm::field::Wrestler::rumble_entrant_t> rumble_entrant() const noexcept {
        return { rec_ ? &rec_->rumble_entrant : nullptr, a + nm::field::Wrestler::rumble_entrant };
    }
    nm::HybridNativeCell<nm::field::Wrestler::unknown_da_t> unknown_da() const noexcept {
        return { rec_ ? &rec_->unknown_da : nullptr, a + nm::field::Wrestler::unknown_da };
    }
    nm::HybridNativeCell<nm::field::Wrestler::legal_time_t> legal_time() const noexcept {
        return { rec_ ? &rec_->legal_time : nullptr, a + nm::field::Wrestler::legal_time };
    }
    nm::HybridNativeCell<nm::field::Wrestler::tag_stamina_t> tag_stamina() const noexcept {
        return { rec_ ? &rec_->tag_stamina : nullptr, a + nm::field::Wrestler::tag_stamina };
    }
    nm::HybridNativeCell<nm::field::Wrestler::climb_hold_steps_t> climb_hold_steps() const noexcept {
        return { rec_ ? &rec_->climb_hold_steps : nullptr, a + nm::field::Wrestler::climb_hold_steps };
    }
    nm::HybridNativeCell<nm::field::Wrestler::ended_pose_t> ended_pose() const noexcept {
        return { rec_ ? &rec_->ended_pose : nullptr, a + nm::field::Wrestler::ended_pose };
    }
    nm::HybridNativeCell<nm::field::Wrestler::timed_flag_t> timed_flag() const noexcept {
        return { rec_ ? &rec_->timed_flag : nullptr, a + nm::field::Wrestler::timed_flag };
    }
    nm::HybridNativeCell<nm::field::Wrestler::roll_factor_t> roll_factor() const noexcept {
        return { rec_ ? &rec_->roll_factor : nullptr, a + nm::field::Wrestler::roll_factor };
    }
    nm::HybridNativeCell<nm::field::Wrestler::lying_hit_count_t> lying_hit_count() const noexcept {
        return { rec_ ? &rec_->lying_hit_count : nullptr, a + nm::field::Wrestler::lying_hit_count };
    }
    nm::HybridNativeCell<nm::field::Wrestler::hurt_part_t> hurt_part() const noexcept {
        return { rec_ ? &rec_->hurt_part : nullptr, a + nm::field::Wrestler::hurt_part };
    }
    nm::HybridNativeCell<nm::field::Wrestler::unknown_e8_t> unknown_e8() const noexcept {
        return { rec_ ? &rec_->unknown_e8 : nullptr, a + nm::field::Wrestler::unknown_e8 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::control_flags_t> control_flags() const noexcept {
        return { rec_ ? &rec_->control_flags : nullptr, a + nm::field::Wrestler::control_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::dive_flags_t> dive_flags() const noexcept {
        return { rec_ ? &rec_->dive_flags : nullptr, a + nm::field::Wrestler::dive_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::grapple_flags_t> grapple_flags() const noexcept {
        return { rec_ ? &rec_->grapple_flags : nullptr, a + nm::field::Wrestler::grapple_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::posture_t> posture() const noexcept {
        return { rec_ ? &rec_->posture : nullptr, a + nm::field::Wrestler::posture };
    }
    nm::HybridNativeCell<nm::field::Wrestler::attack_input_t> attack_input() const noexcept {
        return { rec_ ? &rec_->attack_input : nullptr, a + nm::field::Wrestler::attack_input };
    }
    nm::HybridNativeCell<nm::field::Wrestler::meter_flags_t> meter_flags() const noexcept {
        return { rec_ ? &rec_->meter_flags : nullptr, a + nm::field::Wrestler::meter_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::held_flags_t> held_flags() const noexcept {
        return { rec_ ? &rec_->held_flags : nullptr, a + nm::field::Wrestler::held_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::tie_up_bits_t> tie_up_bits() const noexcept {
        return { rec_ ? &rec_->tie_up_bits : nullptr, a + nm::field::Wrestler::tie_up_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::run_in_bits_t> run_in_bits() const noexcept {
        return { rec_ ? &rec_->run_in_bits : nullptr, a + nm::field::Wrestler::run_in_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::tag_flags_t> tag_flags() const noexcept {
        return { rec_ ? &rec_->tag_flags : nullptr, a + nm::field::Wrestler::tag_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::look_bits_t> look_bits() const noexcept {
        return { rec_ ? &rec_->look_bits : nullptr, a + nm::field::Wrestler::look_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::turnbuckle_bits_t> turnbuckle_bits() const noexcept {
        return { rec_ ? &rec_->turnbuckle_bits : nullptr, a + nm::field::Wrestler::turnbuckle_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::state_byte_f5_t> state_byte_f5() const noexcept {
        return { rec_ ? &rec_->state_byte_f5 : nullptr, a + nm::field::Wrestler::state_byte_f5 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::state_bits_f6_t> state_bits_f6() const noexcept {
        return { rec_ ? &rec_->state_bits_f6 : nullptr, a + nm::field::Wrestler::state_bits_f6 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::cage_bits_t> cage_bits() const noexcept {
        return { rec_ ? &rec_->cage_bits : nullptr, a + nm::field::Wrestler::cage_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::rumble_index_t> rumble_index() const noexcept {
        return { rec_ ? &rec_->rumble_index : nullptr, a + nm::field::Wrestler::rumble_index };
    }
    nm::HybridNativeCell<nm::field::Wrestler::x_t> x() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::Wrestler::x };
    }
    nm::HybridNativeCell<nm::field::Wrestler::y_t> y() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::Wrestler::y };
    }
    nm::HybridNativeCell<nm::field::Wrestler::z_t> z() const noexcept {
        return { rec_ ? &rec_->z : nullptr, a + nm::field::Wrestler::z };
    }
    nm::HybridNativeCell<nm::field::Wrestler::angle_108_t> angle_108() const noexcept {
        return { rec_ ? &rec_->angle_108 : nullptr, a + nm::field::Wrestler::angle_108 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::facing_t> facing() const noexcept {
        return { rec_ ? &rec_->facing : nullptr, a + nm::field::Wrestler::facing };
    }
    nm::HybridNativeCell<nm::field::Wrestler::angle_110_t> angle_110() const noexcept {
        return { rec_ ? &rec_->angle_110 : nullptr, a + nm::field::Wrestler::angle_110 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_x_t> body_x() const noexcept {
        return { rec_ ? &rec_->body_pts[0] : nullptr, a + nm::field::Wrestler::body_x };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_y_t> body_y() const noexcept {
        return { rec_ ? &rec_->body_pts[1] : nullptr, a + nm::field::Wrestler::body_y };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_z_t> body_z() const noexcept {
        return { rec_ ? &rec_->body_pts[2] : nullptr, a + nm::field::Wrestler::body_z };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_target_x_t> walk_target_x() const noexcept {
        return { rec_ ? &rec_->walk_target_x : nullptr, a + nm::field::Wrestler::walk_target_x };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_target_y_t> walk_target_y() const noexcept {
        return { rec_ ? &rec_->walk_target_y : nullptr, a + nm::field::Wrestler::walk_target_y };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_target_z_t> walk_target_z() const noexcept {
        return { rec_ ? &rec_->walk_target_z : nullptr, a + nm::field::Wrestler::walk_target_z };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_mid_x_t> walk_mid_x() const noexcept {
        return { rec_ ? &rec_->walk_mid_x : nullptr, a + nm::field::Wrestler::walk_mid_x };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_mid_y_t> walk_mid_y() const noexcept {
        return { rec_ ? &rec_->walk_mid_y : nullptr, a + nm::field::Wrestler::walk_mid_y };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_mid_z_t> walk_mid_z() const noexcept {
        return { rec_ ? &rec_->walk_mid_z : nullptr, a + nm::field::Wrestler::walk_mid_z };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_end_x_t> walk_end_x() const noexcept {
        return { rec_ ? &rec_->walk_end_x : nullptr, a + nm::field::Wrestler::walk_end_x };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_end_y_t> walk_end_y() const noexcept {
        return { rec_ ? &rec_->walk_end_y : nullptr, a + nm::field::Wrestler::walk_end_y };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_end_z_t> walk_end_z() const noexcept {
        return { rec_ ? &rec_->walk_end_z : nullptr, a + nm::field::Wrestler::walk_end_z };
    }
    nm::HybridNativeCell<nm::field::Wrestler::slide_x_t> slide_x() const noexcept {
        return { rec_ ? &rec_->slide_x : nullptr, a + nm::field::Wrestler::slide_x };
    }
    nm::HybridNativeCell<nm::field::Wrestler::dive_height_step_t> dive_height_step() const noexcept {
        return { rec_ ? &rec_->dive_height_step : nullptr, a + nm::field::Wrestler::dive_height_step };
    }
    nm::HybridNativeCell<nm::field::Wrestler::slide_z_t> slide_z() const noexcept {
        return { rec_ ? &rec_->slide_z : nullptr, a + nm::field::Wrestler::slide_z };
    }
    nm::HybridNativeCell<nm::field::Wrestler::slide_turn_t> slide_turn() const noexcept {
        return { rec_ ? &rec_->slide_turn : nullptr, a + nm::field::Wrestler::slide_turn };
    }
    nm::HybridNativeCell<nm::field::Wrestler::landing_x_t> landing_x() const noexcept {
        return { rec_ ? &rec_->landing_x : nullptr, a + nm::field::Wrestler::landing_x };
    }
    nm::HybridNativeCell<nm::field::Wrestler::landing_y_t> landing_y() const noexcept {
        return { rec_ ? &rec_->landing_y : nullptr, a + nm::field::Wrestler::landing_y };
    }
    nm::HybridNativeCell<nm::field::Wrestler::landing_z_t> landing_z() const noexcept {
        return { rec_ ? &rec_->landing_z : nullptr, a + nm::field::Wrestler::landing_z };
    }
    nm::HybridNativeCell<nm::field::Wrestler::join_heading_t> join_heading() const noexcept {
        return { rec_ ? &rec_->join_heading : nullptr, a + nm::field::Wrestler::join_heading };
    }
    nm::HybridNativeCell<nm::field::Wrestler::target_distance_t> target_distance() const noexcept {
        return { rec_ ? &rec_->target_distance : nullptr, a + nm::field::Wrestler::target_distance };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_progress_t> walk_progress() const noexcept {
        return { rec_ ? &rec_->walk_progress : nullptr, a + nm::field::Wrestler::walk_progress };
    }
    nm::HybridNativeCell<nm::field::Wrestler::walk_progress_step_t> walk_progress_step() const noexcept {
        return { rec_ ? &rec_->walk_progress_step : nullptr, a + nm::field::Wrestler::walk_progress_step };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_part_health_t> body_part_health() const noexcept {
        return { rec_ ? &rec_->body_part_health[0] : nullptr, a + nm::field::Wrestler::body_part_health };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_part_health_1_t> body_part_health_1() const noexcept {
        return { rec_ ? &rec_->body_part_health[1] : nullptr, a + nm::field::Wrestler::body_part_health_1 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_part_health_2_t> body_part_health_2() const noexcept {
        return { rec_ ? &rec_->body_part_health[2] : nullptr, a + nm::field::Wrestler::body_part_health_2 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_part_health_3_t> body_part_health_3() const noexcept {
        return { rec_ ? &rec_->body_part_health[3] : nullptr, a + nm::field::Wrestler::body_part_health_3 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_part_health_4_t> body_part_health_4() const noexcept {
        return { rec_ ? &rec_->body_part_health[4] : nullptr, a + nm::field::Wrestler::body_part_health_4 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_part_health_5_t> body_part_health_5() const noexcept {
        return { rec_ ? &rec_->body_part_health[5] : nullptr, a + nm::field::Wrestler::body_part_health_5 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::vertical_speed_t> vertical_speed() const noexcept {
        return { rec_ ? &rec_->vertical_speed : nullptr, a + nm::field::Wrestler::vertical_speed };
    }
    nm::HybridNativeCell<nm::field::Wrestler::gravity_t> gravity() const noexcept {
        return { rec_ ? &rec_->gravity : nullptr, a + nm::field::Wrestler::gravity };
    }
    nm::HybridNativeGuestPtrCell match_info() const noexcept {
        return { rec_ ? &rec_->match_info.addr : nullptr, a + nm::field::Wrestler::match_info };
    }
    nm::HybridNativeCell<nm::field::Wrestler::anim_record_t> anim_record() const noexcept {
        return { rec_ ? &rec_->anim_rec[0] : nullptr, a + nm::field::Wrestler::anim_record };
    }
    nm::HybridNativeCell<nm::field::Wrestler::anim_param_t> anim_param() const noexcept {
        return { rec_ ? &rec_->anim_rec[4] : nullptr, a + nm::field::Wrestler::anim_param };
    }
    nm::HybridNativeCell<nm::field::Wrestler::end_level_t> end_level() const noexcept {
        return { rec_ ? &rec_->anim_rec[6] : nullptr, a + nm::field::Wrestler::end_level };
    }
    nm::HybridNativeCell<nm::field::Wrestler::end_pose_t> end_pose() const noexcept {
        return { rec_ ? &rec_->anim_rec[7] : nullptr, a + nm::field::Wrestler::end_pose };
    }
    nm::HybridNativeCell<nm::field::Wrestler::window_start_frame_t> window_start_frame() const noexcept {
        return { rec_ ? &rec_->anim_rec[8] : nullptr, a + nm::field::Wrestler::window_start_frame };
    }
    nm::HybridNativeCell<nm::field::Wrestler::window_end_frame_t> window_end_frame() const noexcept {
        return { rec_ ? &rec_->anim_rec[9] : nullptr, a + nm::field::Wrestler::window_end_frame };
    }
    nm::HybridNativeCell<nm::field::Wrestler::effect_kind_t> effect_kind() const noexcept {
        return { rec_ ? &rec_->anim_rec[12] : nullptr, a + nm::field::Wrestler::effect_kind };
    }
    nm::HybridNativeCell<nm::field::Wrestler::effect_frame_t> effect_frame() const noexcept {
        return { rec_ ? &rec_->anim_rec[13] : nullptr, a + nm::field::Wrestler::effect_frame };
    }
    nm::HybridNativeCell<nm::field::Wrestler::anim_byte_2f6_t> anim_byte_2f6() const noexcept {
        return { rec_ ? &rec_->anim_rec[14] : nullptr, a + nm::field::Wrestler::anim_byte_2f6 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::join_frame_t> join_frame() const noexcept {
        return { rec_ ? &rec_->anim_rec[16] : nullptr, a + nm::field::Wrestler::join_frame };
    }
    nm::HybridNativeCell<nm::field::Wrestler::anim_byte_2f9_t> anim_byte_2f9() const noexcept {
        return { rec_ ? &rec_->anim_rec[17] : nullptr, a + nm::field::Wrestler::anim_byte_2f9 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::takeoff_frames_t> takeoff_frames() const noexcept {
        return { rec_ ? &rec_->anim_rec[18] : nullptr, a + nm::field::Wrestler::takeoff_frames };
    }
    nm::HybridNativeCell<nm::field::Wrestler::landing_frames_t> landing_frames() const noexcept {
        return { rec_ ? &rec_->anim_rec[19] : nullptr, a + nm::field::Wrestler::landing_frames };
    }
    nm::HybridNativeCell<nm::field::Wrestler::impact_frame_t> impact_frame() const noexcept {
        return { rec_ ? &rec_->anim_rec[21] : nullptr, a + nm::field::Wrestler::impact_frame };
    }
    nm::HybridNativeCell<nm::field::Wrestler::file_frames_t> file_frames() const noexcept {
        return { rec_ ? &rec_->file_frames : nullptr, a + nm::field::Wrestler::file_frames };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_owner_t> move_owner() const noexcept {
        return { rec_ ? &rec_->move_owner : nullptr, a + nm::field::Wrestler::move_owner };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_306_t> move_306() const noexcept {
        return { rec_ ? &rec_->move_306 : nullptr, a + nm::field::Wrestler::move_306 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_index_t> move_index() const noexcept {
        return { rec_ ? &rec_->move_index : nullptr, a + nm::field::Wrestler::move_index };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_t> move() const noexcept {
        return { rec_ ? &rec_->move : nullptr, a + nm::field::Wrestler::move };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_variant_t> move_variant() const noexcept {
        return { rec_ ? &rec_->move_variant : nullptr, a + nm::field::Wrestler::move_variant };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_30e_t> move_30e() const noexcept {
        return { rec_ ? &rec_->move_30e : nullptr, a + nm::field::Wrestler::move_30e };
    }
    nm::HybridNativeGuestPtrCell move_record() const noexcept {
        return { rec_ ? &rec_->move_record.addr : nullptr, a + nm::field::Wrestler::move_record };
    }
    nm::HybridNativeCell<nm::field::Wrestler::taken_move_owner_t> taken_move_owner() const noexcept {
        return { rec_ ? &rec_->taken_move_owner : nullptr, a + nm::field::Wrestler::taken_move_owner };
    }
    nm::HybridNativeCell<nm::field::Wrestler::taken_move_306_t> taken_move_306() const noexcept {
        return { rec_ ? &rec_->taken_move_306 : nullptr, a + nm::field::Wrestler::taken_move_306 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::taken_move_index_t> taken_move_index() const noexcept {
        return { rec_ ? &rec_->taken_move_index : nullptr, a + nm::field::Wrestler::taken_move_index };
    }
    nm::HybridNativeCell<nm::field::Wrestler::taken_move_t> taken_move() const noexcept {
        return { rec_ ? &rec_->taken_move : nullptr, a + nm::field::Wrestler::taken_move };
    }
    nm::HybridNativeCell<nm::field::Wrestler::taken_move_variant_t> taken_move_variant() const noexcept {
        return { rec_ ? &rec_->taken_move_variant : nullptr, a + nm::field::Wrestler::taken_move_variant };
    }
    nm::HybridNativeCell<nm::field::Wrestler::taken_move_30e_t> taken_move_30e() const noexcept {
        return { rec_ ? &rec_->taken_move_30e : nullptr, a + nm::field::Wrestler::taken_move_30e };
    }
    nm::HybridNativeBitCastCell<s8, u8> move_damage_scale() const noexcept {
        return { rec_ ? &rec_->taken_rec[6] : nullptr, a + nm::field::Wrestler::move_damage_scale };
    }
    nm::HybridNativeBitCastCell<s8, u8> thrown_hit_height() const noexcept {
        return { rec_ ? &rec_->taken_rec[17] : nullptr, a + nm::field::Wrestler::thrown_hit_height };
    }
    nm::HybridNativeBitCastCell<s8, u8> unknown_337() const noexcept {
        return { rec_ ? &rec_->taken_rec[23] : nullptr, a + nm::field::Wrestler::unknown_337 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::taken_record_flags_t> taken_record_flags() const noexcept {
        return { rec_ ? &rec_->taken_record_flags : nullptr, a + nm::field::Wrestler::taken_record_flags };
    }
    nm::HybridNativeCell<nm::field::Wrestler::move_tally_t> move_tally() const noexcept {
        return { rec_ ? &rec_->move_tally : nullptr, a + nm::field::Wrestler::move_tally };
    }
    nm::HybridNativeGuestPtrCell nearest_wall() const noexcept {
        return { rec_ ? &rec_->nearest_wall.addr : nullptr, a + nm::field::Wrestler::nearest_wall };
    }
    nm::HybridNativeGuestPtrCell second_wall() const noexcept {
        return { rec_ ? &rec_->second_wall.addr : nullptr, a + nm::field::Wrestler::second_wall };
    }
    nm::HybridNativeCell<nm::field::Wrestler::zone_override_t> zone_override() const noexcept {
        return { rec_ ? &rec_->zone_override : nullptr, a + nm::field::Wrestler::zone_override };
    }
    nm::HybridNativeGuestPtrCell pull_wall() const noexcept {
        return { rec_ ? &rec_->pull_wall.addr : nullptr, a + nm::field::Wrestler::pull_wall };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_point_x() const noexcept {
        return { rec_ ? &rec_->body_pts[48] : nullptr, a + nm::field::Wrestler::grab_point_x };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_point_y() const noexcept {
        return { rec_ ? &rec_->body_pts[49] : nullptr, a + nm::field::Wrestler::grab_point_y };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_point_z() const noexcept {
        return { rec_ ? &rec_->body_pts[50] : nullptr, a + nm::field::Wrestler::grab_point_z };
    }
    nm::HybridNativeBitCastCell<s16, u16> last_hit_move_id() const noexcept {
        return { rec_ ? &rec_->taken_move_30e : nullptr, a + nm::field::Wrestler::last_hit_move_id };
    }
    nm::HybridNativeBitCastCell<s8, u8> alt_damage_scale() const noexcept {
        return { rec_ ? &rec_->taken_rec[27] : nullptr, a + nm::field::Wrestler::alt_damage_scale };
    }
    nm::HybridNativeCell<nm::field::Wrestler::alt_damage_move_id_t> alt_damage_move_id() const noexcept {
        return { rec_ ? &rec_->alt_damage_move_id : nullptr, a + nm::field::Wrestler::alt_damage_move_id };
    }
    nm::HybridNativeCell<nm::field::Wrestler::speed_154_t> speed_154() const noexcept {
        return { rec_ ? &rec_->body_pts[13] : nullptr, a + nm::field::Wrestler::speed_154 };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_x_180() const noexcept {
        return { rec_ ? &rec_->body_pts[24] : nullptr, a + nm::field::Wrestler::grab_x_180 };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_y_184() const noexcept {
        return { rec_ ? &rec_->body_pts[25] : nullptr, a + nm::field::Wrestler::grab_y_184 };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_z_188() const noexcept {
        return { rec_ ? &rec_->body_pts[26] : nullptr, a + nm::field::Wrestler::grab_z_188 };
    }
    nm::HybridNativeBitCastCell<s32, f32> target_x_1ec() const noexcept {
        return { rec_ ? &rec_->body_pts[51] : nullptr, a + nm::field::Wrestler::target_x_1ec };
    }
    nm::HybridNativeBitCastCell<s32, f32> target_y_1f0() const noexcept {
        return { rec_ ? &rec_->body_pts[52] : nullptr, a + nm::field::Wrestler::target_y_1f0 };
    }
    nm::HybridNativeBitCastCell<s32, f32> target_z_1f4() const noexcept {
        return { rec_ ? &rec_->body_pts[53] : nullptr, a + nm::field::Wrestler::target_z_1f4 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::word_2ac_t> word_2ac() const noexcept {
        return { rec_ ? &rec_->word_2ac : nullptr, a + nm::field::Wrestler::word_2ac };
    }
    nm::HybridNativeCell<nm::field::Wrestler::word_2b4_t> word_2b4() const noexcept {
        return { rec_ ? &rec_->word_2b4 : nullptr, a + nm::field::Wrestler::word_2b4 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::flag_2fc_t> flag_2fc() const noexcept {
        return { rec_ ? &rec_->anim_rec[20] : nullptr, a + nm::field::Wrestler::flag_2fc };
    }
    nm::HybridNativeBeTwoHalvesCell<s32, u16, u16> flags_80_word() const noexcept {
        return { rec_ ? &rec_->flags_80 : nullptr, rec_ ? &rec_->area_bits : nullptr, a + nm::field::Wrestler::flags_80_word };
    }
    nm::HybridNativeBitCastCell<s32, f32> x_bits() const noexcept {
        return { rec_ ? &rec_->x : nullptr, a + nm::field::Wrestler::x_bits };
    }
    nm::HybridNativeBitCastCell<s32, f32> y_bits() const noexcept {
        return { rec_ ? &rec_->y : nullptr, a + nm::field::Wrestler::y_bits };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_quad_x_t> body_quad_x() const noexcept {
        return { rec_ ? &rec_->body_quad_x : nullptr, a + nm::field::Wrestler::body_quad_x };
    }
    nm::HybridNativeCell<nm::field::Wrestler::body_quad_z_t> body_quad_z() const noexcept {
        return { rec_ ? &rec_->body_quad_z : nullptr, a + nm::field::Wrestler::body_quad_z };
    }
    nm::HybridNativeBitCastCell<s32, f32> body_x_bits() const noexcept {
        return { rec_ ? &rec_->body_pts[0] : nullptr, a + nm::field::Wrestler::body_x_bits };
    }
    nm::HybridNativeBitCastCell<s32, f32> body_y_bits() const noexcept {
        return { rec_ ? &rec_->body_pts[1] : nullptr, a + nm::field::Wrestler::body_y_bits };
    }
    nm::HybridNativeBitCastCell<s8, u8> damage_flag_32b() const noexcept {
        return { rec_ ? &rec_->taken_rec[11] : nullptr, a + nm::field::Wrestler::damage_flag_32b };
    }
    nm::HybridNativeBitCastCell<s8, u8> damage_flag_32c() const noexcept {
        return { rec_ ? &rec_->taken_rec[12] : nullptr, a + nm::field::Wrestler::damage_flag_32c };
    }
    nm::HybridNativeCell<nm::field::Wrestler::height_1cc_t> height_1cc() const noexcept {
        return { rec_ ? &rec_->body_pts[43] : nullptr, a + nm::field::Wrestler::height_1cc };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_1f8() const noexcept {
        return { rec_ ? &rec_->body_pts[54] : nullptr, a + nm::field::Wrestler::grab_1f8 };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_1fc() const noexcept {
        return { rec_ ? &rec_->body_pts[55] : nullptr, a + nm::field::Wrestler::grab_1fc };
    }
    nm::HybridNativeBitCastCell<s32, f32> grab_200() const noexcept {
        return { rec_ ? &rec_->body_pts[56] : nullptr, a + nm::field::Wrestler::grab_200 };
    }
    nm::HybridNativeBeWordByteCell<s8, f32, 1u> body_part_flag() const noexcept {
        return { rec_ ? &rec_->walk_progress_step : nullptr, a + nm::field::Wrestler::body_part_flag };
    }
    nm::HybridNativeBeByteAnd3BytesCell anim_record_w() const noexcept {
        return { rec_ ? &rec_->anim_rec[0] : nullptr, rec_ ? reinterpret_cast<std::array<u8, 3>*>(&rec_->anim_rec[1]) : nullptr, a + nm::field::Wrestler::anim_record_w };
    }
    nm::HybridNativeBitCastCell<s8, u8> part_state_332() const noexcept {
        return { rec_ ? &rec_->taken_rec[18] : nullptr, a + nm::field::Wrestler::part_state_332 };
    }
    nm::HybridNativeBeWordByteCell<u8, s32, 3u> byte_67() const noexcept {
        return { rec_ ? &rec_->body_quadrant : nullptr, a + nm::field::Wrestler::byte_67 };
    }
    nm::HybridNativeBeHighByteCell<s8, u16> byte_94_s() const noexcept {
        return { rec_ ? &rec_->match_flags : nullptr, a + nm::field::Wrestler::byte_94_s };
    }
    nm::HybridNativeCell<nm::field::Wrestler::word_9e_t> word_9e() const noexcept {
        return { rec_ ? &rec_->slot : nullptr, a + nm::field::Wrestler::word_9e };
    }
    nm::HybridNativeBitCastCell<s16, u16> superstar_s() const noexcept {
        return { rec_ ? &rec_->superstar : nullptr, a + nm::field::Wrestler::superstar_s };
    }
    nm::HybridNativeBeWordByteCell<s8, f32, 0u> body_part_flag_c4() const noexcept {
        return { rec_ ? &rec_->body_part_health[0] : nullptr, a + nm::field::Wrestler::body_part_flag_c4 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::down_time_2ec_t> down_time_2ec() const noexcept {
        return { rec_ ? &rec_->anim_rec[4] : nullptr, a + nm::field::Wrestler::down_time_2ec };
    }
    nm::HybridNativeBitCastCell<s32, u32> word_348() const noexcept {
        return { rec_ ? &rec_->nearest_wall.addr : nullptr, a + nm::field::Wrestler::word_348 };
    }
    nm::HybridNativeBeHighHalfCell<s16, s32> slot_flag_8() const noexcept {
        return { rec_ ? &rec_->target_slot : nullptr, a + nm::field::Wrestler::slot_flag_8 };
    }
    nm::HybridNativeCell<nm::field::Wrestler::pos_y_118_t> pos_y_118() const noexcept {
        return { rec_ ? &rec_->pos_y_118 : nullptr, a + nm::field::Wrestler::pos_y_118 };
    }
    nm::HybridNativeBeHighHalfCell<u16, s32> anim_file_1c8() const noexcept {
        return { rec_ ? reinterpret_cast<s32*>(&rec_->body_pts[42]) : nullptr, a + nm::field::Wrestler::anim_file_1c8 };
    }
    nm::HybridNativeBitCastCell<s32, f32> z_bits() const noexcept {
        return { rec_ ? &rec_->z : nullptr, a + nm::field::Wrestler::z };
    }
    nm::HybridNativeBitCastCell<s32, f32> slide_x_i() const noexcept {
        return { rec_ ? &rec_->slide_x : nullptr, a + nm::field::Wrestler::slide_x };
    }
    nm::HybridNativeBitCastCell<s32, f32> dive_height_step_i() const noexcept {
        return { rec_ ? &rec_->dive_height_step : nullptr, a + nm::field::Wrestler::dive_height_step };
    }
    nm::HybridNativeBitCastCell<s32, f32> slide_z_i() const noexcept {
        return { rec_ ? &rec_->slide_z : nullptr, a + nm::field::Wrestler::slide_z };
    }
    nm::HybridNativeBitCastCell<f32, s32> contact_44_f() const noexcept {
        return { rec_ ? &rec_->contact_44 : nullptr, a + nm::field::Wrestler::contact_44 };
    }
    nm::HybridNativeBitCastCell<s32, f32> body_z_bits() const noexcept {
        return { rec_ ? &rec_->body_pts[2] : nullptr, a + nm::field::Wrestler::body_z };
    }
    nm::HybridNativeCell<u8> byte_f9() const noexcept {
        return { rec_ ? &rec_->byte_f9 : nullptr, a + 0xF9u };
    }
    nm::HybridNativeBitCastCell<s8, u8> byte_f9_s() const noexcept {
        return { rec_ ? &rec_->byte_f9 : nullptr, a + 0xF9u };
    }
    nm::HybridNativeBeTwoHalvesCell<s32, u16, u16> word_84() const noexcept {
        return { rec_ ? &rec_->state_counter : nullptr, rec_ ? &rec_->run_flags : nullptr, a + 0x84u };
    }
    nm::HybridNativeBeHighByteCell<u8, u16> flags_8a_hi8() const noexcept {
        return { rec_ ? &rec_->flags_8a : nullptr, a + 0x8Au };
    }
    nm::HybridNativeBeTwoHalvesCell<s32, u16, u16> word_94() const noexcept {
        return { rec_ ? &rec_->match_flags : nullptr, rec_ ? &rec_->tag_bits : nullptr, a + 0x94u };
    }
    nm::HybridNativeBeTwoHalvesCell<s32, u16, s16> word_9c() const noexcept {
        return { rec_ ? &rec_->break_flags : nullptr, rec_ ? &rec_->slot : nullptr, a + 0x9Cu };
    }
    nm::HybridNativeBeLowHalfCell<s16, s32> ladder_lo16() const noexcept {
        return { rec_ ? &rec_->ladder : nullptr, a + 0x3Eu };
    }
    nm::HybridNativeBeHighByteCell<u8, s16> file_frames_hi8() const noexcept {
        return { rec_ ? &rec_->file_frames : nullptr, a + 0x302u };
    }
    nm::HybridNativeCell<f32> body_part_health_at(u32 idx) const noexcept {
        return { (rec_ && idx < 6u) ? &rec_->body_part_health[idx] : nullptr, a + 0x2C4u + idx * 4u };
    }
    nm::HybridNativeBitCastCell<s8, u8> part_state_332_at(u32 idx) const noexcept {
        return { (rec_ && idx < 10u) ? &rec_->taken_rec[18u + idx] : nullptr, a + 0x332u + idx };
    }
    nm::HybridNativeCell<u8> anim_rec_byte(u32 idx) const noexcept {
        return { (rec_ && idx < 0x1Au) ? &rec_->anim_rec[idx] : nullptr, a + 0x2E8u + idx };
    }
    nm::HybridNativeCell<u8> taken_rec_byte(u32 idx) const noexcept {
        return { (rec_ && idx < 0x1Cu) ? &rec_->taken_rec[idx] : nullptr, a + 0x320u + idx };
    }
    nm::HybridNativeCell<f32> body_pt(u32 idx) const noexcept {
        return { (rec_ && idx < 81u) ? &rec_->body_pts[idx] : nullptr, a + 0x120u + idx * 4u };
    }
};

// === Supplementary record views and partial views ===

// QuadSpanView -- Start / end span pair.
struct QuadSpanView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr QuadSpanView from(u32 addr) { return QuadSpanView(addr); }
    static inline QuadSpanView from(P<void> p) { return QuadSpanView(p.a); }
    template <class T> static inline QuadSpanView from(P<T> p) { return QuadSpanView(p.a); }
    Ref<nm::field::QuadSpan::start_t> start() const { return at<nm::field::QuadSpan::start_t>(nm::field::QuadSpan::start); }
    Ref<nm::field::QuadSpan::end_t> end() const { return at<nm::field::QuadSpan::end_t>(nm::field::QuadSpan::end); }
};

// AbilityProfileView -- Unpacked ability profile: fighting-style and stat values.
struct AbilityProfileView : ViewBase {
    NM_CACHED_VIEW_CTORS(AbilityProfileView, nm::native_data::MatchInfo, nm::state::match_info_at(a))
    nm::HybridNativeBitCastCell<s8, u8> byte_at(u32 idx) const noexcept {
        return { (rec_ && idx < 0x1Bu) ? &rec_->bytes_00_1a[idx] : nullptr, a + idx };
    }
    nm::HybridNativeCell<nm::field::AbilityProfile::style_0_t> style_0() const noexcept { return { rec_ ? &rec_->bytes_00_1a[0] : nullptr, a + nm::field::AbilityProfile::style_0 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::style_1_t> style_1() const noexcept { return { rec_ ? &rec_->bytes_00_1a[1] : nullptr, a + nm::field::AbilityProfile::style_1 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::style_2_t> style_2() const noexcept { return { rec_ ? &rec_->bytes_00_1a[2] : nullptr, a + nm::field::AbilityProfile::style_2 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::style_3_t> style_3() const noexcept { return { rec_ ? &rec_->bytes_00_1a[3] : nullptr, a + nm::field::AbilityProfile::style_3 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::style_4_t> style_4() const noexcept { return { rec_ ? &rec_->bytes_00_1a[4] : nullptr, a + nm::field::AbilityProfile::style_4 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::style_5_t> style_5() const noexcept { return { rec_ ? &rec_->bytes_00_1a[5] : nullptr, a + nm::field::AbilityProfile::style_5 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::style_6_t> style_6() const noexcept { return { rec_ ? &rec_->bytes_00_1a[6] : nullptr, a + nm::field::AbilityProfile::style_6 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::style_7_t> style_7() const noexcept { return { rec_ ? &rec_->bytes_00_1a[7] : nullptr, a + nm::field::AbilityProfile::style_7 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_0_t> stat_0() const noexcept { return { rec_ ? &rec_->bytes_00_1a[8] : nullptr, a + nm::field::AbilityProfile::stat_0 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_1_t> stat_1() const noexcept { return { rec_ ? &rec_->bytes_00_1a[9] : nullptr, a + nm::field::AbilityProfile::stat_1 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_2_t> stat_2() const noexcept { return { rec_ ? &rec_->bytes_00_1a[10] : nullptr, a + nm::field::AbilityProfile::stat_2 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_3_t> stat_3() const noexcept { return { rec_ ? &rec_->bytes_00_1a[11] : nullptr, a + nm::field::AbilityProfile::stat_3 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_4_t> stat_4() const noexcept { return { rec_ ? &rec_->bytes_00_1a[12] : nullptr, a + nm::field::AbilityProfile::stat_4 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_5_t> stat_5() const noexcept { return { rec_ ? &rec_->bytes_00_1a[13] : nullptr, a + nm::field::AbilityProfile::stat_5 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_6_t> stat_6() const noexcept { return { rec_ ? &rec_->bytes_00_1a[14] : nullptr, a + nm::field::AbilityProfile::stat_6 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_7_t> stat_7() const noexcept { return { rec_ ? &rec_->bytes_00_1a[15] : nullptr, a + nm::field::AbilityProfile::stat_7 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_8_t> stat_8() const noexcept { return { rec_ ? &rec_->bytes_00_1a[16] : nullptr, a + nm::field::AbilityProfile::stat_8 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_9_t> stat_9() const noexcept { return { rec_ ? &rec_->bytes_00_1a[17] : nullptr, a + nm::field::AbilityProfile::stat_9 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_10_t> stat_10() const noexcept { return { rec_ ? &rec_->bytes_00_1a[18] : nullptr, a + nm::field::AbilityProfile::stat_10 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_11_t> stat_11() const noexcept { return { rec_ ? &rec_->bytes_00_1a[19] : nullptr, a + nm::field::AbilityProfile::stat_11 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_12_t> stat_12() const noexcept { return { rec_ ? &rec_->bytes_00_1a[20] : nullptr, a + nm::field::AbilityProfile::stat_12 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::stat_13_t> stat_13() const noexcept { return { rec_ ? &rec_->bytes_00_1a[21] : nullptr, a + nm::field::AbilityProfile::stat_13 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::trait_0_t> trait_0() const noexcept { return { rec_ ? &rec_->bytes_00_1a[22] : nullptr, a + nm::field::AbilityProfile::trait_0 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::trait_1_t> trait_1() const noexcept { return { rec_ ? &rec_->bytes_00_1a[23] : nullptr, a + nm::field::AbilityProfile::trait_1 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::trait_2_t> trait_2() const noexcept { return { rec_ ? &rec_->bytes_00_1a[24] : nullptr, a + nm::field::AbilityProfile::trait_2 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::trait_3_t> trait_3() const noexcept { return { rec_ ? &rec_->bytes_00_1a[25] : nullptr, a + nm::field::AbilityProfile::trait_3 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::trait_4_t> trait_4() const noexcept { return { rec_ ? &rec_->bytes_00_1a[26] : nullptr, a + nm::field::AbilityProfile::trait_4 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::move_word_0_t> move_word_0() const noexcept { return { rec_ ? &rec_->move_word_0 : nullptr, a + nm::field::AbilityProfile::move_word_0 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::param_1e_t> param_1e() const noexcept { return { rec_ ? &rec_->param_1e : nullptr, a + nm::field::AbilityProfile::param_1e }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::param_1f_t> param_1f() const noexcept { return { rec_ ? &rec_->param_1f : nullptr, a + nm::field::AbilityProfile::param_1f }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::move_word_1_t> move_word_1() const noexcept { return { rec_ ? &rec_->move_word_1 : nullptr, a + nm::field::AbilityProfile::move_word_1 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::param_22_t> param_22() const noexcept { return { rec_ ? &rec_->param_22 : nullptr, a + nm::field::AbilityProfile::param_22 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::param_23_t> param_23() const noexcept { return { rec_ ? &rec_->param_23 : nullptr, a + nm::field::AbilityProfile::param_23 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::param_24_t> param_24() const noexcept { return { rec_ ? &rec_->param_24 : nullptr, a + nm::field::AbilityProfile::param_24 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::param_25_t> param_25() const noexcept { return { rec_ ? &rec_->param_25 : nullptr, a + nm::field::AbilityProfile::param_25 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::param_26_t> param_26() const noexcept { return { rec_ ? &rec_->param_26 : nullptr, a + nm::field::AbilityProfile::param_26 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::param_27_t> param_27() const noexcept { return { rec_ ? &rec_->param_27 : nullptr, a + nm::field::AbilityProfile::param_27 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::ai_word_0_t> ai_word_0() const noexcept { return { rec_ ? &rec_->ai_word_0 : nullptr, a + nm::field::AbilityProfile::ai_word_0 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::ai_word_1_t> ai_word_1() const noexcept { return { rec_ ? &rec_->ai_word_1 : nullptr, a + nm::field::AbilityProfile::ai_word_1 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::ai_word_2_t> ai_word_2() const noexcept { return { rec_ ? &rec_->ai_word_2 : nullptr, a + nm::field::AbilityProfile::ai_word_2 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::ai_word_3_t> ai_word_3() const noexcept { return { rec_ ? &rec_->ai_word_3 : nullptr, a + nm::field::AbilityProfile::ai_word_3 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::ai_byte_0_t> ai_byte_0() const noexcept { return { rec_ ? &rec_->ai_byte_0 : nullptr, a + nm::field::AbilityProfile::ai_byte_0 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::ai_byte_1_t> ai_byte_1() const noexcept { return { rec_ ? &rec_->ai_byte_1 : nullptr, a + nm::field::AbilityProfile::ai_byte_1 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::ai_byte_2_t> ai_byte_2() const noexcept { return { rec_ ? &rec_->ai_byte_2 : nullptr, a + nm::field::AbilityProfile::ai_byte_2 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::ai_byte_3_t> ai_byte_3() const noexcept { return { rec_ ? &rec_->ai_byte_3 : nullptr, a + nm::field::AbilityProfile::ai_byte_3 }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::flags_t> flags() const noexcept { return { rec_ ? &rec_->ability_bits : nullptr, a + nm::field::AbilityProfile::flags }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::extra_flags_t> extra_flags() const noexcept { return { rec_ ? &rec_->move_bits : nullptr, a + nm::field::AbilityProfile::extra_flags }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::weapon_word_t> weapon_word() const noexcept { return { rec_ ? &rec_->special_move_bits : nullptr, a + nm::field::AbilityProfile::weapon_word }; }
    nm::HybridNativeCell<nm::field::AbilityProfile::extra_byte_t> extra_byte() const noexcept { return { rec_ ? &rec_->extra_byte : nullptr, a + nm::field::AbilityProfile::extra_byte }; }
};

// AbilitySlotBufView -- Scratch buffer of ability slots used while packing and unpacking abilities.
struct AbilitySlotBufView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr AbilitySlotBufView from(u32 addr) { return AbilitySlotBufView(addr); }
    static inline AbilitySlotBufView from(P<void> p) { return AbilitySlotBufView(p.a); }
    template <class T> static inline AbilitySlotBufView from(P<T> p) { return AbilitySlotBufView(p.a); }
    Ref<nm::field::AbilitySlotBuf::slot_01_t> slot_01() const { return at<nm::field::AbilitySlotBuf::slot_01_t>(nm::field::AbilitySlotBuf::slot_01); }
    Ref<nm::field::AbilitySlotBuf::slot_02_t> slot_02() const { return at<nm::field::AbilitySlotBuf::slot_02_t>(nm::field::AbilitySlotBuf::slot_02); }
    Ref<nm::field::AbilitySlotBuf::slot_03_t> slot_03() const { return at<nm::field::AbilitySlotBuf::slot_03_t>(nm::field::AbilitySlotBuf::slot_03); }
    Ref<nm::field::AbilitySlotBuf::slot_04_t> slot_04() const { return at<nm::field::AbilitySlotBuf::slot_04_t>(nm::field::AbilitySlotBuf::slot_04); }
    Ref<nm::field::AbilitySlotBuf::slot_07_t> slot_07() const { return at<nm::field::AbilitySlotBuf::slot_07_t>(nm::field::AbilitySlotBuf::slot_07); }
    Ref<nm::field::AbilitySlotBuf::slot_08_t> slot_08() const { return at<nm::field::AbilitySlotBuf::slot_08_t>(nm::field::AbilitySlotBuf::slot_08); }
    Ref<nm::field::AbilitySlotBuf::slot_09_t> slot_09() const { return at<nm::field::AbilitySlotBuf::slot_09_t>(nm::field::AbilitySlotBuf::slot_09); }
    Ref<nm::field::AbilitySlotBuf::slot_11_t> slot_11() const { return at<nm::field::AbilitySlotBuf::slot_11_t>(nm::field::AbilitySlotBuf::slot_11); }
    Ref<nm::field::AbilitySlotBuf::slot_12_t> slot_12() const { return at<nm::field::AbilitySlotBuf::slot_12_t>(nm::field::AbilitySlotBuf::slot_12); }
    Ref<nm::field::AbilitySlotBuf::slot_13_t> slot_13() const { return at<nm::field::AbilitySlotBuf::slot_13_t>(nm::field::AbilitySlotBuf::slot_13); }
    Ref<nm::field::AbilitySlotBuf::slot_14_t> slot_14() const { return at<nm::field::AbilitySlotBuf::slot_14_t>(nm::field::AbilitySlotBuf::slot_14); }
    Ref<nm::field::AbilitySlotBuf::slot_15_t> slot_15() const { return at<nm::field::AbilitySlotBuf::slot_15_t>(nm::field::AbilitySlotBuf::slot_15); }
    Ref<nm::field::AbilitySlotBuf::slot_16_t> slot_16() const { return at<nm::field::AbilitySlotBuf::slot_16_t>(nm::field::AbilitySlotBuf::slot_16); }
    Ref<nm::field::AbilitySlotBuf::slot_17_t> slot_17() const { return at<nm::field::AbilitySlotBuf::slot_17_t>(nm::field::AbilitySlotBuf::slot_17); }
    Ref<nm::field::AbilitySlotBuf::slot_19_t> slot_19() const { return at<nm::field::AbilitySlotBuf::slot_19_t>(nm::field::AbilitySlotBuf::slot_19); }
    Ref<nm::field::AbilitySlotBuf::slot_21_t> slot_21() const { return at<nm::field::AbilitySlotBuf::slot_21_t>(nm::field::AbilitySlotBuf::slot_21); }
    Ref<nm::field::AbilitySlotBuf::slot_22_t> slot_22() const { return at<nm::field::AbilitySlotBuf::slot_22_t>(nm::field::AbilitySlotBuf::slot_22); }
    Ref<nm::field::AbilitySlotBuf::slot_23_t> slot_23() const { return at<nm::field::AbilitySlotBuf::slot_23_t>(nm::field::AbilitySlotBuf::slot_23); }
    Ref<nm::field::AbilitySlotBuf::slot_24_t> slot_24() const { return at<nm::field::AbilitySlotBuf::slot_24_t>(nm::field::AbilitySlotBuf::slot_24); }
    Ref<nm::field::AbilitySlotBuf::slot_25_t> slot_25() const { return at<nm::field::AbilitySlotBuf::slot_25_t>(nm::field::AbilitySlotBuf::slot_25); }
    Ref<nm::field::AbilitySlotBuf::slot_26_t> slot_26() const { return at<nm::field::AbilitySlotBuf::slot_26_t>(nm::field::AbilitySlotBuf::slot_26); }
    Ref<nm::field::AbilitySlotBuf::slot_27_t> slot_27() const { return at<nm::field::AbilitySlotBuf::slot_27_t>(nm::field::AbilitySlotBuf::slot_27); }
    Ref<nm::field::AbilitySlotBuf::slot_28_t> slot_28() const { return at<nm::field::AbilitySlotBuf::slot_28_t>(nm::field::AbilitySlotBuf::slot_28); }
    Ref<nm::field::AbilitySlotBuf::slot_29_t> slot_29() const { return at<nm::field::AbilitySlotBuf::slot_29_t>(nm::field::AbilitySlotBuf::slot_29); }
    Ref<nm::field::AbilitySlotBuf::slot_30_t> slot_30() const { return at<nm::field::AbilitySlotBuf::slot_30_t>(nm::field::AbilitySlotBuf::slot_30); }
    Ref<nm::field::AbilitySlotBuf::slot_40_t> slot_40() const { return at<nm::field::AbilitySlotBuf::slot_40_t>(nm::field::AbilitySlotBuf::slot_40); }
    Ref<nm::field::AbilitySlotBuf::slot_41_t> slot_41() const { return at<nm::field::AbilitySlotBuf::slot_41_t>(nm::field::AbilitySlotBuf::slot_41); }
};

// WidgetAnimCmdView -- One widget animation command (kind, parameter, value).
struct WidgetAnimCmdView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WidgetAnimCmdView from(u32 addr) { return WidgetAnimCmdView(addr); }
    static inline WidgetAnimCmdView from(P<void> p) { return WidgetAnimCmdView(p.a); }
    template <class T> static inline WidgetAnimCmdView from(P<T> p) { return WidgetAnimCmdView(p.a); }
    Ref<nm::field::WidgetAnimCmd::kind_t> kind() const { return at<nm::field::WidgetAnimCmd::kind_t>(nm::field::WidgetAnimCmd::kind); }
    Ref<nm::field::WidgetAnimCmd::param_t> param() const { return at<nm::field::WidgetAnimCmd::param_t>(nm::field::WidgetAnimCmd::param); }
    Ref<nm::field::WidgetAnimCmd::value_t> value() const { return at<nm::field::WidgetAnimCmd::value_t>(nm::field::WidgetAnimCmd::value); }
    Ref<nm::field::WidgetAnimCmd::word_10_t> word_10() const { return at<nm::field::WidgetAnimCmd::word_10_t>(nm::field::WidgetAnimCmd::word_10); }
    Ref<nm::field::WidgetAnimCmd::word_14_t> word_14() const { return at<nm::field::WidgetAnimCmd::word_14_t>(nm::field::WidgetAnimCmd::word_14); }
    Ref<nm::field::WidgetAnimCmd::value_i_t> value_i() const { return at<nm::field::WidgetAnimCmd::value_i_t>(nm::field::WidgetAnimCmd::value_i); }
    Ref<nm::field::WidgetAnimCmd::word_c_t> word_c() const { return at<nm::field::WidgetAnimCmd::word_c_t>(nm::field::WidgetAnimCmd::word_c); }
};

// ScrollListConfigView -- Scroll-list setup: item and row counts, placement, scrollbar geometry and row-builder callback.
struct ScrollListConfigView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ScrollListConfigView from(u32 addr) { return ScrollListConfigView(addr); }
    static inline ScrollListConfigView from(P<void> p) { return ScrollListConfigView(p.a); }
    template <class T> static inline ScrollListConfigView from(P<T> p) { return ScrollListConfigView(p.a); }
    Ref<nm::field::ScrollListConfig::items_t> items() const { return at<nm::field::ScrollListConfig::items_t>(nm::field::ScrollListConfig::items); }
    Ref<nm::field::ScrollListConfig::rows_t> rows() const { return at<nm::field::ScrollListConfig::rows_t>(nm::field::ScrollListConfig::rows); }
    Ref<nm::field::ScrollListConfig::x_t> x() const { return at<nm::field::ScrollListConfig::x_t>(nm::field::ScrollListConfig::x); }
    Ref<nm::field::ScrollListConfig::y_t> y() const { return at<nm::field::ScrollListConfig::y_t>(nm::field::ScrollListConfig::y); }
    Ref<nm::field::ScrollListConfig::width_t> width() const { return at<nm::field::ScrollListConfig::width_t>(nm::field::ScrollListConfig::width); }
    Ref<nm::field::ScrollListConfig::row_step_t> row_step() const { return at<nm::field::ScrollListConfig::row_step_t>(nm::field::ScrollListConfig::row_step); }
    Ref<nm::field::ScrollListConfig::start_cursor_t> start_cursor() const { return at<nm::field::ScrollListConfig::start_cursor_t>(nm::field::ScrollListConfig::start_cursor); }
    Ref<nm::field::ScrollListConfig::bar_x_t> bar_x() const { return at<nm::field::ScrollListConfig::bar_x_t>(nm::field::ScrollListConfig::bar_x); }
    Ref<nm::field::ScrollListConfig::bar_y_t> bar_y() const { return at<nm::field::ScrollListConfig::bar_y_t>(nm::field::ScrollListConfig::bar_y); }
    Ref<nm::field::ScrollListConfig::bar_width_t> bar_width() const { return at<nm::field::ScrollListConfig::bar_width_t>(nm::field::ScrollListConfig::bar_width); }
    Ref<nm::field::ScrollListConfig::bar_track_length_t> bar_track_length() const { return at<nm::field::ScrollListConfig::bar_track_length_t>(nm::field::ScrollListConfig::bar_track_length); }
    Ref<nm::field::ScrollListConfig::row_builder_arg_t> row_builder_arg() const { return at<nm::field::ScrollListConfig::row_builder_arg_t>(nm::field::ScrollListConfig::row_builder_arg); }
    Ref<nm::field::ScrollListConfig::row_builder_t> row_builder() const { return at<nm::field::ScrollListConfig::row_builder_t>(nm::field::ScrollListConfig::row_builder); }
};

// MenuFrameRectView -- Menu frame rectangle (top, bottom, left, right).
struct MenuFrameRectView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MenuFrameRectView from(u32 addr) { return MenuFrameRectView(addr); }
    static inline MenuFrameRectView from(P<void> p) { return MenuFrameRectView(p.a); }
    template <class T> static inline MenuFrameRectView from(P<T> p) { return MenuFrameRectView(p.a); }
    Ref<nm::field::MenuFrameRect::top_t> top() const { return at<nm::field::MenuFrameRect::top_t>(nm::field::MenuFrameRect::top); }
    Ref<nm::field::MenuFrameRect::bottom_t> bottom() const { return at<nm::field::MenuFrameRect::bottom_t>(nm::field::MenuFrameRect::bottom); }
    Ref<nm::field::MenuFrameRect::left_t> left() const { return at<nm::field::MenuFrameRect::left_t>(nm::field::MenuFrameRect::left); }
    Ref<nm::field::MenuFrameRect::right_t> right() const { return at<nm::field::MenuFrameRect::right_t>(nm::field::MenuFrameRect::right); }
};

// PictureScriptKeyView -- Keyframe of a picture animation script (value, parameters, duration, next values).
struct PictureScriptKeyView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PictureScriptKeyView from(u32 addr) { return PictureScriptKeyView(addr); }
    static inline PictureScriptKeyView from(P<void> p) { return PictureScriptKeyView(p.a); }
    template <class T> static inline PictureScriptKeyView from(P<T> p) { return PictureScriptKeyView(p.a); }
    Ref<nm::field::PictureScriptKey::value_t> value() const { return at<nm::field::PictureScriptKey::value_t>(nm::field::PictureScriptKey::value); }
    Ref<nm::field::PictureScriptKey::param_2_t> param_2() const { return at<nm::field::PictureScriptKey::param_2_t>(nm::field::PictureScriptKey::param_2); }
    Ref<nm::field::PictureScriptKey::param_3_t> param_3() const { return at<nm::field::PictureScriptKey::param_3_t>(nm::field::PictureScriptKey::param_3); }
    Ref<nm::field::PictureScriptKey::param_4_t> param_4() const { return at<nm::field::PictureScriptKey::param_4_t>(nm::field::PictureScriptKey::param_4); }
    Ref<nm::field::PictureScriptKey::duration_t> duration() const { return at<nm::field::PictureScriptKey::duration_t>(nm::field::PictureScriptKey::duration); }
    Ref<nm::field::PictureScriptKey::next_value_t> next_value() const { return at<nm::field::PictureScriptKey::next_value_t>(nm::field::PictureScriptKey::next_value); }
    Ref<nm::field::PictureScriptKey::next_param_2_t> next_param_2() const { return at<nm::field::PictureScriptKey::next_param_2_t>(nm::field::PictureScriptKey::next_param_2); }
    Ref<nm::field::PictureScriptKey::next_param_3_t> next_param_3() const { return at<nm::field::PictureScriptKey::next_param_3_t>(nm::field::PictureScriptKey::next_param_3); }
    Ref<nm::field::PictureScriptKey::next_param_4_t> next_param_4() const { return at<nm::field::PictureScriptKey::next_param_4_t>(nm::field::PictureScriptKey::next_param_4); }
    Ref<nm::field::PictureScriptKey::param_23_t> param_23() const { return at<nm::field::PictureScriptKey::param_23_t>(nm::field::PictureScriptKey::param_23); }
    Ref<nm::field::PictureScriptKey::param_23_u_t> param_23_u() const { return at<nm::field::PictureScriptKey::param_23_u_t>(nm::field::PictureScriptKey::param_23_u); }
};

// SceneCommandView -- One cut-scene script command (opcode, wait frames, arguments).
struct SceneCommandView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SceneCommandView from(u32 addr) { return SceneCommandView(addr); }
    static inline SceneCommandView from(P<void> p) { return SceneCommandView(p.a); }
    template <class T> static inline SceneCommandView from(P<T> p) { return SceneCommandView(p.a); }
    Ref<nm::field::SceneCommand::opcode_t> opcode() const { return at<nm::field::SceneCommand::opcode_t>(nm::field::SceneCommand::opcode); }
    Ref<nm::field::SceneCommand::wait_frames_t> wait_frames() const { return at<nm::field::SceneCommand::wait_frames_t>(nm::field::SceneCommand::wait_frames); }
    Ref<nm::field::SceneCommand::word_2_t> word_2() const { return at<nm::field::SceneCommand::word_2_t>(nm::field::SceneCommand::word_2); }
    Ref<nm::field::SceneCommand::byte_3_t> byte_3() const { return at<nm::field::SceneCommand::byte_3_t>(nm::field::SceneCommand::byte_3); }
    Ref<nm::field::SceneCommand::byte_4_t> byte_4() const { return at<nm::field::SceneCommand::byte_4_t>(nm::field::SceneCommand::byte_4); }
    Ref<nm::field::SceneCommand::word_6_t> word_6() const { return at<nm::field::SceneCommand::word_6_t>(nm::field::SceneCommand::word_6); }
};

// ResultsRowView -- One row of the results / statistics table (column cells).
struct ResultsRowView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ResultsRowView from(u32 addr) { return ResultsRowView(addr); }
    static inline ResultsRowView from(P<void> p) { return ResultsRowView(p.a); }
    template <class T> static inline ResultsRowView from(P<T> p) { return ResultsRowView(p.a); }
    Ref<nm::field::ResultsRow::col_0_t> col_0() const { return at<nm::field::ResultsRow::col_0_t>(nm::field::ResultsRow::col_0); }
    Ref<nm::field::ResultsRow::col_1_t> col_1() const { return at<nm::field::ResultsRow::col_1_t>(nm::field::ResultsRow::col_1); }
    Ref<nm::field::ResultsRow::col_2_t> col_2() const { return at<nm::field::ResultsRow::col_2_t>(nm::field::ResultsRow::col_2); }
    Ref<nm::field::ResultsRow::col_3_t> col_3() const { return at<nm::field::ResultsRow::col_3_t>(nm::field::ResultsRow::col_3); }
    Ref<nm::field::ResultsRow::col_4_t> col_4() const { return at<nm::field::ResultsRow::col_4_t>(nm::field::ResultsRow::col_4); }
    Ref<nm::field::ResultsRow::col_5_t> col_5() const { return at<nm::field::ResultsRow::col_5_t>(nm::field::ResultsRow::col_5); }
    Ref<nm::field::ResultsRow::col_6_t> col_6() const { return at<nm::field::ResultsRow::col_6_t>(nm::field::ResultsRow::col_6); }
    Ref<nm::field::ResultsRow::col_7_t> col_7() const { return at<nm::field::ResultsRow::col_7_t>(nm::field::ResultsRow::col_7); }
    Ref<nm::field::ResultsRow::col_8_t> col_8() const { return at<nm::field::ResultsRow::col_8_t>(nm::field::ResultsRow::col_8); }
    Ref<nm::field::ResultsRow::col_9_t> col_9() const { return at<nm::field::ResultsRow::col_9_t>(nm::field::ResultsRow::col_9); }
    Ref<nm::field::ResultsRow::col_10_t> col_10() const { return at<nm::field::ResultsRow::col_10_t>(nm::field::ResultsRow::col_10); }
    Ref<nm::field::ResultsRow::col_11_t> col_11() const { return at<nm::field::ResultsRow::col_11_t>(nm::field::ResultsRow::col_11); }
    Ref<nm::field::ResultsRow::col_12_t> col_12() const { return at<nm::field::ResultsRow::col_12_t>(nm::field::ResultsRow::col_12); }
    Ref<nm::field::ResultsRow::col_13_t> col_13() const { return at<nm::field::ResultsRow::col_13_t>(nm::field::ResultsRow::col_13); }
    Ref<nm::field::ResultsRow::col_14_t> col_14() const { return at<nm::field::ResultsRow::col_14_t>(nm::field::ResultsRow::col_14); }
    Ref<nm::field::ResultsRow::col_15_t> col_15() const { return at<nm::field::ResultsRow::col_15_t>(nm::field::ResultsRow::col_15); }
    Ref<nm::field::ResultsRow::col_16_t> col_16() const { return at<nm::field::ResultsRow::col_16_t>(nm::field::ResultsRow::col_16); }
    Ref<nm::field::ResultsRow::col_17_t> col_17() const { return at<nm::field::ResultsRow::col_17_t>(nm::field::ResultsRow::col_17); }
    Ref<nm::field::ResultsRow::col_18_t> col_18() const { return at<nm::field::ResultsRow::col_18_t>(nm::field::ResultsRow::col_18); }
    Ref<nm::field::ResultsRow::col_19_t> col_19() const { return at<nm::field::ResultsRow::col_19_t>(nm::field::ResultsRow::col_19); }
    Ref<nm::field::ResultsRow::col_20_t> col_20() const { return at<nm::field::ResultsRow::col_20_t>(nm::field::ResultsRow::col_20); }
    Ref<nm::field::ResultsRow::col_21_t> col_21() const { return at<nm::field::ResultsRow::col_21_t>(nm::field::ResultsRow::col_21); }
    Ref<nm::field::ResultsRow::col_22_t> col_22() const { return at<nm::field::ResultsRow::col_22_t>(nm::field::ResultsRow::col_22); }
    Ref<nm::field::ResultsRow::col_23_t> col_23() const { return at<nm::field::ResultsRow::col_23_t>(nm::field::ResultsRow::col_23); }
    Ref<nm::field::ResultsRow::col_24_t> col_24() const { return at<nm::field::ResultsRow::col_24_t>(nm::field::ResultsRow::col_24); }
};

// CostumeDescriptorView -- Costume model descriptor: mesh slots, part slots and head texture / palette.
struct CostumeDescriptorView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr CostumeDescriptorView from(u32 addr) { return CostumeDescriptorView(addr); }
    static inline CostumeDescriptorView from(P<void> p) { return CostumeDescriptorView(p.a); }
    template <class T> static inline CostumeDescriptorView from(P<T> p) { return CostumeDescriptorView(p.a); }
    Ref<nm::field::CostumeDescriptor::mesh_slot_22_t> mesh_slot_22() const { return at<nm::field::CostumeDescriptor::mesh_slot_22_t>(nm::field::CostumeDescriptor::mesh_slot_22); }
    Ref<nm::field::CostumeDescriptor::mesh_slot_24_t> mesh_slot_24() const { return at<nm::field::CostumeDescriptor::mesh_slot_24_t>(nm::field::CostumeDescriptor::mesh_slot_24); }
    Ref<nm::field::CostumeDescriptor::mesh_slot_28_t> mesh_slot_28() const { return at<nm::field::CostumeDescriptor::mesh_slot_28_t>(nm::field::CostumeDescriptor::mesh_slot_28); }
    Ref<nm::field::CostumeDescriptor::mesh_slot_2a_t> mesh_slot_2a() const { return at<nm::field::CostumeDescriptor::mesh_slot_2a_t>(nm::field::CostumeDescriptor::mesh_slot_2a); }
    Ref<nm::field::CostumeDescriptor::mesh_slot_2c_t> mesh_slot_2c() const { return at<nm::field::CostumeDescriptor::mesh_slot_2c_t>(nm::field::CostumeDescriptor::mesh_slot_2c); }
    Ref<nm::field::CostumeDescriptor::part_slot_a0_t> part_slot_a0() const { return at<nm::field::CostumeDescriptor::part_slot_a0_t>(nm::field::CostumeDescriptor::part_slot_a0); }
    Ref<nm::field::CostumeDescriptor::part_slot_a2_t> part_slot_a2() const { return at<nm::field::CostumeDescriptor::part_slot_a2_t>(nm::field::CostumeDescriptor::part_slot_a2); }
    Ref<nm::field::CostumeDescriptor::part_slot_a4_t> part_slot_a4() const { return at<nm::field::CostumeDescriptor::part_slot_a4_t>(nm::field::CostumeDescriptor::part_slot_a4); }
    Ref<nm::field::CostumeDescriptor::part_slot_a8_t> part_slot_a8() const { return at<nm::field::CostumeDescriptor::part_slot_a8_t>(nm::field::CostumeDescriptor::part_slot_a8); }
    Ref<nm::field::CostumeDescriptor::part_slot_a8_u_t> part_slot_a8_u() const { return at<nm::field::CostumeDescriptor::part_slot_a8_u_t>(nm::field::CostumeDescriptor::part_slot_a8_u); }
    Ref<nm::field::CostumeDescriptor::part_slot_aa_t> part_slot_aa() const { return at<nm::field::CostumeDescriptor::part_slot_aa_t>(nm::field::CostumeDescriptor::part_slot_aa); }
    Ref<nm::field::CostumeDescriptor::part_slot_ac_t> part_slot_ac() const { return at<nm::field::CostumeDescriptor::part_slot_ac_t>(nm::field::CostumeDescriptor::part_slot_ac); }
    Ref<nm::field::CostumeDescriptor::head_tex_t> head_tex() const { return at<nm::field::CostumeDescriptor::head_tex_t>(nm::field::CostumeDescriptor::head_tex); }
    Ref<nm::field::CostumeDescriptor::head_pal_t> head_pal() const { return at<nm::field::CostumeDescriptor::head_pal_t>(nm::field::CostumeDescriptor::head_pal); }
    Ref<nm::field::CostumeDescriptor::face_tex_t> face_tex() const { return at<nm::field::CostumeDescriptor::face_tex_t>(nm::field::CostumeDescriptor::face_tex); }
    Ref<nm::field::CostumeDescriptor::face_pal_t> face_pal() const { return at<nm::field::CostumeDescriptor::face_pal_t>(nm::field::CostumeDescriptor::face_pal); }
    Ref<nm::field::CostumeDescriptor::skin_color_t> skin_color() const { return at<nm::field::CostumeDescriptor::skin_color_t>(nm::field::CostumeDescriptor::skin_color); }
    Ref<nm::field::CostumeDescriptor::hair_color_t> hair_color() const { return at<nm::field::CostumeDescriptor::hair_color_t>(nm::field::CostumeDescriptor::hair_color); }
    Ref<nm::field::CostumeDescriptor::facial_color_t> facial_color() const { return at<nm::field::CostumeDescriptor::facial_color_t>(nm::field::CostumeDescriptor::facial_color); }
    Ref<nm::field::CostumeDescriptor::layer_order_t> layer_order() const { return at<nm::field::CostumeDescriptor::layer_order_t>(nm::field::CostumeDescriptor::layer_order); }
    Ref<nm::field::CostumeDescriptor::face_tint_t> face_tint() const { return at<nm::field::CostumeDescriptor::face_tint_t>(nm::field::CostumeDescriptor::face_tint); }
    Ref<nm::field::CostumeDescriptor::mask_tint_t> mask_tint() const { return at<nm::field::CostumeDescriptor::mask_tint_t>(nm::field::CostumeDescriptor::mask_tint); }
};

// EffectSegmentNodeView -- Node of a segmented effect (position, radius, active flag).
struct EffectSegmentNodeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr EffectSegmentNodeView from(u32 addr) { return EffectSegmentNodeView(addr); }
    static inline EffectSegmentNodeView from(P<void> p) { return EffectSegmentNodeView(p.a); }
    template <class T> static inline EffectSegmentNodeView from(P<T> p) { return EffectSegmentNodeView(p.a); }
    Ref<nm::field::EffectSegmentNode::x_t> x() const { return at<nm::field::EffectSegmentNode::x_t>(nm::field::EffectSegmentNode::x); }
    Ref<nm::field::EffectSegmentNode::y_t> y() const { return at<nm::field::EffectSegmentNode::y_t>(nm::field::EffectSegmentNode::y); }
    Ref<nm::field::EffectSegmentNode::z_t> z() const { return at<nm::field::EffectSegmentNode::z_t>(nm::field::EffectSegmentNode::z); }
    Ref<nm::field::EffectSegmentNode::radius_t> radius() const { return at<nm::field::EffectSegmentNode::radius_t>(nm::field::EffectSegmentNode::radius); }
    Ref<nm::field::EffectSegmentNode::active_t> active() const { return at<nm::field::EffectSegmentNode::active_t>(nm::field::EffectSegmentNode::active); }
};

// Vec3iView -- Three-integer vector with alternate typed overlays.
struct Vec3iView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Vec3iView from(u32 addr) { return Vec3iView(addr); }
    static inline Vec3iView from(P<void> p) { return Vec3iView(p.a); }
    template <class T> static inline Vec3iView from(P<T> p) { return Vec3iView(p.a); }
    nm::HybridNativeBitCastCell<nm::field::Vec3i::x_t, f32> x() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3i::x);
        return {nm::state::native_f32_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::Vec3i::y_t, f32> y() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3i::y);
        return {nm::state::native_f32_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::Vec3i::z_t, f32> z() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3i::z);
        return {nm::state::native_f32_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::Vec3i::z_f_t> z_f() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3i::z_f);
        return {nm::state::native_f32_ptr(ga), ga};
    }
    Ref<nm::field::Vec3i::w_u_t> w_u() const { return at<nm::field::Vec3i::w_u_t>(nm::field::Vec3i::w_u); }
};

// SlotClockView -- Per-slot clock (minutes, seconds, ticks).
struct SlotClockView : ViewBase {
    NM_CACHED_VIEW_CTORS(SlotClockView, nm::native_data::SlotClock, nm::state::slot_clock_at(a))
    nm::HybridNativeCell<nm::field::SlotClock::minutes_t> minutes() const {
        return {rec_ ? &rec_->minutes : nullptr, a + static_cast<u32>(nm::field::SlotClock::minutes)};
    }
    nm::HybridNativeCell<nm::field::SlotClock::seconds_t> seconds() const {
        return {rec_ ? &rec_->seconds : nullptr, a + static_cast<u32>(nm::field::SlotClock::seconds)};
    }
    nm::HybridNativeCell<nm::field::SlotClock::ticks_t> ticks() const {
        return {rec_ ? &rec_->ticks : nullptr, a + static_cast<u32>(nm::field::SlotClock::ticks)};
    }
};

// ResultWordsView -- Four result words.
struct ResultWordsView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ResultWordsView from(u32 addr) { return ResultWordsView(addr); }
    static inline ResultWordsView from(P<void> p) { return ResultWordsView(p.a); }
    template <class T> static inline ResultWordsView from(P<T> p) { return ResultWordsView(p.a); }
    Ref<nm::field::ResultWords::word_0_t> word_0() const { return at<nm::field::ResultWords::word_0_t>(nm::field::ResultWords::word_0); }
    Ref<nm::field::ResultWords::word_1_t> word_1() const { return at<nm::field::ResultWords::word_1_t>(nm::field::ResultWords::word_1); }
    Ref<nm::field::ResultWords::word_2_t> word_2() const { return at<nm::field::ResultWords::word_2_t>(nm::field::ResultWords::word_2); }
    Ref<nm::field::ResultWords::word_3_t> word_3() const { return at<nm::field::ResultWords::word_3_t>(nm::field::ResultWords::word_3); }
};

// HudPopupBufView -- Four-word HUD popup buffer.
struct HudPopupBufView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr HudPopupBufView from(u32 addr) { return HudPopupBufView(addr); }
    static inline HudPopupBufView from(P<void> p) { return HudPopupBufView(p.a); }
    template <class T> static inline HudPopupBufView from(P<T> p) { return HudPopupBufView(p.a); }
    Ref<nm::field::HudPopupBuf::word_0_t> word_0() const { return at<nm::field::HudPopupBuf::word_0_t>(nm::field::HudPopupBuf::word_0); }
    Ref<nm::field::HudPopupBuf::word_1_t> word_1() const { return at<nm::field::HudPopupBuf::word_1_t>(nm::field::HudPopupBuf::word_1); }
    Ref<nm::field::HudPopupBuf::word_2_t> word_2() const { return at<nm::field::HudPopupBuf::word_2_t>(nm::field::HudPopupBuf::word_2); }
    Ref<nm::field::HudPopupBuf::word_3_t> word_3() const { return at<nm::field::HudPopupBuf::word_3_t>(nm::field::HudPopupBuf::word_3); }
};

// TextTextureRecordView -- Text texture record (text, texture, size, width, height, stride).
struct TextTextureRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TextTextureRecordView from(u32 addr) { return TextTextureRecordView(addr); }
    static inline TextTextureRecordView from(P<void> p) { return TextTextureRecordView(p.a); }
    template <class T> static inline TextTextureRecordView from(P<T> p) { return TextTextureRecordView(p.a); }
    Ref<nm::field::TextTextureRecord::text_t> text() const { return at<nm::field::TextTextureRecord::text_t>(nm::field::TextTextureRecord::text); }
    Ref<nm::field::TextTextureRecord::texture_t> texture() const { return at<nm::field::TextTextureRecord::texture_t>(nm::field::TextTextureRecord::texture); }
    Ref<nm::field::TextTextureRecord::size_t> size() const { return at<nm::field::TextTextureRecord::size_t>(nm::field::TextTextureRecord::size); }
    Ref<nm::field::TextTextureRecord::width_t> width() const { return at<nm::field::TextTextureRecord::width_t>(nm::field::TextTextureRecord::width); }
    Ref<nm::field::TextTextureRecord::height_t> height() const { return at<nm::field::TextTextureRecord::height_t>(nm::field::TextTextureRecord::height); }
    Ref<nm::field::TextTextureRecord::stride_t> stride() const { return at<nm::field::TextTextureRecord::stride_t>(nm::field::TextTextureRecord::stride); }
    Ref<nm::field::TextTextureRecord::width_height_w_t> width_height_w() const { return at<nm::field::TextTextureRecord::width_height_w_t>(nm::field::TextTextureRecord::width_height_w); }
};

// ControllerRecordView -- Sampled controller state (held, previous, pressed, stick, stick direction, flags).
struct ControllerRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ControllerRecordView from(u32 addr) { return ControllerRecordView(addr); }
    static inline ControllerRecordView from(P<void> p) { return ControllerRecordView(p.a); }
    template <class T> static inline ControllerRecordView from(P<T> p) { return ControllerRecordView(p.a); }
    Ref<nm::field::ControllerRecord::held_t> held() const { return at<nm::field::ControllerRecord::held_t>(nm::field::ControllerRecord::held); }
    Ref<nm::field::ControllerRecord::prev_t> prev() const { return at<nm::field::ControllerRecord::prev_t>(nm::field::ControllerRecord::prev); }
    Ref<nm::field::ControllerRecord::pressed_t> pressed() const { return at<nm::field::ControllerRecord::pressed_t>(nm::field::ControllerRecord::pressed); }
    Ref<nm::field::ControllerRecord::stick_x_t> stick_x() const { return at<nm::field::ControllerRecord::stick_x_t>(nm::field::ControllerRecord::stick_x); }
    Ref<nm::field::ControllerRecord::stick_y_t> stick_y() const { return at<nm::field::ControllerRecord::stick_y_t>(nm::field::ControllerRecord::stick_y); }
    Ref<nm::field::ControllerRecord::stick_dir_t> stick_dir() const { return at<nm::field::ControllerRecord::stick_dir_t>(nm::field::ControllerRecord::stick_dir); }
    Ref<nm::field::ControllerRecord::flags_t> flags() const { return at<nm::field::ControllerRecord::flags_t>(nm::field::ControllerRecord::flags); }
    Ref<nm::field::ControllerRecord::stick_x_u_t> stick_x_u() const { return at<nm::field::ControllerRecord::stick_x_u_t>(nm::field::ControllerRecord::stick_x_u); }
    Ref<nm::field::ControllerRecord::stick_dir_s_t> stick_dir_s() const { return at<nm::field::ControllerRecord::stick_dir_s_t>(nm::field::ControllerRecord::stick_dir_s); }
    Ref<nm::field::ControllerRecord::flags_s_t> flags_s() const { return at<nm::field::ControllerRecord::flags_s_t>(nm::field::ControllerRecord::flags_s); }
};

// EffectStripRecView -- Point of an effect strip (position, kind, point group, alternate-colour and next flags).
struct EffectStripRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr EffectStripRecView from(u32 addr) { return EffectStripRecView(addr); }
    static inline EffectStripRecView from(P<void> p) { return EffectStripRecView(p.a); }
    template <class T> static inline EffectStripRecView from(P<T> p) { return EffectStripRecView(p.a); }
    Ref<nm::field::EffectStripRec::x_t> x() const { return at<nm::field::EffectStripRec::x_t>(nm::field::EffectStripRec::x); }
    Ref<nm::field::EffectStripRec::y_t> y() const { return at<nm::field::EffectStripRec::y_t>(nm::field::EffectStripRec::y); }
    Ref<nm::field::EffectStripRec::z_t> z() const { return at<nm::field::EffectStripRec::z_t>(nm::field::EffectStripRec::z); }
    Ref<nm::field::EffectStripRec::kind_t> kind() const { return at<nm::field::EffectStripRec::kind_t>(nm::field::EffectStripRec::kind); }
    Ref<nm::field::EffectStripRec::point_group_t> point_group() const { return at<nm::field::EffectStripRec::point_group_t>(nm::field::EffectStripRec::point_group); }
    Ref<nm::field::EffectStripRec::alt_colour_t> alt_colour() const { return at<nm::field::EffectStripRec::alt_colour_t>(nm::field::EffectStripRec::alt_colour); }
    Ref<nm::field::EffectStripRec::next_flag_t> next_flag() const { return at<nm::field::EffectStripRec::next_flag_t>(nm::field::EffectStripRec::next_flag); }
};

// MeshPointRecView -- Compact mesh point (x, y, z, s, t, r, g, b).
struct MeshPointRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MeshPointRecView from(u32 addr) { return MeshPointRecView(addr); }
    static inline MeshPointRecView from(P<void> p) { return MeshPointRecView(p.a); }
    template <class T> static inline MeshPointRecView from(P<T> p) { return MeshPointRecView(p.a); }
    Ref<nm::field::MeshPointRec::x_t> x() const { return at<nm::field::MeshPointRec::x_t>(nm::field::MeshPointRec::x); }
    Ref<nm::field::MeshPointRec::y_t> y() const { return at<nm::field::MeshPointRec::y_t>(nm::field::MeshPointRec::y); }
    Ref<nm::field::MeshPointRec::z_t> z() const { return at<nm::field::MeshPointRec::z_t>(nm::field::MeshPointRec::z); }
    Ref<nm::field::MeshPointRec::s_t> s() const { return at<nm::field::MeshPointRec::s_t>(nm::field::MeshPointRec::s); }
    Ref<nm::field::MeshPointRec::t_t> t() const { return at<nm::field::MeshPointRec::t_t>(nm::field::MeshPointRec::t); }
    Ref<nm::field::MeshPointRec::r_t> r() const { return at<nm::field::MeshPointRec::r_t>(nm::field::MeshPointRec::r); }
    Ref<nm::field::MeshPointRec::g_t> g() const { return at<nm::field::MeshPointRec::g_t>(nm::field::MeshPointRec::g); }
    Ref<nm::field::MeshPointRec::b_t> b() const { return at<nm::field::MeshPointRec::b_t>(nm::field::MeshPointRec::b); }
};

// TournamentMatchRecView -- Tournament match record (state, round, slot, points, two entrants).
struct TournamentMatchRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TournamentMatchRecView from(u32 addr) { return TournamentMatchRecView(addr); }
    static inline TournamentMatchRecView from(P<void> p) { return TournamentMatchRecView(p.a); }
    template <class T> static inline TournamentMatchRecView from(P<T> p) { return TournamentMatchRecView(p.a); }
    Ref<nm::field::TournamentMatchRec::state_t> state() const { return at<nm::field::TournamentMatchRec::state_t>(nm::field::TournamentMatchRec::state); }
    Ref<nm::field::TournamentMatchRec::round_t> round() const { return at<nm::field::TournamentMatchRec::round_t>(nm::field::TournamentMatchRec::round); }
    Ref<nm::field::TournamentMatchRec::slot_t> slot() const { return at<nm::field::TournamentMatchRec::slot_t>(nm::field::TournamentMatchRec::slot); }
    Ref<nm::field::TournamentMatchRec::points_t> points() const { return at<nm::field::TournamentMatchRec::points_t>(nm::field::TournamentMatchRec::points); }
    Ref<nm::field::TournamentMatchRec::entrant_a_t> entrant_a() const { return at<nm::field::TournamentMatchRec::entrant_a_t>(nm::field::TournamentMatchRec::entrant_a); }
    Ref<nm::field::TournamentMatchRec::entrant_b_t> entrant_b() const { return at<nm::field::TournamentMatchRec::entrant_b_t>(nm::field::TournamentMatchRec::entrant_b); }
};

// MeshTriPairView -- Six vertex indices describing a pair of triangles.
struct MeshTriPairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MeshTriPairView from(u32 addr) { return MeshTriPairView(addr); }
    static inline MeshTriPairView from(P<void> p) { return MeshTriPairView(p.a); }
    template <class T> static inline MeshTriPairView from(P<T> p) { return MeshTriPairView(p.a); }
    Ref<nm::field::MeshTriPair::v0_t> v0() const { return at<nm::field::MeshTriPair::v0_t>(nm::field::MeshTriPair::v0); }
    Ref<nm::field::MeshTriPair::v1_t> v1() const { return at<nm::field::MeshTriPair::v1_t>(nm::field::MeshTriPair::v1); }
    Ref<nm::field::MeshTriPair::v2_t> v2() const { return at<nm::field::MeshTriPair::v2_t>(nm::field::MeshTriPair::v2); }
    Ref<nm::field::MeshTriPair::v3_t> v3() const { return at<nm::field::MeshTriPair::v3_t>(nm::field::MeshTriPair::v3); }
    Ref<nm::field::MeshTriPair::v4_t> v4() const { return at<nm::field::MeshTriPair::v4_t>(nm::field::MeshTriPair::v4); }
    Ref<nm::field::MeshTriPair::v5_t> v5() const { return at<nm::field::MeshTriPair::v5_t>(nm::field::MeshTriPair::v5); }
};

// TextItemView -- Text item (text, x, y, key).
struct TextItemView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TextItemView from(u32 addr) { return TextItemView(addr); }
    static inline TextItemView from(P<void> p) { return TextItemView(p.a); }
    template <class T> static inline TextItemView from(P<T> p) { return TextItemView(p.a); }
    Ref<nm::field::TextItem::text_t> text() const { return at<nm::field::TextItem::text_t>(nm::field::TextItem::text); }
    Ref<nm::field::TextItem::x_t> x() const { return at<nm::field::TextItem::x_t>(nm::field::TextItem::x); }
    Ref<nm::field::TextItem::y_t> y() const { return at<nm::field::TextItem::y_t>(nm::field::TextItem::y); }
    Ref<nm::field::TextItem::key_t> key() const { return at<nm::field::TextItem::key_t>(nm::field::TextItem::key); }
};

// PifCmdPacketView -- Controller-interface (PIF) command packet: tx / rx lengths, command and argument bytes.
struct PifCmdPacketView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PifCmdPacketView from(u32 addr) { return PifCmdPacketView(addr); }
    static inline PifCmdPacketView from(P<void> p) { return PifCmdPacketView(p.a); }
    template <class T> static inline PifCmdPacketView from(P<T> p) { return PifCmdPacketView(p.a); }
    Ref<nm::field::PifCmdPacket::tx_len_t> tx_len() const { return at<nm::field::PifCmdPacket::tx_len_t>(nm::field::PifCmdPacket::tx_len); }
    Ref<nm::field::PifCmdPacket::rx_len_t> rx_len() const { return at<nm::field::PifCmdPacket::rx_len_t>(nm::field::PifCmdPacket::rx_len); }
    Ref<nm::field::PifCmdPacket::cmd_t> cmd() const { return at<nm::field::PifCmdPacket::cmd_t>(nm::field::PifCmdPacket::cmd); }
    Ref<nm::field::PifCmdPacket::arg0_t> arg0() const { return at<nm::field::PifCmdPacket::arg0_t>(nm::field::PifCmdPacket::arg0); }
    Ref<nm::field::PifCmdPacket::arg1_t> arg1() const { return at<nm::field::PifCmdPacket::arg1_t>(nm::field::PifCmdPacket::arg1); }
    Ref<nm::field::PifCmdPacket::arg2_t> arg2() const { return at<nm::field::PifCmdPacket::arg2_t>(nm::field::PifCmdPacket::arg2); }
    Ref<nm::field::PifCmdPacket::byte_6_t> byte_6() const { return at<nm::field::PifCmdPacket::byte_6_t>(nm::field::PifCmdPacket::byte_6); }
    Ref<nm::field::PifCmdPacket::byte_7_t> byte_7() const { return at<nm::field::PifCmdPacket::byte_7_t>(nm::field::PifCmdPacket::byte_7); }
    Ref<nm::field::PifCmdPacket::byte_26_t> byte_26() const { return at<nm::field::PifCmdPacket::byte_26_t>(nm::field::PifCmdPacket::byte_26); }
    Ref<nm::field::PifCmdPacket::byte_27_t> byte_27() const { return at<nm::field::PifCmdPacket::byte_27_t>(nm::field::PifCmdPacket::byte_27); }
    Ref<nm::field::PifCmdPacket::byte_6_s_t> byte_6_s() const { return at<nm::field::PifCmdPacket::byte_6_s_t>(nm::field::PifCmdPacket::byte_6_s); }
    Ref<nm::field::PifCmdPacket::byte_8_t> byte_8() const { return at<nm::field::PifCmdPacket::byte_8_t>(nm::field::PifCmdPacket::byte_8); }
    Ref<nm::field::PifCmdPacket::byte_8_u_t> byte_8_u() const { return at<nm::field::PifCmdPacket::byte_8_u_t>(nm::field::PifCmdPacket::byte_8_u); }
    Ref<nm::field::PifCmdPacket::byte_9_t> byte_9() const { return at<nm::field::PifCmdPacket::byte_9_t>(nm::field::PifCmdPacket::byte_9); }
    Ref<nm::field::PifCmdPacket::byte_a_t> byte_a() const { return at<nm::field::PifCmdPacket::byte_a_t>(nm::field::PifCmdPacket::byte_a); }
    Ref<nm::field::PifCmdPacket::byte_a_u_t> byte_a_u() const { return at<nm::field::PifCmdPacket::byte_a_u_t>(nm::field::PifCmdPacket::byte_a_u); }
    Ref<nm::field::PifCmdPacket::byte_b_t> byte_b() const { return at<nm::field::PifCmdPacket::byte_b_t>(nm::field::PifCmdPacket::byte_b); }
    Ref<nm::field::PifCmdPacket::byte_26_s_t> byte_26_s() const { return at<nm::field::PifCmdPacket::byte_26_s_t>(nm::field::PifCmdPacket::byte_26_s); }
};

// BracketLinePointsView -- End points of one tournament bracket connector line.
struct BracketLinePointsView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BracketLinePointsView from(u32 addr) { return BracketLinePointsView(addr); }
    static inline BracketLinePointsView from(P<void> p) { return BracketLinePointsView(p.a); }
    template <class T> static inline BracketLinePointsView from(P<T> p) { return BracketLinePointsView(p.a); }
    Ref<nm::field::BracketLinePoints::x0_t> x0() const { return at<nm::field::BracketLinePoints::x0_t>(nm::field::BracketLinePoints::x0); }
    Ref<nm::field::BracketLinePoints::y0_t> y0() const { return at<nm::field::BracketLinePoints::y0_t>(nm::field::BracketLinePoints::y0); }
    Ref<nm::field::BracketLinePoints::x1_t> x1() const { return at<nm::field::BracketLinePoints::x1_t>(nm::field::BracketLinePoints::x1); }
    Ref<nm::field::BracketLinePoints::y1_t> y1() const { return at<nm::field::BracketLinePoints::y1_t>(nm::field::BracketLinePoints::y1); }
};

// TextRequestView -- Request to draw or cache text (text, style, size, flags, length, hash).
struct TextRequestView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TextRequestView from(u32 addr) { return TextRequestView(addr); }
    static inline TextRequestView from(P<void> p) { return TextRequestView(p.a); }
    template <class T> static inline TextRequestView from(P<T> p) { return TextRequestView(p.a); }
    Ref<nm::field::TextRequest::text_t> text() const { return at<nm::field::TextRequest::text_t>(nm::field::TextRequest::text); }
    Ref<nm::field::TextRequest::style_t> style() const { return at<nm::field::TextRequest::style_t>(nm::field::TextRequest::style); }
    Ref<nm::field::TextRequest::width_t> width() const { return at<nm::field::TextRequest::width_t>(nm::field::TextRequest::width); }
    Ref<nm::field::TextRequest::height_t> height() const { return at<nm::field::TextRequest::height_t>(nm::field::TextRequest::height); }
    Ref<nm::field::TextRequest::flags_t> flags() const { return at<nm::field::TextRequest::flags_t>(nm::field::TextRequest::flags); }
    Ref<nm::field::TextRequest::length_t> length() const { return at<nm::field::TextRequest::length_t>(nm::field::TextRequest::length); }
    Ref<nm::field::TextRequest::hash_t> hash() const { return at<nm::field::TextRequest::hash_t>(nm::field::TextRequest::hash); }
    Ref<nm::field::TextRequest::word_8_t> word_8() const { return at<nm::field::TextRequest::word_8_t>(nm::field::TextRequest::word_8); }
    Ref<nm::field::TextRequest::word_10_t> word_10() const { return at<nm::field::TextRequest::word_10_t>(nm::field::TextRequest::word_10); }
    Ref<nm::field::TextRequest::style_s16_t> style_s16() const { return at<nm::field::TextRequest::style_s16_t>(nm::field::TextRequest::style_s16); }
};

// CameraPairView -- Pair of slots framed together by the camera.
struct CameraPairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr CameraPairView from(u32 addr) { return CameraPairView(addr); }
    static inline CameraPairView from(P<void> p) { return CameraPairView(p.a); }
    template <class T> static inline CameraPairView from(P<T> p) { return CameraPairView(p.a); }
    Ref<nm::field::CameraPair::slot_a_t> slot_a() const { return at<nm::field::CameraPair::slot_a_t>(nm::field::CameraPair::slot_a); }
    Ref<nm::field::CameraPair::slot_b_t> slot_b() const { return at<nm::field::CameraPair::slot_b_t>(nm::field::CameraPair::slot_b); }
};

// SlotExtrasView -- Extra per-slot stats (spirit rate, stat bytes, flag bytes).
struct SlotExtrasView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SlotExtrasView from(u32 addr) { return SlotExtrasView(addr); }
    static inline SlotExtrasView from(P<void> p) { return SlotExtrasView(p.a); }
    template <class T> static inline SlotExtrasView from(P<T> p) { return SlotExtrasView(p.a); }
    Ref<nm::field::SlotExtras::spirit_rate_t> spirit_rate() const { return at<nm::field::SlotExtras::spirit_rate_t>(nm::field::SlotExtras::spirit_rate); }
    Ref<nm::field::SlotExtras::stat_1_t> stat_1() const { return at<nm::field::SlotExtras::stat_1_t>(nm::field::SlotExtras::stat_1); }
    Ref<nm::field::SlotExtras::stat_2_t> stat_2() const { return at<nm::field::SlotExtras::stat_2_t>(nm::field::SlotExtras::stat_2); }
    Ref<nm::field::SlotExtras::stat_3_t> stat_3() const { return at<nm::field::SlotExtras::stat_3_t>(nm::field::SlotExtras::stat_3); }
    Ref<nm::field::SlotExtras::stat_4_t> stat_4() const { return at<nm::field::SlotExtras::stat_4_t>(nm::field::SlotExtras::stat_4); }
    Ref<nm::field::SlotExtras::stat_5_t> stat_5() const { return at<nm::field::SlotExtras::stat_5_t>(nm::field::SlotExtras::stat_5); }
    Ref<nm::field::SlotExtras::flags_6_t> flags_6() const { return at<nm::field::SlotExtras::flags_6_t>(nm::field::SlotExtras::flags_6); }
    Ref<nm::field::SlotExtras::flags_7_t> flags_7() const { return at<nm::field::SlotExtras::flags_7_t>(nm::field::SlotExtras::flags_7); }
};

// MatchRulesView -- Match rule switches: pinfall, submission, TKO, rope break, DQ, count out, blood.
struct MatchRulesView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MatchRulesView from(u32 addr) { return MatchRulesView(addr); }
    static inline MatchRulesView from(P<void> p) { return MatchRulesView(p.a); }
    template <class T> static inline MatchRulesView from(P<T> p) { return MatchRulesView(p.a); }
    Ref<nm::field::MatchRules::pinfall_t> pinfall() const { return at<nm::field::MatchRules::pinfall_t>(nm::field::MatchRules::pinfall); }
    Ref<nm::field::MatchRules::submission_t> submission() const { return at<nm::field::MatchRules::submission_t>(nm::field::MatchRules::submission); }
    Ref<nm::field::MatchRules::tko_t> tko() const { return at<nm::field::MatchRules::tko_t>(nm::field::MatchRules::tko); }
    Ref<nm::field::MatchRules::rope_break_t> rope_break() const { return at<nm::field::MatchRules::rope_break_t>(nm::field::MatchRules::rope_break); }
    Ref<nm::field::MatchRules::dq_t> dq() const { return at<nm::field::MatchRules::dq_t>(nm::field::MatchRules::dq); }
    Ref<nm::field::MatchRules::count_out_t> count_out() const { return at<nm::field::MatchRules::count_out_t>(nm::field::MatchRules::count_out); }
    Ref<nm::field::MatchRules::blood_t> blood() const { return at<nm::field::MatchRules::blood_t>(nm::field::MatchRules::blood); }
};

// PicturePairView -- Picture and palette pair.
// Routes Widget::picture/palette (+0xE4/+0xE8) seamlessly to Pure Native Tier2State::widgets[239]
// when OvlD is active, falling back to RDRAM for non-widget picture pairs.
struct PicturePairView : ViewBase {
    NM_CACHED_VIEW_CTORS(PicturePairView, nm::native_data::Widget, nm::state::widget_picture_pair_at(a))
    nm::HybridNativeGuestPtrCell picture() const noexcept {
        return { rec_ ? &rec_->picture.addr : nullptr, a + nm::field::PicturePair::picture };
    }
    nm::HybridNativeBitCastCell<nm::field::PicturePair::palette_t, s32> palette() const noexcept {
        return { rec_ ? &rec_->palette : nullptr, a + nm::field::PicturePair::palette };
    }
};

// SoundEnvelopeView -- Sound envelope (attack, decay and release times and volumes, flags).
struct SoundEnvelopeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SoundEnvelopeView from(u32 addr) { return SoundEnvelopeView(addr); }
    static inline SoundEnvelopeView from(P<void> p) { return SoundEnvelopeView(p.a); }
    template <class T> static inline SoundEnvelopeView from(P<T> p) { return SoundEnvelopeView(p.a); }
    Ref<nm::field::SoundEnvelope::attack_time_t> attack_time() const { return at<nm::field::SoundEnvelope::attack_time_t>(nm::field::SoundEnvelope::attack_time); }
    Ref<nm::field::SoundEnvelope::attack_vol_t> attack_vol() const { return at<nm::field::SoundEnvelope::attack_vol_t>(nm::field::SoundEnvelope::attack_vol); }
    Ref<nm::field::SoundEnvelope::decay_time_t> decay_time() const { return at<nm::field::SoundEnvelope::decay_time_t>(nm::field::SoundEnvelope::decay_time); }
    Ref<nm::field::SoundEnvelope::decay_vol_t> decay_vol() const { return at<nm::field::SoundEnvelope::decay_vol_t>(nm::field::SoundEnvelope::decay_vol); }
    Ref<nm::field::SoundEnvelope::release_time_t> release_time() const { return at<nm::field::SoundEnvelope::release_time_t>(nm::field::SoundEnvelope::release_time); }
    Ref<nm::field::SoundEnvelope::release_vol_t> release_vol() const { return at<nm::field::SoundEnvelope::release_vol_t>(nm::field::SoundEnvelope::release_vol); }
    Ref<nm::field::SoundEnvelope::flags_t> flags() const { return at<nm::field::SoundEnvelope::flags_t>(nm::field::SoundEnvelope::flags); }
};

// OptionChoiceInfoView -- Option-row choice info (text, count, values, position).
struct OptionChoiceInfoView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OptionChoiceInfoView from(u32 addr) { return OptionChoiceInfoView(addr); }
    static inline OptionChoiceInfoView from(P<void> p) { return OptionChoiceInfoView(p.a); }
    template <class T> static inline OptionChoiceInfoView from(P<T> p) { return OptionChoiceInfoView(p.a); }
    Ref<nm::field::OptionChoiceInfo::text_t> text() const { return at<nm::field::OptionChoiceInfo::text_t>(nm::field::OptionChoiceInfo::text); }
    Ref<nm::field::OptionChoiceInfo::count_t> count() const { return at<nm::field::OptionChoiceInfo::count_t>(nm::field::OptionChoiceInfo::count); }
    Ref<nm::field::OptionChoiceInfo::values_t> values() const { return at<nm::field::OptionChoiceInfo::values_t>(nm::field::OptionChoiceInfo::values); }
    Ref<nm::field::OptionChoiceInfo::x_t> x() const { return at<nm::field::OptionChoiceInfo::x_t>(nm::field::OptionChoiceInfo::x); }
    Ref<nm::field::OptionChoiceInfo::y_t> y() const { return at<nm::field::OptionChoiceInfo::y_t>(nm::field::OptionChoiceInfo::y); }
};

// AudioDmaEntryView -- Audio DMA buffer entry (flags, start address, last frame, pointer, size).
struct AudioDmaEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr AudioDmaEntryView from(u32 addr) { return AudioDmaEntryView(addr); }
    static inline AudioDmaEntryView from(P<void> p) { return AudioDmaEntryView(p.a); }
    template <class T> static inline AudioDmaEntryView from(P<T> p) { return AudioDmaEntryView(p.a); }
    Ref<nm::field::AudioDmaEntry::flags_t> flags() const { return at<nm::field::AudioDmaEntry::flags_t>(nm::field::AudioDmaEntry::flags); }
    Ref<nm::field::AudioDmaEntry::start_addr_t> start_addr() const { return at<nm::field::AudioDmaEntry::start_addr_t>(nm::field::AudioDmaEntry::start_addr); }
    Ref<nm::field::AudioDmaEntry::last_frame_t> last_frame() const { return at<nm::field::AudioDmaEntry::last_frame_t>(nm::field::AudioDmaEntry::last_frame); }
    Ref<nm::field::AudioDmaEntry::ptr_t> ptr_() const { return at<nm::field::AudioDmaEntry::ptr_t>(nm::field::AudioDmaEntry::ptr); }
    Ref<nm::field::AudioDmaEntry::size_t> size() const { return at<nm::field::AudioDmaEntry::size_t>(nm::field::AudioDmaEntry::size); }
};

// MoveSlotRecordView -- Move slot record within a moveset (header bytes, slot values, moveset id).
struct MoveSlotRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveSlotRecordView from(u32 addr) { return MoveSlotRecordView(addr); }
    static inline MoveSlotRecordView from(P<void> p) { return MoveSlotRecordView(p.a); }
    template <class T> static inline MoveSlotRecordView from(P<T> p) { return MoveSlotRecordView(p.a); }
    Ref<nm::field::MoveSlotRecord::byte_0_t> byte_0() const { return at<nm::field::MoveSlotRecord::byte_0_t>(nm::field::MoveSlotRecord::byte_0); }
    Ref<nm::field::MoveSlotRecord::byte_1_t> byte_1() const { return at<nm::field::MoveSlotRecord::byte_1_t>(nm::field::MoveSlotRecord::byte_1); }
    Ref<nm::field::MoveSlotRecord::byte_2_t> byte_2() const { return at<nm::field::MoveSlotRecord::byte_2_t>(nm::field::MoveSlotRecord::byte_2); }
    Ref<nm::field::MoveSlotRecord::slot_0_t> slot_0() const { return at<nm::field::MoveSlotRecord::slot_0_t>(nm::field::MoveSlotRecord::slot_0); }
    Ref<nm::field::MoveSlotRecord::slot_1_t> slot_1() const { return at<nm::field::MoveSlotRecord::slot_1_t>(nm::field::MoveSlotRecord::slot_1); }
    Ref<nm::field::MoveSlotRecord::slot_2_t> slot_2() const { return at<nm::field::MoveSlotRecord::slot_2_t>(nm::field::MoveSlotRecord::slot_2); }
    Ref<nm::field::MoveSlotRecord::slot_3_t> slot_3() const { return at<nm::field::MoveSlotRecord::slot_3_t>(nm::field::MoveSlotRecord::slot_3); }
    Ref<nm::field::MoveSlotRecord::slot_4_t> slot_4() const { return at<nm::field::MoveSlotRecord::slot_4_t>(nm::field::MoveSlotRecord::slot_4); }
    Ref<nm::field::MoveSlotRecord::moveset_id_t> moveset_id() const { return at<nm::field::MoveSlotRecord::moveset_id_t>(nm::field::MoveSlotRecord::moveset_id); }
};

// NameBoxView -- HUD name box (palette, alignment, position, texture).
struct NameBoxView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr NameBoxView from(u32 addr) { return NameBoxView(addr); }
    static inline NameBoxView from(P<void> p) { return NameBoxView(p.a); }
    template <class T> static inline NameBoxView from(P<T> p) { return NameBoxView(p.a); }
    Ref<nm::field::NameBox::palette_t> palette() const { return at<nm::field::NameBox::palette_t>(nm::field::NameBox::palette); }
    Ref<nm::field::NameBox::align_t> align() const { return at<nm::field::NameBox::align_t>(nm::field::NameBox::align); }
    Ref<nm::field::NameBox::x_t> x() const { return at<nm::field::NameBox::x_t>(nm::field::NameBox::x); }
    Ref<nm::field::NameBox::y_t> y() const { return at<nm::field::NameBox::y_t>(nm::field::NameBox::y); }
    Ref<nm::field::NameBox::texture_t> texture() const { return at<nm::field::NameBox::texture_t>(nm::field::NameBox::texture); }
};

// TitleHistoryRecordView -- Title history line (holder, wins, draws, losses, defenses, days).
struct TitleHistoryRecordView : ViewBase {
    NM_CACHED_VIEW_CTORS(TitleHistoryRecordView, nm::native_data::TitleHistoryEntry, nm::state::title_history_entry_at(a))
    nm::HybridNativeCell<nm::field::TitleHistoryRecord::holder_t> holder() const noexcept {
        return { rec_ ? &rec_->holder : nullptr, a + nm::field::TitleHistoryRecord::holder };
    }
    nm::HybridNativeBitCastCell<u16, s16> holder_u16() const noexcept {
        return { rec_ ? &rec_->holder : nullptr, a + nm::field::TitleHistoryRecord::holder };
    }
    nm::HybridNativeBitCastCell<nm::field::TitleHistoryRecord::wins_t, u8> wins() const noexcept {
        return { rec_ ? &rec_->b2 : nullptr, a + nm::field::TitleHistoryRecord::wins };
    }
    nm::HybridNativeBitCastCell<nm::field::TitleHistoryRecord::draws_t, u8> draws() const noexcept {
        return { rec_ ? &rec_->b3 : nullptr, a + nm::field::TitleHistoryRecord::draws };
    }
    nm::HybridNativeBitCastCell<nm::field::TitleHistoryRecord::losses_t, u8> losses() const noexcept {
        return { rec_ ? &rec_->b4 : nullptr, a + nm::field::TitleHistoryRecord::losses };
    }
    nm::HybridNativeBitCastCell<nm::field::TitleHistoryRecord::defenses_t, u8> defenses() const noexcept {
        return { rec_ ? &rec_->b5 : nullptr, a + nm::field::TitleHistoryRecord::defenses };
    }
    nm::HybridNativeCell<nm::field::TitleHistoryRecord::days_t> days() const noexcept {
        return { rec_ ? &rec_->days : nullptr, a + nm::field::TitleHistoryRecord::days };
    }
};

// WidgetPictureSlotView -- Reference-counted widget picture slot (ids, reference count, loaded picture and palette).
struct WidgetPictureSlotView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WidgetPictureSlotView from(u32 addr) { return WidgetPictureSlotView(addr); }
    static inline WidgetPictureSlotView from(P<void> p) { return WidgetPictureSlotView(p.a); }
    template <class T> static inline WidgetPictureSlotView from(P<T> p) { return WidgetPictureSlotView(p.a); }
    Ref<nm::field::WidgetPictureSlot::pic_id_t> pic_id() const { return at<nm::field::WidgetPictureSlot::pic_id_t>(nm::field::WidgetPictureSlot::pic_id); }
    Ref<nm::field::WidgetPictureSlot::pal_id_t> pal_id() const { return at<nm::field::WidgetPictureSlot::pal_id_t>(nm::field::WidgetPictureSlot::pal_id); }
    Ref<nm::field::WidgetPictureSlot::ref_count_t> ref_count() const { return at<nm::field::WidgetPictureSlot::ref_count_t>(nm::field::WidgetPictureSlot::ref_count); }
    Ref<nm::field::WidgetPictureSlot::picture_t> picture() const { return at<nm::field::WidgetPictureSlot::picture_t>(nm::field::WidgetPictureSlot::picture); }
    Ref<nm::field::WidgetPictureSlot::palette_t> palette() const { return at<nm::field::WidgetPictureSlot::palette_t>(nm::field::WidgetPictureSlot::palette); }
};

// CreditsRowView -- Credits row (left and right text ids, flags).
struct CreditsRowView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr CreditsRowView from(u32 addr) { return CreditsRowView(addr); }
    static inline CreditsRowView from(P<void> p) { return CreditsRowView(p.a); }
    template <class T> static inline CreditsRowView from(P<T> p) { return CreditsRowView(p.a); }
    Ref<nm::field::CreditsRow::left_id_t> left_id() const { return at<nm::field::CreditsRow::left_id_t>(nm::field::CreditsRow::left_id); }
    Ref<nm::field::CreditsRow::right_id_t> right_id() const { return at<nm::field::CreditsRow::right_id_t>(nm::field::CreditsRow::right_id); }
    Ref<nm::field::CreditsRow::flags_t> flags() const { return at<nm::field::CreditsRow::flags_t>(nm::field::CreditsRow::flags); }
};

// HandPieceMeshView -- Mesh piece of a hand model (point range, vertices, display list).
struct HandPieceMeshView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr HandPieceMeshView from(u32 addr) { return HandPieceMeshView(addr); }
    static inline HandPieceMeshView from(P<void> p) { return HandPieceMeshView(p.a); }
    template <class T> static inline HandPieceMeshView from(P<T> p) { return HandPieceMeshView(p.a); }
    Ref<nm::field::HandPieceMesh::point_count_t> point_count() const { return at<nm::field::HandPieceMesh::point_count_t>(nm::field::HandPieceMesh::point_count); }
    Ref<nm::field::HandPieceMesh::first_point_t> first_point() const { return at<nm::field::HandPieceMesh::first_point_t>(nm::field::HandPieceMesh::first_point); }
    Ref<nm::field::HandPieceMesh::vertices_t> vertices() const { return at<nm::field::HandPieceMesh::vertices_t>(nm::field::HandPieceMesh::vertices); }
    Ref<nm::field::HandPieceMesh::display_list_t> display_list() const { return at<nm::field::HandPieceMesh::display_list_t>(nm::field::HandPieceMesh::display_list); }
};

// SfxBankView -- Sound-effect bank state (count, flags, active, entries).
struct SfxBankView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SfxBankView from(u32 addr) { return SfxBankView(addr); }
    static inline SfxBankView from(P<void> p) { return SfxBankView(p.a); }
    template <class T> static inline SfxBankView from(P<T> p) { return SfxBankView(p.a); }
    Ref<nm::field::SfxBank::count_t> count() const { return at<nm::field::SfxBank::count_t>(nm::field::SfxBank::count); }
    Ref<nm::field::SfxBank::flags_t> flags() const { return at<nm::field::SfxBank::flags_t>(nm::field::SfxBank::flags); }
    Ref<nm::field::SfxBank::active_t> active() const { return at<nm::field::SfxBank::active_t>(nm::field::SfxBank::active); }
    Ref<nm::field::SfxBank::entries_t> entries() const { return at<nm::field::SfxBank::entries_t>(nm::field::SfxBank::entries); }
};

// PresetRecordView -- Match preset (title_slot, superstars, costumes, mode, rules, arena, kind, flags).
struct PresetRecordView : ViewBase {
    NM_CACHED_VIEW_CTORS(PresetRecordView, nm::native_data::PresetRecord, nm::state::preset_record_at(a))
    nm::HybridNativeCell<s8> title_slot() const noexcept {
        return { rec_ ? &rec_->title_slot : nullptr, a + 0x0u };
    }
    nm::HybridNativeBitCastCell<u8, s8> title_slot_u() const noexcept {
        return { rec_ ? &rec_->title_slot : nullptr, a + 0x0u };
    }
    nm::HybridNativeCell<s16> superstar(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->superstars[i] : nullptr, a + 0x2u + i * 2u };
    }
    nm::HybridNativeBitCastCell<u16, s16> superstar_u(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->superstars[i] : nullptr, a + 0x2u + i * 2u };
    }
    nm::HybridNativeCell<u8> costume(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->costumes[i] : nullptr, a + 0xAu + i };
    }
    nm::HybridNativeBitCastCell<s8, u8> costume_s(u32 i) const noexcept {
        return { (rec_ && i < 4u) ? &rec_->costumes[i] : nullptr, a + 0xAu + i };
    }
    nm::HybridNativeCell<nm::field::PresetRecord::mode_t> mode() const noexcept {
        return { rec_ ? &rec_->mode : nullptr, a + nm::field::PresetRecord::mode };
    }
    nm::HybridNativeCell<u8> rule_byte(u32 i) const noexcept {
        return { (rec_ && i < 12u) ? &rec_->rules_bytes[i] : nullptr, a + 0xFu + i };
    }
    nm::HybridNativeCell<nm::field::PresetRecord::arena_t> arena() const noexcept {
        return { rec_ ? &rec_->arena : nullptr, a + nm::field::PresetRecord::arena };
    }
    nm::HybridNativeCell<nm::field::PresetRecord::rules_t> rules() const noexcept {
        return { rec_ ? &rec_->rules : nullptr, a + nm::field::PresetRecord::rules };
    }
    nm::HybridNativeCell<nm::field::PresetRecord::kind_t> kind() const noexcept {
        return { rec_ ? &rec_->kind : nullptr, a + nm::field::PresetRecord::kind };
    }
    nm::HybridNativeBitCastCell<s8, u8> kind_s() const noexcept {
        return { rec_ ? &rec_->kind : nullptr, a + nm::field::PresetRecord::kind };
    }
    nm::HybridNativeCell<nm::field::PresetRecord::flags_t> flags() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::PresetRecord::flags };
    }
};

// StoryPanelTargetView -- Story panel slide target (target position, counter, step byte).
struct StoryPanelTargetView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr StoryPanelTargetView from(u32 addr) { return StoryPanelTargetView(addr); }
    static inline StoryPanelTargetView from(P<void> p) { return StoryPanelTargetView(p.a); }
    template <class T> static inline StoryPanelTargetView from(P<T> p) { return StoryPanelTargetView(p.a); }
    Ref<nm::field::StoryPanelTarget::target_x_t> target_x() const { return at<nm::field::StoryPanelTarget::target_x_t>(nm::field::StoryPanelTarget::target_x); }
    Ref<nm::field::StoryPanelTarget::target_y_t> target_y() const { return at<nm::field::StoryPanelTarget::target_y_t>(nm::field::StoryPanelTarget::target_y); }
    Ref<nm::field::StoryPanelTarget::counter_t> counter() const { return at<nm::field::StoryPanelTarget::counter_t>(nm::field::StoryPanelTarget::counter); }
    Ref<nm::field::StoryPanelTarget::step_byte_t> step_byte() const { return at<nm::field::StoryPanelTarget::step_byte_t>(nm::field::StoryPanelTarget::step_byte); }
};

// GbSuperstarEntryView -- Superstar entry imported from the Game Boy Color game through the Transfer Pak (looks, ability preset, stats).
struct GbSuperstarEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr GbSuperstarEntryView from(u32 addr) { return GbSuperstarEntryView(addr); }
    static inline GbSuperstarEntryView from(P<void> p) { return GbSuperstarEntryView(p.a); }
    template <class T> static inline GbSuperstarEntryView from(P<T> p) { return GbSuperstarEntryView(p.a); }
    Ref<nm::field::GbSuperstarEntry::look_0_t> look_0() const { return at<nm::field::GbSuperstarEntry::look_0_t>(nm::field::GbSuperstarEntry::look_0); }
    Ref<nm::field::GbSuperstarEntry::look_1_t> look_1() const { return at<nm::field::GbSuperstarEntry::look_1_t>(nm::field::GbSuperstarEntry::look_1); }
    Ref<nm::field::GbSuperstarEntry::look_2_t> look_2() const { return at<nm::field::GbSuperstarEntry::look_2_t>(nm::field::GbSuperstarEntry::look_2); }
    Ref<nm::field::GbSuperstarEntry::look_3_t> look_3() const { return at<nm::field::GbSuperstarEntry::look_3_t>(nm::field::GbSuperstarEntry::look_3); }
    Ref<nm::field::GbSuperstarEntry::look_4_t> look_4() const { return at<nm::field::GbSuperstarEntry::look_4_t>(nm::field::GbSuperstarEntry::look_4); }
    Ref<nm::field::GbSuperstarEntry::look_5_t> look_5() const { return at<nm::field::GbSuperstarEntry::look_5_t>(nm::field::GbSuperstarEntry::look_5); }
    Ref<nm::field::GbSuperstarEntry::look_6_t> look_6() const { return at<nm::field::GbSuperstarEntry::look_6_t>(nm::field::GbSuperstarEntry::look_6); }
    Ref<nm::field::GbSuperstarEntry::look_7_t> look_7() const { return at<nm::field::GbSuperstarEntry::look_7_t>(nm::field::GbSuperstarEntry::look_7); }
    Ref<nm::field::GbSuperstarEntry::look_8_t> look_8() const { return at<nm::field::GbSuperstarEntry::look_8_t>(nm::field::GbSuperstarEntry::look_8); }
    Ref<nm::field::GbSuperstarEntry::look_9_t> look_9() const { return at<nm::field::GbSuperstarEntry::look_9_t>(nm::field::GbSuperstarEntry::look_9); }
    Ref<nm::field::GbSuperstarEntry::look_10_t> look_10() const { return at<nm::field::GbSuperstarEntry::look_10_t>(nm::field::GbSuperstarEntry::look_10); }
    Ref<nm::field::GbSuperstarEntry::ability_preset_t> ability_preset() const { return at<nm::field::GbSuperstarEntry::ability_preset_t>(nm::field::GbSuperstarEntry::ability_preset); }
    Ref<nm::field::GbSuperstarEntry::offense_stat_t> offense_stat() const { return at<nm::field::GbSuperstarEntry::offense_stat_t>(nm::field::GbSuperstarEntry::offense_stat); }
    Ref<nm::field::GbSuperstarEntry::defense_stat_t> defense_stat() const { return at<nm::field::GbSuperstarEntry::defense_stat_t>(nm::field::GbSuperstarEntry::defense_stat); }
    Ref<nm::field::GbSuperstarEntry::flags_t> flags() const { return at<nm::field::GbSuperstarEntry::flags_t>(nm::field::GbSuperstarEntry::flags); }
};

// BracketInfoView -- Entrant counts for the two halves of a bracket.
struct BracketInfoView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BracketInfoView from(u32 addr) { return BracketInfoView(addr); }
    static inline BracketInfoView from(P<void> p) { return BracketInfoView(p.a); }
    template <class T> static inline BracketInfoView from(P<T> p) { return BracketInfoView(p.a); }
    Ref<nm::field::BracketInfo::count_a_t> count_a() const { return at<nm::field::BracketInfo::count_a_t>(nm::field::BracketInfo::count_a); }
    Ref<nm::field::BracketInfo::count_b_t> count_b() const { return at<nm::field::BracketInfo::count_b_t>(nm::field::BracketInfo::count_b); }
};

// SmallPictureHeaderView -- Small picture header storing width-1 and height-1.
struct SmallPictureHeaderView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SmallPictureHeaderView from(u32 addr) { return SmallPictureHeaderView(addr); }
    static inline SmallPictureHeaderView from(P<void> p) { return SmallPictureHeaderView(p.a); }
    template <class T> static inline SmallPictureHeaderView from(P<T> p) { return SmallPictureHeaderView(p.a); }
    Ref<nm::field::SmallPictureHeader::width_minus1_t> width_minus1() const { return at<nm::field::SmallPictureHeader::width_minus1_t>(nm::field::SmallPictureHeader::width_minus1); }
    Ref<nm::field::SmallPictureHeader::height_minus1_t> height_minus1() const { return at<nm::field::SmallPictureHeader::height_minus1_t>(nm::field::SmallPictureHeader::height_minus1); }
};

// Span2iView -- Integer start / end span.
struct Span2iView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Span2iView from(u32 addr) { return Span2iView(addr); }
    static inline Span2iView from(P<void> p) { return Span2iView(p.a); }
    template <class T> static inline Span2iView from(P<T> p) { return Span2iView(p.a); }
    Ref<nm::field::Span2i::start_t> start() const { return at<nm::field::Span2i::start_t>(nm::field::Span2i::start); }
    Ref<nm::field::Span2i::end_t> end() const { return at<nm::field::Span2i::end_t>(nm::field::Span2i::end); }
};

// Quad4iView -- Five consecutive 32-bit words.
struct Quad4iView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Quad4iView from(u32 addr) { return Quad4iView(addr); }
    static inline Quad4iView from(P<void> p) { return Quad4iView(p.a); }
    template <class T> static inline Quad4iView from(P<T> p) { return Quad4iView(p.a); }
    Ref<nm::field::Quad4i::w0_t> w0() const { return at<nm::field::Quad4i::w0_t>(nm::field::Quad4i::w0); }
    Ref<nm::field::Quad4i::w1_t> w1() const { return at<nm::field::Quad4i::w1_t>(nm::field::Quad4i::w1); }
    Ref<nm::field::Quad4i::w2_t> w2() const { return at<nm::field::Quad4i::w2_t>(nm::field::Quad4i::w2); }
    Ref<nm::field::Quad4i::w3_t> w3() const { return at<nm::field::Quad4i::w3_t>(nm::field::Quad4i::w3); }
    Ref<nm::field::Quad4i::w4_t> w4() const { return at<nm::field::Quad4i::w4_t>(nm::field::Quad4i::w4); }
};

// ColourRgba8View -- 8-bit-per-channel colour (r, g, b, alpha).
struct ColourRgba8View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ColourRgba8View from(u32 addr) { return ColourRgba8View(addr); }
    static inline ColourRgba8View from(P<void> p) { return ColourRgba8View(p.a); }
    template <class T> static inline ColourRgba8View from(P<T> p) { return ColourRgba8View(p.a); }
    Ref<nm::field::ColourRgba8::r_t> r() const { return at<nm::field::ColourRgba8::r_t>(nm::field::ColourRgba8::r); }
    Ref<nm::field::ColourRgba8::g_t> g() const { return at<nm::field::ColourRgba8::g_t>(nm::field::ColourRgba8::g); }
    Ref<nm::field::ColourRgba8::b_t> b() const { return at<nm::field::ColourRgba8::b_t>(nm::field::ColourRgba8::b); }
    Ref<nm::field::ColourRgba8::alpha_t> alpha() const { return at<nm::field::ColourRgba8::alpha_t>(nm::field::ColourRgba8::alpha); }
};

// ColourRgb8View -- 8-bit-per-channel colour (r, g, b).
struct ColourRgb8View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ColourRgb8View from(u32 addr) { return ColourRgb8View(addr); }
    static inline ColourRgb8View from(P<void> p) { return ColourRgb8View(p.a); }
    template <class T> static inline ColourRgb8View from(P<T> p) { return ColourRgb8View(p.a); }
    Ref<nm::field::ColourRgb8::r_t> r() const { return at<nm::field::ColourRgb8::r_t>(nm::field::ColourRgb8::r); }
    Ref<nm::field::ColourRgb8::g_t> g() const { return at<nm::field::ColourRgb8::g_t>(nm::field::ColourRgb8::g); }
    Ref<nm::field::ColourRgb8::b_t> b() const { return at<nm::field::ColourRgb8::b_t>(nm::field::ColourRgb8::b); }
};

// OptionChoiceQuadView -- Two rectangles (x, y, w, h) used to draw an option choice.
struct OptionChoiceQuadView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OptionChoiceQuadView from(u32 addr) { return OptionChoiceQuadView(addr); }
    static inline OptionChoiceQuadView from(P<void> p) { return OptionChoiceQuadView(p.a); }
    template <class T> static inline OptionChoiceQuadView from(P<T> p) { return OptionChoiceQuadView(p.a); }
    Ref<nm::field::OptionChoiceQuad::x_t> x() const { return at<nm::field::OptionChoiceQuad::x_t>(nm::field::OptionChoiceQuad::x); }
    Ref<nm::field::OptionChoiceQuad::y_t> y() const { return at<nm::field::OptionChoiceQuad::y_t>(nm::field::OptionChoiceQuad::y); }
    Ref<nm::field::OptionChoiceQuad::w_t> w() const { return at<nm::field::OptionChoiceQuad::w_t>(nm::field::OptionChoiceQuad::w); }
    Ref<nm::field::OptionChoiceQuad::h_t> h() const { return at<nm::field::OptionChoiceQuad::h_t>(nm::field::OptionChoiceQuad::h); }
    Ref<nm::field::OptionChoiceQuad::x1_t> x1() const { return at<nm::field::OptionChoiceQuad::x1_t>(nm::field::OptionChoiceQuad::x1); }
    Ref<nm::field::OptionChoiceQuad::y1_t> y1() const { return at<nm::field::OptionChoiceQuad::y1_t>(nm::field::OptionChoiceQuad::y1); }
    Ref<nm::field::OptionChoiceQuad::w1_t> w1() const { return at<nm::field::OptionChoiceQuad::w1_t>(nm::field::OptionChoiceQuad::w1); }
    Ref<nm::field::OptionChoiceQuad::h1_t> h1() const { return at<nm::field::OptionChoiceQuad::h1_t>(nm::field::OptionChoiceQuad::h1); }
};

// BracketMatchPointsView -- Point list used to draw one bracket match.
struct BracketMatchPointsView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BracketMatchPointsView from(u32 addr) { return BracketMatchPointsView(addr); }
    static inline BracketMatchPointsView from(P<void> p) { return BracketMatchPointsView(p.a); }
    template <class T> static inline BracketMatchPointsView from(P<T> p) { return BracketMatchPointsView(p.a); }
    Ref<nm::field::BracketMatchPoints::p0_x_t> p0_x() const { return at<nm::field::BracketMatchPoints::p0_x_t>(nm::field::BracketMatchPoints::p0_x); }
    Ref<nm::field::BracketMatchPoints::p0_y_t> p0_y() const { return at<nm::field::BracketMatchPoints::p0_y_t>(nm::field::BracketMatchPoints::p0_y); }
    Ref<nm::field::BracketMatchPoints::p1_x_t> p1_x() const { return at<nm::field::BracketMatchPoints::p1_x_t>(nm::field::BracketMatchPoints::p1_x); }
    Ref<nm::field::BracketMatchPoints::p1_y_t> p1_y() const { return at<nm::field::BracketMatchPoints::p1_y_t>(nm::field::BracketMatchPoints::p1_y); }
    Ref<nm::field::BracketMatchPoints::p2_x_t> p2_x() const { return at<nm::field::BracketMatchPoints::p2_x_t>(nm::field::BracketMatchPoints::p2_x); }
    Ref<nm::field::BracketMatchPoints::p2_y_t> p2_y() const { return at<nm::field::BracketMatchPoints::p2_y_t>(nm::field::BracketMatchPoints::p2_y); }
    Ref<nm::field::BracketMatchPoints::p3_x_t> p3_x() const { return at<nm::field::BracketMatchPoints::p3_x_t>(nm::field::BracketMatchPoints::p3_x); }
    Ref<nm::field::BracketMatchPoints::p3_y_t> p3_y() const { return at<nm::field::BracketMatchPoints::p3_y_t>(nm::field::BracketMatchPoints::p3_y); }
    Ref<nm::field::BracketMatchPoints::p4_x_t> p4_x() const { return at<nm::field::BracketMatchPoints::p4_x_t>(nm::field::BracketMatchPoints::p4_x); }
    Ref<nm::field::BracketMatchPoints::p4_y_t> p4_y() const { return at<nm::field::BracketMatchPoints::p4_y_t>(nm::field::BracketMatchPoints::p4_y); }
    Ref<nm::field::BracketMatchPoints::p5_x_t> p5_x() const { return at<nm::field::BracketMatchPoints::p5_x_t>(nm::field::BracketMatchPoints::p5_x); }
    Ref<nm::field::BracketMatchPoints::p5_y_t> p5_y() const { return at<nm::field::BracketMatchPoints::p5_y_t>(nm::field::BracketMatchPoints::p5_y); }
};

// EffectSegmentLinkView -- Link data for an effect segment chain (step, prev, next, parent, flag).
struct EffectSegmentLinkView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr EffectSegmentLinkView from(u32 addr) { return EffectSegmentLinkView(addr); }
    static inline EffectSegmentLinkView from(P<void> p) { return EffectSegmentLinkView(p.a); }
    template <class T> static inline EffectSegmentLinkView from(P<T> p) { return EffectSegmentLinkView(p.a); }
    Ref<nm::field::EffectSegmentLink::step_t> step() const { return at<nm::field::EffectSegmentLink::step_t>(nm::field::EffectSegmentLink::step); }
    Ref<nm::field::EffectSegmentLink::prev_t> prev() const { return at<nm::field::EffectSegmentLink::prev_t>(nm::field::EffectSegmentLink::prev); }
    Ref<nm::field::EffectSegmentLink::next_t> next() const { return at<nm::field::EffectSegmentLink::next_t>(nm::field::EffectSegmentLink::next); }
    Ref<nm::field::EffectSegmentLink::parent_t> parent() const { return at<nm::field::EffectSegmentLink::parent_t>(nm::field::EffectSegmentLink::parent); }
    Ref<nm::field::EffectSegmentLink::flag_t> flag() const { return at<nm::field::EffectSegmentLink::flag_t>(nm::field::EffectSegmentLink::flag); }
};

// MenuDrawNodeView -- Menu draw node (flags, mesh pointer, sub-object, draw flags).
struct MenuDrawNodeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MenuDrawNodeView from(u32 addr) { return MenuDrawNodeView(addr); }
    static inline MenuDrawNodeView from(P<void> p) { return MenuDrawNodeView(p.a); }
    template <class T> static inline MenuDrawNodeView from(P<T> p) { return MenuDrawNodeView(p.a); }
    Ref<nm::field::MenuDrawNode::flags_t> flags() const { return at<nm::field::MenuDrawNode::flags_t>(nm::field::MenuDrawNode::flags); }
    Ref<nm::field::MenuDrawNode::word_8_t> word_8() const { return at<nm::field::MenuDrawNode::word_8_t>(nm::field::MenuDrawNode::word_8); }
    Ref<nm::field::MenuDrawNode::mesh_ptr_t> mesh_ptr() const { return at<nm::field::MenuDrawNode::mesh_ptr_t>(nm::field::MenuDrawNode::mesh_ptr); }
    Ref<nm::field::MenuDrawNode::word_10_t> word_10() const { return at<nm::field::MenuDrawNode::word_10_t>(nm::field::MenuDrawNode::word_10); }
    Ref<nm::field::MenuDrawNode::sub_object_t> sub_object() const { return at<nm::field::MenuDrawNode::sub_object_t>(nm::field::MenuDrawNode::sub_object); }
    Ref<nm::field::MenuDrawNode::draw_flags_t> draw_flags() const { return at<nm::field::MenuDrawNode::draw_flags_t>(nm::field::MenuDrawNode::draw_flags); }
};

// StoryBranchView -- Story-mode branch: condition flag index, base reward, next node and next scene.
struct StoryBranchView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr StoryBranchView from(u32 addr) { return StoryBranchView(addr); }
    static inline StoryBranchView from(P<void> p) { return StoryBranchView(p.a); }
    template <class T> static inline StoryBranchView from(P<T> p) { return StoryBranchView(p.a); }
    Ref<nm::field::StoryBranch::flag_idx_t> flag_idx() const { return at<nm::field::StoryBranch::flag_idx_t>(nm::field::StoryBranch::flag_idx); }
    Ref<nm::field::StoryBranch::base_reward_t> base_reward() const { return at<nm::field::StoryBranch::base_reward_t>(nm::field::StoryBranch::base_reward); }
    Ref<nm::field::StoryBranch::next_node_t> next_node() const { return at<nm::field::StoryBranch::next_node_t>(nm::field::StoryBranch::next_node); }
    Ref<nm::field::StoryBranch::next_scene_t> next_scene() const { return at<nm::field::StoryBranch::next_scene_t>(nm::field::StoryBranch::next_scene); }
    Ref<nm::field::StoryBranch::next_node_u_t> next_node_u() const { return at<nm::field::StoryBranch::next_node_u_t>(nm::field::StoryBranch::next_node_u); }
    Ref<nm::field::StoryBranch::word_14_t> word_14() const { return at<nm::field::StoryBranch::word_14_t>(nm::field::StoryBranch::word_14); }
};

// DrawTagNodeView -- Node of a tagged draw list (object, next, tag word).
struct DrawTagNodeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr DrawTagNodeView from(u32 addr) { return DrawTagNodeView(addr); }
    static inline DrawTagNodeView from(P<void> p) { return DrawTagNodeView(p.a); }
    template <class T> static inline DrawTagNodeView from(P<T> p) { return DrawTagNodeView(p.a); }
    Ref<nm::field::DrawTagNode::object_t> object() const { return at<nm::field::DrawTagNode::object_t>(nm::field::DrawTagNode::object); }
    Ref<nm::field::DrawTagNode::next_t> next() const { return at<nm::field::DrawTagNode::next_t>(nm::field::DrawTagNode::next); }
    Ref<nm::field::DrawTagNode::tag_word_t> tag_word() const { return at<nm::field::DrawTagNode::tag_word_t>(nm::field::DrawTagNode::tag_word); }
};

// SelectPageListView -- Superstar-select page state (left and right counts, cursor).
struct SelectPageListView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SelectPageListView from(u32 addr) { return SelectPageListView(addr); }
    static inline SelectPageListView from(P<void> p) { return SelectPageListView(p.a); }
    template <class T> static inline SelectPageListView from(P<T> p) { return SelectPageListView(p.a); }
    Ref<nm::field::SelectPageList::left_count_t> left_count() const { return at<nm::field::SelectPageList::left_count_t>(nm::field::SelectPageList::left_count); }
    Ref<nm::field::SelectPageList::right_count_t> right_count() const { return at<nm::field::SelectPageList::right_count_t>(nm::field::SelectPageList::right_count); }
    Ref<nm::field::SelectPageList::cursor_t> cursor() const { return at<nm::field::SelectPageList::cursor_t>(nm::field::SelectPageList::cursor); }
};

// MenuRowTailView -- Partial view of the tail of a menu row; only flags, word_16, label are named.
struct MenuRowTailView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MenuRowTailView from(u32 addr) { return MenuRowTailView(addr); }
    static inline MenuRowTailView from(P<void> p) { return MenuRowTailView(p.a); }
    template <class T> static inline MenuRowTailView from(P<T> p) { return MenuRowTailView(p.a); }
    Ref<nm::field::MenuRowTail::flags_t> flags() const { return at<nm::field::MenuRowTail::flags_t>(nm::field::MenuRowTail::flags); }
    Ref<nm::field::MenuRowTail::word_16_t> word_16() const { return at<nm::field::MenuRowTail::word_16_t>(nm::field::MenuRowTail::word_16); }
    Ref<nm::field::MenuRowTail::label_t> label() const { return at<nm::field::MenuRowTail::label_t>(nm::field::MenuRowTail::label); }
};

// RowFlagsTailView -- Partial view of a row's flag / label tail (alternate layout); only flags, word_10, label are named.
struct RowFlagsTailView : ViewBase {
    NM_CACHED_VIEW_CTORS(RowFlagsTailView, nm::native_data::MenuRow, nm::state::menu_row_at(a - 0x4Au))
    nm::HybridNativeCell<nm::field::RowFlagsTail::flags_t> flags() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::RowFlagsTail::flags };
    }
    nm::HybridNativeCell<nm::field::RowFlagsTail::word_10_t> word_10() const noexcept {
        return { rec_ ? &rec_->help_text : nullptr, a + nm::field::RowFlagsTail::word_10 };
    }
    nm::HybridNativeCell<nm::field::RowFlagsTail::label_t> label() const noexcept {
        return { rec_ ? &rec_->label : nullptr, a + nm::field::RowFlagsTail::label };
    }
};

// ControlFrameInputView -- One frame of control input (stick, recent held / pressed, previous held).
struct ControlFrameInputView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ControlFrameInputView from(u32 addr) { return ControlFrameInputView(addr); }
    static inline ControlFrameInputView from(P<void> p) { return ControlFrameInputView(p.a); }
    template <class T> static inline ControlFrameInputView from(P<T> p) { return ControlFrameInputView(p.a); }
    nm::HybridNativeCell<nm::field::ControlFrameInput::stick_x_t> stick_x() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlFrameInput::stick_x);
        return {nm::state::control_history_s16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlFrameInput::stick_y_t> stick_y() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlFrameInput::stick_y);
        return {nm::state::control_history_s16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlFrameInput::flag_8_t> flag_8() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlFrameInput::flag_8);
        return {nm::state::control_history_taunt_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::ControlFrameInput::held_recent_t, s16> held_recent() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlFrameInput::held_recent);
        return {nm::state::control_history_s16_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::ControlFrameInput::pressed_recent_t, s16> pressed_recent() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlFrameInput::pressed_recent);
        return {nm::state::control_history_s16_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::ControlFrameInput::held_prev_t> held_prev() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlFrameInput::held_prev);
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
};

// TabPicRecView -- Partial view of a tab picture record; only word_0, kind, word_10 are named.
struct TabPicRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TabPicRecView from(u32 addr) { return TabPicRecView(addr); }
    static inline TabPicRecView from(P<void> p) { return TabPicRecView(p.a); }
    template <class T> static inline TabPicRecView from(P<T> p) { return TabPicRecView(p.a); }
    Ref<nm::field::TabPicRec::word_0_t> word_0() const { return at<nm::field::TabPicRec::word_0_t>(nm::field::TabPicRec::word_0); }
    Ref<nm::field::TabPicRec::kind_t> kind() const { return at<nm::field::TabPicRec::kind_t>(nm::field::TabPicRec::kind); }
    Ref<nm::field::TabPicRec::word_10_t> word_10() const { return at<nm::field::TabPicRec::word_10_t>(nm::field::TabPicRec::word_10); }
};

// GlideCmdView -- Glide command (mode, x, y).
struct GlideCmdView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr GlideCmdView from(u32 addr) { return GlideCmdView(addr); }
    static inline GlideCmdView from(P<void> p) { return GlideCmdView(p.a); }
    template <class T> static inline GlideCmdView from(P<T> p) { return GlideCmdView(p.a); }
    Ref<nm::field::GlideCmd::mode_t> mode() const { return at<nm::field::GlideCmd::mode_t>(nm::field::GlideCmd::mode); }
    Ref<nm::field::GlideCmd::x_t> x() const { return at<nm::field::GlideCmd::x_t>(nm::field::GlideCmd::x); }
    Ref<nm::field::GlideCmd::y_t> y() const { return at<nm::field::GlideCmd::y_t>(nm::field::GlideCmd::y); }
};

// PackedMoveBytesView -- Eleven packed move bytes (b0 .. b10).
struct PackedMoveBytesView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PackedMoveBytesView from(u32 addr) { return PackedMoveBytesView(addr); }
    static inline PackedMoveBytesView from(P<void> p) { return PackedMoveBytesView(p.a); }
    template <class T> static inline PackedMoveBytesView from(P<T> p) { return PackedMoveBytesView(p.a); }
    Ref<nm::field::PackedMoveBytes::b0_t> b0() const { return at<nm::field::PackedMoveBytes::b0_t>(nm::field::PackedMoveBytes::b0); }
    Ref<nm::field::PackedMoveBytes::b1_t> b1() const { return at<nm::field::PackedMoveBytes::b1_t>(nm::field::PackedMoveBytes::b1); }
    Ref<nm::field::PackedMoveBytes::b2_t> b2() const { return at<nm::field::PackedMoveBytes::b2_t>(nm::field::PackedMoveBytes::b2); }
    Ref<nm::field::PackedMoveBytes::b3_t> b3() const { return at<nm::field::PackedMoveBytes::b3_t>(nm::field::PackedMoveBytes::b3); }
    Ref<nm::field::PackedMoveBytes::b4_t> b4() const { return at<nm::field::PackedMoveBytes::b4_t>(nm::field::PackedMoveBytes::b4); }
    Ref<nm::field::PackedMoveBytes::b5_t> b5() const { return at<nm::field::PackedMoveBytes::b5_t>(nm::field::PackedMoveBytes::b5); }
    Ref<nm::field::PackedMoveBytes::b6_t> b6() const { return at<nm::field::PackedMoveBytes::b6_t>(nm::field::PackedMoveBytes::b6); }
    Ref<nm::field::PackedMoveBytes::b7_t> b7() const { return at<nm::field::PackedMoveBytes::b7_t>(nm::field::PackedMoveBytes::b7); }
    Ref<nm::field::PackedMoveBytes::b8_t> b8() const { return at<nm::field::PackedMoveBytes::b8_t>(nm::field::PackedMoveBytes::b8); }
    Ref<nm::field::PackedMoveBytes::b9_t> b9() const { return at<nm::field::PackedMoveBytes::b9_t>(nm::field::PackedMoveBytes::b9); }
    Ref<nm::field::PackedMoveBytes::b10_t> b10() const { return at<nm::field::PackedMoveBytes::b10_t>(nm::field::PackedMoveBytes::b10); }
};

// PartTexInfoView -- Body-part texture info (format, depth, width, height).
struct PartTexInfoView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartTexInfoView from(u32 addr) { return PartTexInfoView(addr); }
    static inline PartTexInfoView from(P<void> p) { return PartTexInfoView(p.a); }
    template <class T> static inline PartTexInfoView from(P<T> p) { return PartTexInfoView(p.a); }
    Ref<nm::field::PartTexInfo::format_t> format() const { return at<nm::field::PartTexInfo::format_t>(nm::field::PartTexInfo::format); }
    Ref<nm::field::PartTexInfo::depth_t> depth() const { return at<nm::field::PartTexInfo::depth_t>(nm::field::PartTexInfo::depth); }
    Ref<nm::field::PartTexInfo::width_t> width() const { return at<nm::field::PartTexInfo::width_t>(nm::field::PartTexInfo::width); }
    Ref<nm::field::PartTexInfo::height_t> height() const { return at<nm::field::PartTexInfo::height_t>(nm::field::PartTexInfo::height); }
    Ref<nm::field::PartTexInfo::kind_2_t> kind_2() const { return at<nm::field::PartTexInfo::kind_2_t>(nm::field::PartTexInfo::kind_2); }
};

// PartColourPairView -- Two colour choices for a part.
struct PartColourPairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartColourPairView from(u32 addr) { return PartColourPairView(addr); }
    static inline PartColourPairView from(P<void> p) { return PartColourPairView(p.a); }
    template <class T> static inline PartColourPairView from(P<T> p) { return PartColourPairView(p.a); }
    Ref<nm::field::PartColourPair::col_a_t> col_a() const { return at<nm::field::PartColourPair::col_a_t>(nm::field::PartColourPair::col_a); }
    Ref<nm::field::PartColourPair::col_b_t> col_b() const { return at<nm::field::PartColourPair::col_b_t>(nm::field::PartColourPair::col_b); }
};

// SuperstarProfileView -- Superstar profile (style, stable, height, weights, voice).
struct SuperstarProfileView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SuperstarProfileView from(u32 addr) { return SuperstarProfileView(addr); }
    static inline SuperstarProfileView from(P<void> p) { return SuperstarProfileView(p.a); }
    template <class T> static inline SuperstarProfileView from(P<T> p) { return SuperstarProfileView(p.a); }
    Ref<nm::field::SuperstarProfile::style_t> style() const { return at<nm::field::SuperstarProfile::style_t>(nm::field::SuperstarProfile::style); }
    Ref<nm::field::SuperstarProfile::stable_t> stable() const { return at<nm::field::SuperstarProfile::stable_t>(nm::field::SuperstarProfile::stable); }
    Ref<nm::field::SuperstarProfile::height_t> height() const { return at<nm::field::SuperstarProfile::height_t>(nm::field::SuperstarProfile::height); }
    Ref<nm::field::SuperstarProfile::weight_a_t> weight_a() const { return at<nm::field::SuperstarProfile::weight_a_t>(nm::field::SuperstarProfile::weight_a); }
    Ref<nm::field::SuperstarProfile::weight_b_t> weight_b() const { return at<nm::field::SuperstarProfile::weight_b_t>(nm::field::SuperstarProfile::weight_b); }
    Ref<nm::field::SuperstarProfile::voice_t> voice() const { return at<nm::field::SuperstarProfile::voice_t>(nm::field::SuperstarProfile::voice); }
    Ref<nm::field::SuperstarProfile::height_u_t> height_u() const { return at<nm::field::SuperstarProfile::height_u_t>(nm::field::SuperstarProfile::height_u); }
    Ref<nm::field::SuperstarProfile::weight_a_u_t> weight_a_u() const { return at<nm::field::SuperstarProfile::weight_a_u_t>(nm::field::SuperstarProfile::weight_a_u); }
    Ref<nm::field::SuperstarProfile::weight_b_s_t> weight_b_s() const { return at<nm::field::SuperstarProfile::weight_b_s_t>(nm::field::SuperstarProfile::weight_b_s); }
    Ref<nm::field::SuperstarProfile::voice_u_t> voice_u() const { return at<nm::field::SuperstarProfile::voice_u_t>(nm::field::SuperstarProfile::voice_u); }
    Ref<nm::field::SuperstarProfile::byte_9_t> byte_9() const { return at<nm::field::SuperstarProfile::byte_9_t>(nm::field::SuperstarProfile::byte_9); }
};

// RosterMoveTailView -- Partial view of the move data at the tail of a roster record; only move_id, flag_2, flag_3, flag_4, move_id_s are named.
struct RosterMoveTailView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr RosterMoveTailView from(u32 addr) { return RosterMoveTailView(addr); }
    static inline RosterMoveTailView from(P<void> p) { return RosterMoveTailView(p.a); }
    template <class T> static inline RosterMoveTailView from(P<T> p) { return RosterMoveTailView(p.a); }
    Ref<nm::field::RosterMoveTail::move_id_t> move_id() const { return at<nm::field::RosterMoveTail::move_id_t>(nm::field::RosterMoveTail::move_id); }
    Ref<nm::field::RosterMoveTail::flag_2_t> flag_2() const { return at<nm::field::RosterMoveTail::flag_2_t>(nm::field::RosterMoveTail::flag_2); }
    Ref<nm::field::RosterMoveTail::flag_3_t> flag_3() const { return at<nm::field::RosterMoveTail::flag_3_t>(nm::field::RosterMoveTail::flag_3); }
    Ref<nm::field::RosterMoveTail::flag_4_t> flag_4() const { return at<nm::field::RosterMoveTail::flag_4_t>(nm::field::RosterMoveTail::flag_4); }
    Ref<nm::field::RosterMoveTail::move_id_s_t> move_id_s() const { return at<nm::field::RosterMoveTail::move_id_s_t>(nm::field::RosterMoveTail::move_id_s); }
};

// U16PairView -- Pair of unsigned 16-bit values.
struct U16PairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr U16PairView from(u32 addr) { return U16PairView(addr); }
    static inline U16PairView from(P<void> p) { return U16PairView(p.a); }
    template <class T> static inline U16PairView from(P<T> p) { return U16PairView(p.a); }
    Ref<nm::field::U16Pair::first_t> first() const { return at<nm::field::U16Pair::first_t>(nm::field::U16Pair::first); }
    Ref<nm::field::U16Pair::second_t> second() const { return at<nm::field::U16Pair::second_t>(nm::field::U16Pair::second); }
};

// S8PairView -- Pair of signed bytes.
struct S8PairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr S8PairView from(u32 addr) { return S8PairView(addr); }
    static inline S8PairView from(P<void> p) { return S8PairView(p.a); }
    template <class T> static inline S8PairView from(P<T> p) { return S8PairView(p.a); }
    Ref<nm::field::S8Pair::first_t> first() const { return at<nm::field::S8Pair::first_t>(nm::field::S8Pair::first); }
    Ref<nm::field::S8Pair::second_t> second() const { return at<nm::field::S8Pair::second_t>(nm::field::S8Pair::second); }
};

// S8TripleView -- Three signed bytes.
struct S8TripleView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr S8TripleView from(u32 addr) { return S8TripleView(addr); }
    static inline S8TripleView from(P<void> p) { return S8TripleView(p.a); }
    template <class T> static inline S8TripleView from(P<T> p) { return S8TripleView(p.a); }
    Ref<nm::field::S8Triple::v0_t> v0() const { return at<nm::field::S8Triple::v0_t>(nm::field::S8Triple::v0); }
    Ref<nm::field::S8Triple::v1_t> v1() const { return at<nm::field::S8Triple::v1_t>(nm::field::S8Triple::v1); }
    Ref<nm::field::S8Triple::v2_t> v2() const { return at<nm::field::S8Triple::v2_t>(nm::field::S8Triple::v2); }
};

// IntroPicSpecView -- Intro picture spec (picture id, palette id).
struct IntroPicSpecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroPicSpecView from(u32 addr) { return IntroPicSpecView(addr); }
    static inline IntroPicSpecView from(P<void> p) { return IntroPicSpecView(p.a); }
    template <class T> static inline IntroPicSpecView from(P<T> p) { return IntroPicSpecView(p.a); }
    Ref<nm::field::IntroPicSpec::pic_id_t> pic_id() const { return at<nm::field::IntroPicSpec::pic_id_t>(nm::field::IntroPicSpec::pic_id); }
    Ref<nm::field::IntroPicSpec::pal_id_t> pal_id() const { return at<nm::field::IntroPicSpec::pal_id_t>(nm::field::IntroPicSpec::pal_id); }
};

// MenuCamStepView -- Partial view of a menu camera step; only x, y are named.
struct MenuCamStepView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MenuCamStepView from(u32 addr) { return MenuCamStepView(addr); }
    static inline MenuCamStepView from(P<void> p) { return MenuCamStepView(p.a); }
    template <class T> static inline MenuCamStepView from(P<T> p) { return MenuCamStepView(p.a); }
    Ref<nm::field::MenuCamStep::x_t> x() const { return at<nm::field::MenuCamStep::x_t>(nm::field::MenuCamStep::x); }
    Ref<nm::field::MenuCamStep::y_t> y() const { return at<nm::field::MenuCamStep::y_t>(nm::field::MenuCamStep::y); }
};

// PictureScriptOutView -- Output of a picture script step (picture id and flag bytes).
struct PictureScriptOutView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PictureScriptOutView from(u32 addr) { return PictureScriptOutView(addr); }
    static inline PictureScriptOutView from(P<void> p) { return PictureScriptOutView(p.a); }
    template <class T> static inline PictureScriptOutView from(P<T> p) { return PictureScriptOutView(p.a); }
    Ref<nm::field::PictureScriptOut::pic_id_t> pic_id() const { return at<nm::field::PictureScriptOut::pic_id_t>(nm::field::PictureScriptOut::pic_id); }
    Ref<nm::field::PictureScriptOut::flag_2_t> flag_2() const { return at<nm::field::PictureScriptOut::flag_2_t>(nm::field::PictureScriptOut::flag_2); }
    Ref<nm::field::PictureScriptOut::flag_3_t> flag_3() const { return at<nm::field::PictureScriptOut::flag_3_t>(nm::field::PictureScriptOut::flag_3); }
    Ref<nm::field::PictureScriptOut::flag_4_t> flag_4() const { return at<nm::field::PictureScriptOut::flag_4_t>(nm::field::PictureScriptOut::flag_4); }
};

// BytePairView -- Pair of bytes.
struct BytePairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BytePairView from(u32 addr) { return BytePairView(addr); }
    static inline BytePairView from(P<void> p) { return BytePairView(p.a); }
    template <class T> static inline BytePairView from(P<T> p) { return BytePairView(p.a); }
    Ref<nm::field::BytePair::b0_t> b0() const { return at<nm::field::BytePair::b0_t>(nm::field::BytePair::b0); }
    Ref<nm::field::BytePair::b1_t> b1() const { return at<nm::field::BytePair::b1_t>(nm::field::BytePair::b1); }
};

// AudioScriptByteView -- Audio script command byte with two argument bytes.
struct AudioScriptByteView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr AudioScriptByteView from(u32 addr) { return AudioScriptByteView(addr); }
    static inline AudioScriptByteView from(P<void> p) { return AudioScriptByteView(p.a); }
    template <class T> static inline AudioScriptByteView from(P<T> p) { return AudioScriptByteView(p.a); }
    Ref<nm::field::AudioScriptByte::cmd_t> cmd() const { return at<nm::field::AudioScriptByte::cmd_t>(nm::field::AudioScriptByte::cmd); }
    Ref<nm::field::AudioScriptByte::arg1_t> arg1() const { return at<nm::field::AudioScriptByte::arg1_t>(nm::field::AudioScriptByte::arg1); }
    Ref<nm::field::AudioScriptByte::arg2_t> arg2() const { return at<nm::field::AudioScriptByte::arg2_t>(nm::field::AudioScriptByte::arg2); }
};

// U32PairView -- Pair of unsigned 32-bit values.
struct U32PairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr U32PairView from(u32 addr) { return U32PairView(addr); }
    static inline U32PairView from(P<void> p) { return U32PairView(p.a); }
    template <class T> static inline U32PairView from(P<T> p) { return U32PairView(p.a); }
    Ref<nm::field::U32Pair::first_t> first() const { return at<nm::field::U32Pair::first_t>(nm::field::U32Pair::first); }
    Ref<nm::field::U32Pair::second_t> second() const { return at<nm::field::U32Pair::second_t>(nm::field::U32Pair::second); }
};

// PartByte23View -- Partial view of a part entry (bytes 2 and 3); only b2, b3 are named.
struct PartByte23View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartByte23View from(u32 addr) { return PartByte23View(addr); }
    static inline PartByte23View from(P<void> p) { return PartByte23View(p.a); }
    template <class T> static inline PartByte23View from(P<T> p) { return PartByte23View(p.a); }
    Ref<nm::field::PartByte23::b2_t> b2() const { return at<nm::field::PartByte23::b2_t>(nm::field::PartByte23::b2); }
    Ref<nm::field::PartByte23::b3_t> b3() const { return at<nm::field::PartByte23::b3_t>(nm::field::PartByte23::b3); }
};

// S8Off12View -- Partial view of a byte record (signed bytes at offsets 1 and 2); only b1, b2 are named.
struct S8Off12View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr S8Off12View from(u32 addr) { return S8Off12View(addr); }
    static inline S8Off12View from(P<void> p) { return S8Off12View(p.a); }
    template <class T> static inline S8Off12View from(P<T> p) { return S8Off12View(p.a); }
    Ref<nm::field::S8Off12::b1_t> b1() const { return at<nm::field::S8Off12::b1_t>(nm::field::S8Off12::b1); }
    Ref<nm::field::S8Off12::b2_t> b2() const { return at<nm::field::S8Off12::b2_t>(nm::field::S8Off12::b2); }
};

// Vec3MixedYView -- Vector overlay with y typed as a value and x / z as raw bits.
struct Vec3MixedYView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Vec3MixedYView from(u32 addr) { return Vec3MixedYView(addr); }
    static inline Vec3MixedYView from(P<void> p) { return Vec3MixedYView(p.a); }
    template <class T> static inline Vec3MixedYView from(P<T> p) { return Vec3MixedYView(p.a); }
    nm::HybridNativeBitCastCell<nm::field::Vec3MixedY::x_bits_t, f32> x_bits() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3MixedY::x_bits);
        return {nm::state::native_f32_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::Vec3MixedY::y_t> y() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3MixedY::y);
        return {nm::state::native_f32_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::Vec3MixedY::z_bits_t, f32> z_bits() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3MixedY::z_bits);
        return {nm::state::native_f32_ptr(ga), ga};
    }
};

// Vec3MixedZView -- Vector overlay with z typed as a value and x / y as raw bits.
struct Vec3MixedZView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Vec3MixedZView from(u32 addr) { return Vec3MixedZView(addr); }
    static inline Vec3MixedZView from(P<void> p) { return Vec3MixedZView(p.a); }
    template <class T> static inline Vec3MixedZView from(P<T> p) { return Vec3MixedZView(p.a); }
    Ref<nm::field::Vec3MixedZ::x_bits_t> x_bits() const { return at<nm::field::Vec3MixedZ::x_bits_t>(nm::field::Vec3MixedZ::x_bits); }
    Ref<nm::field::Vec3MixedZ::y_bits_t> y_bits() const { return at<nm::field::Vec3MixedZ::y_bits_t>(nm::field::Vec3MixedZ::y_bits); }
    Ref<nm::field::Vec3MixedZ::z_t> z() const { return at<nm::field::Vec3MixedZ::z_t>(nm::field::Vec3MixedZ::z); }
};

// U16Triple2View -- Partial view of a record with 16-bit words at offsets 2, 4 and 6; only w2, w4, w6 are named.
struct U16Triple2View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr U16Triple2View from(u32 addr) { return U16Triple2View(addr); }
    static inline U16Triple2View from(P<void> p) { return U16Triple2View(p.a); }
    template <class T> static inline U16Triple2View from(P<T> p) { return U16Triple2View(p.a); }
    Ref<nm::field::U16Triple2::w2_t> w2() const { return at<nm::field::U16Triple2::w2_t>(nm::field::U16Triple2::w2); }
    Ref<nm::field::U16Triple2::w4_t> w4() const { return at<nm::field::U16Triple2::w4_t>(nm::field::U16Triple2::w4); }
    Ref<nm::field::U16Triple2::w6_t> w6() const { return at<nm::field::U16Triple2::w6_t>(nm::field::U16Triple2::w6); }
};

// RosterTail3View -- Partial view of the last bytes of a roster record; only b0, b1, b2 are named.
struct RosterTail3View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr RosterTail3View from(u32 addr) { return RosterTail3View(addr); }
    static inline RosterTail3View from(P<void> p) { return RosterTail3View(p.a); }
    template <class T> static inline RosterTail3View from(P<T> p) { return RosterTail3View(p.a); }
    Ref<nm::field::RosterTail3::b0_t> b0() const { return at<nm::field::RosterTail3::b0_t>(nm::field::RosterTail3::b0); }
    Ref<nm::field::RosterTail3::b1_t> b1() const { return at<nm::field::RosterTail3::b1_t>(nm::field::RosterTail3::b1); }
    Ref<nm::field::RosterTail3::b2_t> b2() const { return at<nm::field::RosterTail3::b2_t>(nm::field::RosterTail3::b2); }
};

// SoundDriverConfigView -- Sound driver start-up configuration (voice count, scheduler, heap, sample banks, sfx bank, command ring size).
struct SoundDriverConfigView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SoundDriverConfigView from(u32 addr) { return SoundDriverConfigView(addr); }
    static inline SoundDriverConfigView from(P<void> p) { return SoundDriverConfigView(p.a); }
    template <class T> static inline SoundDriverConfigView from(P<T> p) { return SoundDriverConfigView(p.a); }
    Ref<nm::field::SoundDriverConfig::rom_off_flags_t> rom_off_flags() const { return at<nm::field::SoundDriverConfig::rom_off_flags_t>(nm::field::SoundDriverConfig::rom_off_flags); }
    Ref<nm::field::SoundDriverConfig::voice_count_t> voice_count() const { return at<nm::field::SoundDriverConfig::voice_count_t>(nm::field::SoundDriverConfig::voice_count); }
    Ref<nm::field::SoundDriverConfig::scheduler_t> scheduler() const { return at<nm::field::SoundDriverConfig::scheduler_t>(nm::field::SoundDriverConfig::scheduler); }
    Ref<nm::field::SoundDriverConfig::heap_base_t> heap_base() const { return at<nm::field::SoundDriverConfig::heap_base_t>(nm::field::SoundDriverConfig::heap_base); }
    Ref<nm::field::SoundDriverConfig::heap_size_t> heap_size() const { return at<nm::field::SoundDriverConfig::heap_size_t>(nm::field::SoundDriverConfig::heap_size); }
    Ref<nm::field::SoundDriverConfig::sample_bank_tbl_t> sample_bank_tbl() const { return at<nm::field::SoundDriverConfig::sample_bank_tbl_t>(nm::field::SoundDriverConfig::sample_bank_tbl); }
    Ref<nm::field::SoundDriverConfig::sample_bank_wave_t> sample_bank_wave() const { return at<nm::field::SoundDriverConfig::sample_bank_wave_t>(nm::field::SoundDriverConfig::sample_bank_wave); }
    Ref<nm::field::SoundDriverConfig::sfx_bank_t> sfx_bank() const { return at<nm::field::SoundDriverConfig::sfx_bank_t>(nm::field::SoundDriverConfig::sfx_bank); }
    Ref<nm::field::SoundDriverConfig::cmd_ring_size_t> cmd_ring_size() const { return at<nm::field::SoundDriverConfig::cmd_ring_size_t>(nm::field::SoundDriverConfig::cmd_ring_size); }
    Ref<nm::field::SoundDriverConfig::alt_pi_handle_t> alt_pi_handle() const { return at<nm::field::SoundDriverConfig::alt_pi_handle_t>(nm::field::SoundDriverConfig::alt_pi_handle); }
    Ref<nm::field::SoundDriverConfig::b1c_t> b1c() const { return at<nm::field::SoundDriverConfig::b1c_t>(nm::field::SoundDriverConfig::b1c); }
};

// AbilitiesRecordView -- Abilities record (style, ally ids and roles, manager flag, stats).
struct AbilitiesRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr AbilitiesRecordView from(u32 addr) { return AbilitiesRecordView(addr); }
    static inline AbilitiesRecordView from(P<void> p) { return AbilitiesRecordView(p.a); }
    template <class T> static inline AbilitiesRecordView from(P<T> p) { return AbilitiesRecordView(p.a); }
    Ref<nm::field::AbilitiesRecord::style_t> style() const { return at<nm::field::AbilitiesRecord::style_t>(nm::field::AbilitiesRecord::style); }
    Ref<nm::field::AbilitiesRecord::field_2_t> field_2() const { return at<nm::field::AbilitiesRecord::field_2_t>(nm::field::AbilitiesRecord::field_2); }
    Ref<nm::field::AbilitiesRecord::field_4_t> field_4() const { return at<nm::field::AbilitiesRecord::field_4_t>(nm::field::AbilitiesRecord::field_4); }
    Ref<nm::field::AbilitiesRecord::ally_id_0_t> ally_id_0() const { return at<nm::field::AbilitiesRecord::ally_id_0_t>(nm::field::AbilitiesRecord::ally_id_0); }
    Ref<nm::field::AbilitiesRecord::ally_id_1_t> ally_id_1() const { return at<nm::field::AbilitiesRecord::ally_id_1_t>(nm::field::AbilitiesRecord::ally_id_1); }
    Ref<nm::field::AbilitiesRecord::ally_id_2_t> ally_id_2() const { return at<nm::field::AbilitiesRecord::ally_id_2_t>(nm::field::AbilitiesRecord::ally_id_2); }
    Ref<nm::field::AbilitiesRecord::ally_id_3_t> ally_id_3() const { return at<nm::field::AbilitiesRecord::ally_id_3_t>(nm::field::AbilitiesRecord::ally_id_3); }
    Ref<nm::field::AbilitiesRecord::ally_role_0_t> ally_role_0() const { return at<nm::field::AbilitiesRecord::ally_role_0_t>(nm::field::AbilitiesRecord::ally_role_0); }
    Ref<nm::field::AbilitiesRecord::ally_role_1_t> ally_role_1() const { return at<nm::field::AbilitiesRecord::ally_role_1_t>(nm::field::AbilitiesRecord::ally_role_1); }
    Ref<nm::field::AbilitiesRecord::ally_role_2_t> ally_role_2() const { return at<nm::field::AbilitiesRecord::ally_role_2_t>(nm::field::AbilitiesRecord::ally_role_2); }
    Ref<nm::field::AbilitiesRecord::ally_role_3_t> ally_role_3() const { return at<nm::field::AbilitiesRecord::ally_role_3_t>(nm::field::AbilitiesRecord::ally_role_3); }
    Ref<nm::field::AbilitiesRecord::manager_flag_t> manager_flag() const { return at<nm::field::AbilitiesRecord::manager_flag_t>(nm::field::AbilitiesRecord::manager_flag); }
    Ref<nm::field::AbilitiesRecord::stat_0_t> stat_0() const { return at<nm::field::AbilitiesRecord::stat_0_t>(nm::field::AbilitiesRecord::stat_0); }
    Ref<nm::field::AbilitiesRecord::stat_1_t> stat_1() const { return at<nm::field::AbilitiesRecord::stat_1_t>(nm::field::AbilitiesRecord::stat_1); }
    Ref<nm::field::AbilitiesRecord::stat_2_t> stat_2() const { return at<nm::field::AbilitiesRecord::stat_2_t>(nm::field::AbilitiesRecord::stat_2); }
    Ref<nm::field::AbilitiesRecord::stat_3_t> stat_3() const { return at<nm::field::AbilitiesRecord::stat_3_t>(nm::field::AbilitiesRecord::stat_3); }
    Ref<nm::field::AbilitiesRecord::stat_4_t> stat_4() const { return at<nm::field::AbilitiesRecord::stat_4_t>(nm::field::AbilitiesRecord::stat_4); }
    Ref<nm::field::AbilitiesRecord::stat_5_t> stat_5() const { return at<nm::field::AbilitiesRecord::stat_5_t>(nm::field::AbilitiesRecord::stat_5); }
    Ref<nm::field::AbilitiesRecord::stat_6_t> stat_6() const { return at<nm::field::AbilitiesRecord::stat_6_t>(nm::field::AbilitiesRecord::stat_6); }
    Ref<nm::field::AbilitiesRecord::stat_7_t> stat_7() const { return at<nm::field::AbilitiesRecord::stat_7_t>(nm::field::AbilitiesRecord::stat_7); }
    Ref<nm::field::AbilitiesRecord::word_c_t> word_c() const { return at<nm::field::AbilitiesRecord::word_c_t>(nm::field::AbilitiesRecord::word_c); }
};

// CostumeLooksChunkView -- Chunk of packed costume looks words with alternate typed overlays.
struct CostumeLooksChunkView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr CostumeLooksChunkView from(u32 addr) { return CostumeLooksChunkView(addr); }
    static inline CostumeLooksChunkView from(P<void> p) { return CostumeLooksChunkView(p.a); }
    template <class T> static inline CostumeLooksChunkView from(P<T> p) { return CostumeLooksChunkView(p.a); }
    Ref<nm::field::CostumeLooksChunk::w0_t> w0() const { return at<nm::field::CostumeLooksChunk::w0_t>(nm::field::CostumeLooksChunk::w0); }
    Ref<nm::field::CostumeLooksChunk::w4_t> w4() const { return at<nm::field::CostumeLooksChunk::w4_t>(nm::field::CostumeLooksChunk::w4); }
    Ref<nm::field::CostumeLooksChunk::w8_t> w8() const { return at<nm::field::CostumeLooksChunk::w8_t>(nm::field::CostumeLooksChunk::w8); }
    Ref<nm::field::CostumeLooksChunk::w12_t> w12() const { return at<nm::field::CostumeLooksChunk::w12_t>(nm::field::CostumeLooksChunk::w12); }
    Ref<nm::field::CostumeLooksChunk::w4_u_t> w4_u() const { return at<nm::field::CostumeLooksChunk::w4_u_t>(nm::field::CostumeLooksChunk::w4_u); }
    Ref<nm::field::CostumeLooksChunk::w8_u_t> w8_u() const { return at<nm::field::CostumeLooksChunk::w8_u_t>(nm::field::CostumeLooksChunk::w8_u); }
    Ref<nm::field::CostumeLooksChunk::w12_u_t> w12_u() const { return at<nm::field::CostumeLooksChunk::w12_u_t>(nm::field::CostumeLooksChunk::w12_u); }
    Ref<nm::field::CostumeLooksChunk::b12_t> b12() const { return at<nm::field::CostumeLooksChunk::b12_t>(nm::field::CostumeLooksChunk::b12); }
    Ref<nm::field::CostumeLooksChunk::b13_t> b13() const { return at<nm::field::CostumeLooksChunk::b13_t>(nm::field::CostumeLooksChunk::b13); }
    Ref<nm::field::CostumeLooksChunk::b14_t> b14() const { return at<nm::field::CostumeLooksChunk::b14_t>(nm::field::CostumeLooksChunk::b14); }
};

// WordQuadTailView -- Four words followed by trailing bytes.
struct WordQuadTailView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WordQuadTailView from(u32 addr) { return WordQuadTailView(addr); }
    static inline WordQuadTailView from(P<void> p) { return WordQuadTailView(p.a); }
    template <class T> static inline WordQuadTailView from(P<T> p) { return WordQuadTailView(p.a); }
    Ref<nm::field::WordQuadTail::w0_t> w0() const { return at<nm::field::WordQuadTail::w0_t>(nm::field::WordQuadTail::w0); }
    Ref<nm::field::WordQuadTail::w1_t> w1() const { return at<nm::field::WordQuadTail::w1_t>(nm::field::WordQuadTail::w1); }
    Ref<nm::field::WordQuadTail::w2_t> w2() const { return at<nm::field::WordQuadTail::w2_t>(nm::field::WordQuadTail::w2); }
    Ref<nm::field::WordQuadTail::w3_t> w3() const { return at<nm::field::WordQuadTail::w3_t>(nm::field::WordQuadTail::w3); }
    Ref<nm::field::WordQuadTail::b8_t> b8() const { return at<nm::field::WordQuadTail::b8_t>(nm::field::WordQuadTail::b8); }
    Ref<nm::field::WordQuadTail::b9_t> b9() const { return at<nm::field::WordQuadTail::b9_t>(nm::field::WordQuadTail::b9); }
    Ref<nm::field::WordQuadTail::b10_t> b10() const { return at<nm::field::WordQuadTail::b10_t>(nm::field::WordQuadTail::b10); }
};

// Bytes4View -- Four bytes (with a signed overlay of b2).
struct Bytes4View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Bytes4View from(u32 addr) { return Bytes4View(addr); }
    static inline Bytes4View from(P<void> p) { return Bytes4View(p.a); }
    template <class T> static inline Bytes4View from(P<T> p) { return Bytes4View(p.a); }
    Ref<nm::field::Bytes4::b0_t> b0() const { return at<nm::field::Bytes4::b0_t>(nm::field::Bytes4::b0); }
    Ref<nm::field::Bytes4::b1_t> b1() const { return at<nm::field::Bytes4::b1_t>(nm::field::Bytes4::b1); }
    Ref<nm::field::Bytes4::b2_t> b2() const { return at<nm::field::Bytes4::b2_t>(nm::field::Bytes4::b2); }
    Ref<nm::field::Bytes4::b3_t> b3() const { return at<nm::field::Bytes4::b3_t>(nm::field::Bytes4::b3); }
    Ref<nm::field::Bytes4::b2_s_t> b2_s() const { return at<nm::field::Bytes4::b2_s_t>(nm::field::Bytes4::b2_s); }
};

// SpanEndPairView -- Partial view of a span record (lo / hi end values); only lo, hi are named.
struct SpanEndPairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SpanEndPairView from(u32 addr) { return SpanEndPairView(addr); }
    static inline SpanEndPairView from(P<void> p) { return SpanEndPairView(p.a); }
    template <class T> static inline SpanEndPairView from(P<T> p) { return SpanEndPairView(p.a); }
    Ref<nm::field::SpanEndPair::lo_t> lo() const { return at<nm::field::SpanEndPair::lo_t>(nm::field::SpanEndPair::lo); }
    Ref<nm::field::SpanEndPair::hi_t> hi() const { return at<nm::field::SpanEndPair::hi_t>(nm::field::SpanEndPair::hi); }
};

// OSSchedView -- Partial view of the scheduler (retrace message, message count, current audio and graphics tasks); only retrace_msg, msg_count, current_audio_task, current_audio_task_u, current_gfx_task are named.
struct OSSchedView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSSchedView from(u32 addr) { return OSSchedView(addr); }
    static inline OSSchedView from(P<void> p) { return OSSchedView(p.a); }
    template <class T> static inline OSSchedView from(P<T> p) { return OSSchedView(p.a); }
    Ref<nm::field::OSSched::retrace_msg_t> retrace_msg() const { return at<nm::field::OSSched::retrace_msg_t>(nm::field::OSSched::retrace_msg); }
    Ref<nm::field::OSSched::msg_count_t> msg_count() const { return at<nm::field::OSSched::msg_count_t>(nm::field::OSSched::msg_count); }
    Ref<nm::field::OSSched::current_audio_task_t> current_audio_task() const { return at<nm::field::OSSched::current_audio_task_t>(nm::field::OSSched::current_audio_task); }
    Ref<nm::field::OSSched::current_audio_task_u_t> current_audio_task_u() const { return at<nm::field::OSSched::current_audio_task_u_t>(nm::field::OSSched::current_audio_task_u); }
    Ref<nm::field::OSSched::current_gfx_task_t> current_gfx_task() const { return at<nm::field::OSSched::current_gfx_task_t>(nm::field::OSSched::current_gfx_task); }
};

// PlayerSetupLayoutView -- Four slot values of a player-setup layout.
struct PlayerSetupLayoutView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PlayerSetupLayoutView from(u32 addr) { return PlayerSetupLayoutView(addr); }
    static inline PlayerSetupLayoutView from(P<void> p) { return PlayerSetupLayoutView(p.a); }
    template <class T> static inline PlayerSetupLayoutView from(P<T> p) { return PlayerSetupLayoutView(p.a); }
    Ref<nm::field::PlayerSetupLayout::slot_0_t> slot_0() const { return at<nm::field::PlayerSetupLayout::slot_0_t>(nm::field::PlayerSetupLayout::slot_0); }
    Ref<nm::field::PlayerSetupLayout::slot_1_t> slot_1() const { return at<nm::field::PlayerSetupLayout::slot_1_t>(nm::field::PlayerSetupLayout::slot_1); }
    Ref<nm::field::PlayerSetupLayout::slot_2_t> slot_2() const { return at<nm::field::PlayerSetupLayout::slot_2_t>(nm::field::PlayerSetupLayout::slot_2); }
    Ref<nm::field::PlayerSetupLayout::slot_3_t> slot_3() const { return at<nm::field::PlayerSetupLayout::slot_3_t>(nm::field::PlayerSetupLayout::slot_3); }
};

// MoveTableRecordView -- Move table row (three bytes plus flags).
struct MoveTableRecordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveTableRecordView from(u32 addr) { return MoveTableRecordView(addr); }
    static inline MoveTableRecordView from(P<void> p) { return MoveTableRecordView(p.a); }
    template <class T> static inline MoveTableRecordView from(P<T> p) { return MoveTableRecordView(p.a); }
    Ref<nm::field::MoveTableRecord::b0_t> b0() const { return at<nm::field::MoveTableRecord::b0_t>(nm::field::MoveTableRecord::b0); }
    Ref<nm::field::MoveTableRecord::b1_t> b1() const { return at<nm::field::MoveTableRecord::b1_t>(nm::field::MoveTableRecord::b1); }
    Ref<nm::field::MoveTableRecord::b2_t> b2() const { return at<nm::field::MoveTableRecord::b2_t>(nm::field::MoveTableRecord::b2); }
    Ref<nm::field::MoveTableRecord::flags_t> flags() const { return at<nm::field::MoveTableRecord::flags_t>(nm::field::MoveTableRecord::flags); }
};

// ALVoiceConfigView -- libultra audio: voice allocation settings (priority, fx bus, unity pitch).
struct ALVoiceConfigView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALVoiceConfigView from(u32 addr) { return ALVoiceConfigView(addr); }
    static inline ALVoiceConfigView from(P<void> p) { return ALVoiceConfigView(p.a); }
    template <class T> static inline ALVoiceConfigView from(P<T> p) { return ALVoiceConfigView(p.a); }
    Ref<nm::field::ALVoiceConfig::priority_t> priority() const { return at<nm::field::ALVoiceConfig::priority_t>(nm::field::ALVoiceConfig::priority); }
    Ref<nm::field::ALVoiceConfig::fx_bus_t> fx_bus() const { return at<nm::field::ALVoiceConfig::fx_bus_t>(nm::field::ALVoiceConfig::fx_bus); }
    Ref<nm::field::ALVoiceConfig::unity_pitch_t> unity_pitch() const { return at<nm::field::ALVoiceConfig::unity_pitch_t>(nm::field::ALVoiceConfig::unity_pitch); }
};

// DivMod64View -- 64-bit quotient and remainder stored as hi / lo words.
struct DivMod64View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr DivMod64View from(u32 addr) { return DivMod64View(addr); }
    static inline DivMod64View from(P<void> p) { return DivMod64View(p.a); }
    template <class T> static inline DivMod64View from(P<T> p) { return DivMod64View(p.a); }
    Ref<nm::field::DivMod64::q_hi_t> q_hi() const { return at<nm::field::DivMod64::q_hi_t>(nm::field::DivMod64::q_hi); }
    Ref<nm::field::DivMod64::q_lo_t> q_lo() const { return at<nm::field::DivMod64::q_lo_t>(nm::field::DivMod64::q_lo); }
    Ref<nm::field::DivMod64::r_hi_t> r_hi() const { return at<nm::field::DivMod64::r_hi_t>(nm::field::DivMod64::r_hi); }
    Ref<nm::field::DivMod64::r_lo_t> r_lo() const { return at<nm::field::DivMod64::r_lo_t>(nm::field::DivMod64::r_lo); }
};

// FramePanelRecView -- Frame panel placement (x, y, width).
struct FramePanelRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr FramePanelRecView from(u32 addr) { return FramePanelRecView(addr); }
    static inline FramePanelRecView from(P<void> p) { return FramePanelRecView(p.a); }
    template <class T> static inline FramePanelRecView from(P<T> p) { return FramePanelRecView(p.a); }
    Ref<nm::field::FramePanelRec::x_t> x() const { return at<nm::field::FramePanelRec::x_t>(nm::field::FramePanelRec::x); }
    Ref<nm::field::FramePanelRec::y_t> y() const { return at<nm::field::FramePanelRec::y_t>(nm::field::FramePanelRec::y); }
    Ref<nm::field::FramePanelRec::w_t> w() const { return at<nm::field::FramePanelRec::w_t>(nm::field::FramePanelRec::w); }
};

// PartChoiceEntryView -- Part choice entry (label, kind).
struct PartChoiceEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartChoiceEntryView from(u32 addr) { return PartChoiceEntryView(addr); }
    static inline PartChoiceEntryView from(P<void> p) { return PartChoiceEntryView(p.a); }
    template <class T> static inline PartChoiceEntryView from(P<T> p) { return PartChoiceEntryView(p.a); }
    Ref<nm::field::PartChoiceEntry::label_t> label() const { return at<nm::field::PartChoiceEntry::label_t>(nm::field::PartChoiceEntry::label); }
    Ref<nm::field::PartChoiceEntry::kind_t> kind() const { return at<nm::field::PartChoiceEntry::kind_t>(nm::field::PartChoiceEntry::kind); }
};

// MoveSlotEntryView -- Move slot entry (move id, flag bytes, trailing word).
struct MoveSlotEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveSlotEntryView from(u32 addr) { return MoveSlotEntryView(addr); }
    static inline MoveSlotEntryView from(P<void> p) { return MoveSlotEntryView(p.a); }
    template <class T> static inline MoveSlotEntryView from(P<T> p) { return MoveSlotEntryView(p.a); }
    Ref<nm::field::MoveSlotEntry::move_id_t> move_id() const { return at<nm::field::MoveSlotEntry::move_id_t>(nm::field::MoveSlotEntry::move_id); }
    Ref<nm::field::MoveSlotEntry::flag_2_t> flag_2() const { return at<nm::field::MoveSlotEntry::flag_2_t>(nm::field::MoveSlotEntry::flag_2); }
    Ref<nm::field::MoveSlotEntry::flag_3_t> flag_3() const { return at<nm::field::MoveSlotEntry::flag_3_t>(nm::field::MoveSlotEntry::flag_3); }
    Ref<nm::field::MoveSlotEntry::flag_4_t> flag_4() const { return at<nm::field::MoveSlotEntry::flag_4_t>(nm::field::MoveSlotEntry::flag_4); }
    Ref<nm::field::MoveSlotEntry::word_a_t> word_a() const { return at<nm::field::MoveSlotEntry::word_a_t>(nm::field::MoveSlotEntry::word_a); }
};

// Vec3sView -- Vector of 16-bit components with extra trailing words.
struct Vec3sView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Vec3sView from(u32 addr) { return Vec3sView(addr); }
    static inline Vec3sView from(P<void> p) { return Vec3sView(p.a); }
    template <class T> static inline Vec3sView from(P<T> p) { return Vec3sView(p.a); }
    Ref<nm::field::Vec3s::x_t> x() const { return at<nm::field::Vec3s::x_t>(nm::field::Vec3s::x); }
    Ref<nm::field::Vec3s::y_t> y() const { return at<nm::field::Vec3s::y_t>(nm::field::Vec3s::y); }
    Ref<nm::field::Vec3s::z_t> z() const { return at<nm::field::Vec3s::z_t>(nm::field::Vec3s::z); }
    Ref<nm::field::Vec3s::s3_t> s3() const { return at<nm::field::Vec3s::s3_t>(nm::field::Vec3s::s3); }
    Ref<nm::field::Vec3s::s4_t> s4() const { return at<nm::field::Vec3s::s4_t>(nm::field::Vec3s::s4); }
    Ref<nm::field::Vec3s::w8_t> w8() const { return at<nm::field::Vec3s::w8_t>(nm::field::Vec3s::w8); }
    Ref<nm::field::Vec3s::wc_t> wc() const { return at<nm::field::Vec3s::wc_t>(nm::field::Vec3s::wc); }
    Ref<nm::field::Vec3s::w10_t> w10() const { return at<nm::field::Vec3s::w10_t>(nm::field::Vec3s::w10); }
};

// PartPicHeaderView -- Partial view of a part picture header (kind, width, height); only kind, width, height are named.
struct PartPicHeaderView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartPicHeaderView from(u32 addr) { return PartPicHeaderView(addr); }
    static inline PartPicHeaderView from(P<void> p) { return PartPicHeaderView(p.a); }
    template <class T> static inline PartPicHeaderView from(P<T> p) { return PartPicHeaderView(p.a); }
    Ref<nm::field::PartPicHeader::kind_t> kind() const { return at<nm::field::PartPicHeader::kind_t>(nm::field::PartPicHeader::kind); }
    Ref<nm::field::PartPicHeader::width_t> width() const { return at<nm::field::PartPicHeader::width_t>(nm::field::PartPicHeader::width); }
    Ref<nm::field::PartPicHeader::height_t> height() const { return at<nm::field::PartPicHeader::height_t>(nm::field::PartPicHeader::height); }
};

// FileInfoRecView -- ROM file info (ROM start, ROM end, size).
struct FileInfoRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr FileInfoRecView from(u32 addr) { return FileInfoRecView(addr); }
    static inline FileInfoRecView from(P<void> p) { return FileInfoRecView(p.a); }
    template <class T> static inline FileInfoRecView from(P<T> p) { return FileInfoRecView(p.a); }
    Ref<nm::field::FileInfoRec::rom_start_t> rom_start() const { return at<nm::field::FileInfoRec::rom_start_t>(nm::field::FileInfoRec::rom_start); }
    Ref<nm::field::FileInfoRec::rom_end_t> rom_end() const { return at<nm::field::FileInfoRec::rom_end_t>(nm::field::FileInfoRec::rom_end); }
    Ref<nm::field::FileInfoRec::size_t> size() const { return at<nm::field::FileInfoRec::size_t>(nm::field::FileInfoRec::size); }
};

// ALADPCMloopView -- libultra audio: ADPCM loop descriptor (start, end, count).
struct ALADPCMloopView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALADPCMloopView from(u32 addr) { return ALADPCMloopView(addr); }
    static inline ALADPCMloopView from(P<void> p) { return ALADPCMloopView(p.a); }
    template <class T> static inline ALADPCMloopView from(P<T> p) { return ALADPCMloopView(p.a); }
    Ref<nm::field::ALADPCMloop::start_t> start() const { return at<nm::field::ALADPCMloop::start_t>(nm::field::ALADPCMloop::start); }
    Ref<nm::field::ALADPCMloop::end_t> end() const { return at<nm::field::ALADPCMloop::end_t>(nm::field::ALADPCMloop::end); }
    Ref<nm::field::ALADPCMloop::count_t> count() const { return at<nm::field::ALADPCMloop::count_t>(nm::field::ALADPCMloop::count); }
    Ref<nm::field::ALADPCMloop::end_u_t> end_u() const { return at<nm::field::ALADPCMloop::end_u_t>(nm::field::ALADPCMloop::end_u); }
};

// HudPopupPairView -- Two HUD popup objects, each with a timer.
struct HudPopupPairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr HudPopupPairView from(u32 addr) { return HudPopupPairView(addr); }
    static inline HudPopupPairView from(P<void> p) { return HudPopupPairView(p.a); }
    template <class T> static inline HudPopupPairView from(P<T> p) { return HudPopupPairView(p.a); }
    Ref<nm::field::HudPopupPair::obj0_t> obj0() const { return at<nm::field::HudPopupPair::obj0_t>(nm::field::HudPopupPair::obj0); }
    Ref<nm::field::HudPopupPair::timer0_t> timer0() const { return at<nm::field::HudPopupPair::timer0_t>(nm::field::HudPopupPair::timer0); }
    Ref<nm::field::HudPopupPair::obj1_t> obj1() const { return at<nm::field::HudPopupPair::obj1_t>(nm::field::HudPopupPair::obj1); }
    Ref<nm::field::HudPopupPair::timer1_t> timer1() const { return at<nm::field::HudPopupPair::timer1_t>(nm::field::HudPopupPair::timer1); }
};

// OSContStatusView -- libultra controller status (type, status, error number) with alternate typed overlays.
struct OSContStatusView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSContStatusView from(u32 addr) { return OSContStatusView(addr); }
    static inline OSContStatusView from(P<void> p) { return OSContStatusView(p.a); }
    template <class T> static inline OSContStatusView from(P<T> p) { return OSContStatusView(p.a); }
    Ref<nm::field::OSContStatus::type_t> type() const { return at<nm::field::OSContStatus::type_t>(nm::field::OSContStatus::type); }
    Ref<nm::field::OSContStatus::status_t> status() const { return at<nm::field::OSContStatus::status_t>(nm::field::OSContStatus::status); }
    Ref<nm::field::OSContStatus::err_no_t> err_no() const { return at<nm::field::OSContStatus::err_no_t>(nm::field::OSContStatus::err_no); }
    Ref<nm::field::OSContStatus::status_u16_t> status_u16() const { return at<nm::field::OSContStatus::status_u16_t>(nm::field::OSContStatus::status_u16); }
    Ref<nm::field::OSContStatus::err_no_u_t> err_no_u() const { return at<nm::field::OSContStatus::err_no_u_t>(nm::field::OSContStatus::err_no_u); }
    Ref<nm::field::OSContStatus::err_no_2_t> err_no_2() const { return at<nm::field::OSContStatus::err_no_2_t>(nm::field::OSContStatus::err_no_2); }
};

// PifContReplyView -- Raw controller reply bytes returned by the PIF.
struct PifContReplyView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PifContReplyView from(u32 addr) { return PifContReplyView(addr); }
    static inline PifContReplyView from(P<void> p) { return PifContReplyView(p.a); }
    template <class T> static inline PifContReplyView from(P<T> p) { return PifContReplyView(p.a); }
    Ref<nm::field::PifContReply::b1_t> b1() const { return at<nm::field::PifContReply::b1_t>(nm::field::PifContReply::b1); }
    Ref<nm::field::PifContReply::b2_t> b2() const { return at<nm::field::PifContReply::b2_t>(nm::field::PifContReply::b2); }
    Ref<nm::field::PifContReply::b3_t> b3() const { return at<nm::field::PifContReply::b3_t>(nm::field::PifContReply::b3); }
    Ref<nm::field::PifContReply::b4_t> b4() const { return at<nm::field::PifContReply::b4_t>(nm::field::PifContReply::b4); }
    Ref<nm::field::PifContReply::b5_t> b5() const { return at<nm::field::PifContReply::b5_t>(nm::field::PifContReply::b5); }
    Ref<nm::field::PifContReply::b6_t> b6() const { return at<nm::field::PifContReply::b6_t>(nm::field::PifContReply::b6); }
};

// VsCardNameEntryView -- Name placement entry for the VS card (offsets and widths).
struct VsCardNameEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr VsCardNameEntryView from(u32 addr) { return VsCardNameEntryView(addr); }
    static inline VsCardNameEntryView from(P<void> p) { return VsCardNameEntryView(p.a); }
    template <class T> static inline VsCardNameEntryView from(P<T> p) { return VsCardNameEntryView(p.a); }
    Ref<nm::field::VsCardNameEntry::x_off_t> x_off() const { return at<nm::field::VsCardNameEntry::x_off_t>(nm::field::VsCardNameEntry::x_off); }
    Ref<nm::field::VsCardNameEntry::y_off_t> y_off() const { return at<nm::field::VsCardNameEntry::y_off_t>(nm::field::VsCardNameEntry::y_off); }
    Ref<nm::field::VsCardNameEntry::w_t> w() const { return at<nm::field::VsCardNameEntry::w_t>(nm::field::VsCardNameEntry::w); }
    Ref<nm::field::VsCardNameEntry::x2_t> x2() const { return at<nm::field::VsCardNameEntry::x2_t>(nm::field::VsCardNameEntry::x2); }
    Ref<nm::field::VsCardNameEntry::y2_t> y2() const { return at<nm::field::VsCardNameEntry::y2_t>(nm::field::VsCardNameEntry::y2); }
    Ref<nm::field::VsCardNameEntry::w2_t> w2() const { return at<nm::field::VsCardNameEntry::w2_t>(nm::field::VsCardNameEntry::w2); }
};

// BitWidthTable6View -- Six bit widths used to pack a record.
struct BitWidthTable6View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BitWidthTable6View from(u32 addr) { return BitWidthTable6View(addr); }
    static inline BitWidthTable6View from(P<void> p) { return BitWidthTable6View(p.a); }
    template <class T> static inline BitWidthTable6View from(P<T> p) { return BitWidthTable6View(p.a); }
    Ref<nm::field::BitWidthTable6::w0_t> w0() const { return at<nm::field::BitWidthTable6::w0_t>(nm::field::BitWidthTable6::w0); }
    Ref<nm::field::BitWidthTable6::w1_t> w1() const { return at<nm::field::BitWidthTable6::w1_t>(nm::field::BitWidthTable6::w1); }
    Ref<nm::field::BitWidthTable6::w2_t> w2() const { return at<nm::field::BitWidthTable6::w2_t>(nm::field::BitWidthTable6::w2); }
    Ref<nm::field::BitWidthTable6::w3_t> w3() const { return at<nm::field::BitWidthTable6::w3_t>(nm::field::BitWidthTable6::w3); }
    Ref<nm::field::BitWidthTable6::w4_t> w4() const { return at<nm::field::BitWidthTable6::w4_t>(nm::field::BitWidthTable6::w4); }
    Ref<nm::field::BitWidthTable6::w5_t> w5() const { return at<nm::field::BitWidthTable6::w5_t>(nm::field::BitWidthTable6::w5); }
};

// StorySaveTextRecView -- Story save text record (id and detail bytes).
struct StorySaveTextRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr StorySaveTextRecView from(u32 addr) { return StorySaveTextRecView(addr); }
    static inline StorySaveTextRecView from(P<void> p) { return StorySaveTextRecView(p.a); }
    template <class T> static inline StorySaveTextRecView from(P<T> p) { return StorySaveTextRecView(p.a); }
    Ref<nm::field::StorySaveTextRec::id_t> id() const { return at<nm::field::StorySaveTextRec::id_t>(nm::field::StorySaveTextRec::id); }
    Ref<nm::field::StorySaveTextRec::b2_t> b2() const { return at<nm::field::StorySaveTextRec::b2_t>(nm::field::StorySaveTextRec::b2); }
    Ref<nm::field::StorySaveTextRec::b3_t> b3() const { return at<nm::field::StorySaveTextRec::b3_t>(nm::field::StorySaveTextRec::b3); }
    Ref<nm::field::StorySaveTextRec::b4_t> b4() const { return at<nm::field::StorySaveTextRec::b4_t>(nm::field::StorySaveTextRec::b4); }
    Ref<nm::field::StorySaveTextRec::b5_t> b5() const { return at<nm::field::StorySaveTextRec::b5_t>(nm::field::StorySaveTextRec::b5); }
    Ref<nm::field::StorySaveTextRec::b6_t> b6() const { return at<nm::field::StorySaveTextRec::b6_t>(nm::field::StorySaveTextRec::b6); }
    Ref<nm::field::StorySaveTextRec::b7_t> b7() const { return at<nm::field::StorySaveTextRec::b7_t>(nm::field::StorySaveTextRec::b7); }
    Ref<nm::field::StorySaveTextRec::word_12_t> word_12() const { return at<nm::field::StorySaveTextRec::word_12_t>(nm::field::StorySaveTextRec::word_12); }
    Ref<nm::field::StorySaveTextRec::word_12_s_t> word_12_s() const { return at<nm::field::StorySaveTextRec::word_12_s_t>(nm::field::StorySaveTextRec::word_12_s); }
};

// OSIoMesgView -- Partial view of a libultra I/O message (header, device type, DRAM address, size); only hdr_pri, hdr_ret_queue, dev_type, dram_addr, size are named.
struct OSIoMesgView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSIoMesgView from(u32 addr) { return OSIoMesgView(addr); }
    static inline OSIoMesgView from(P<void> p) { return OSIoMesgView(p.a); }
    template <class T> static inline OSIoMesgView from(P<T> p) { return OSIoMesgView(p.a); }
    Ref<nm::field::OSIoMesg::hdr_pri_t> hdr_pri() const { return at<nm::field::OSIoMesg::hdr_pri_t>(nm::field::OSIoMesg::hdr_pri); }
    Ref<nm::field::OSIoMesg::hdr_ret_queue_t> hdr_ret_queue() const { return at<nm::field::OSIoMesg::hdr_ret_queue_t>(nm::field::OSIoMesg::hdr_ret_queue); }
    Ref<nm::field::OSIoMesg::dev_type_t> dev_type() const { return at<nm::field::OSIoMesg::dev_type_t>(nm::field::OSIoMesg::dev_type); }
    Ref<nm::field::OSIoMesg::dram_addr_t> dram_addr() const { return at<nm::field::OSIoMesg::dram_addr_t>(nm::field::OSIoMesg::dram_addr); }
    Ref<nm::field::OSIoMesg::size_t> size() const { return at<nm::field::OSIoMesg::size_t>(nm::field::OSIoMesg::size); }
};

// FlashHeaderView -- Flash save header (generation, magic, checksums, flags).
struct FlashHeaderView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr FlashHeaderView from(u32 addr) { return FlashHeaderView(addr); }
    static inline FlashHeaderView from(P<void> p) { return FlashHeaderView(p.a); }
    template <class T> static inline FlashHeaderView from(P<T> p) { return FlashHeaderView(p.a); }
    Ref<nm::field::FlashHeader::gen_t> gen() const { return at<nm::field::FlashHeader::gen_t>(nm::field::FlashHeader::gen); }
    Ref<nm::field::FlashHeader::magic_t> magic() const { return at<nm::field::FlashHeader::magic_t>(nm::field::FlashHeader::magic); }
    Ref<nm::field::FlashHeader::crc_a_t> crc_a() const { return at<nm::field::FlashHeader::crc_a_t>(nm::field::FlashHeader::crc_a); }
    Ref<nm::field::FlashHeader::crc_b_t> crc_b() const { return at<nm::field::FlashHeader::crc_b_t>(nm::field::FlashHeader::crc_b); }
    Ref<nm::field::FlashHeader::flags_t> flags() const { return at<nm::field::FlashHeader::flags_t>(nm::field::FlashHeader::flags); }
    Ref<nm::field::FlashHeader::crc_b_s_t> crc_b_s() const { return at<nm::field::FlashHeader::crc_b_s_t>(nm::field::FlashHeader::crc_b_s); }
    Ref<nm::field::FlashHeader::byte_8_t> byte_8() const { return at<nm::field::FlashHeader::byte_8_t>(nm::field::FlashHeader::byte_8); }
    Ref<nm::field::FlashHeader::byte_18_t> byte_18() const { return at<nm::field::FlashHeader::byte_18_t>(nm::field::FlashHeader::byte_18); }
};

// PartPicTripleView -- Three part picture values with signed overlays.
struct PartPicTripleView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartPicTripleView from(u32 addr) { return PartPicTripleView(addr); }
    static inline PartPicTripleView from(P<void> p) { return PartPicTripleView(p.a); }
    template <class T> static inline PartPicTripleView from(P<T> p) { return PartPicTripleView(p.a); }
    Ref<nm::field::PartPicTriple::p0_t> p0() const { return at<nm::field::PartPicTriple::p0_t>(nm::field::PartPicTriple::p0); }
    Ref<nm::field::PartPicTriple::p1_t> p1() const { return at<nm::field::PartPicTriple::p1_t>(nm::field::PartPicTriple::p1); }
    Ref<nm::field::PartPicTriple::p2_t> p2() const { return at<nm::field::PartPicTriple::p2_t>(nm::field::PartPicTriple::p2); }
    Ref<nm::field::PartPicTriple::p1_s_t> p1_s() const { return at<nm::field::PartPicTriple::p1_s_t>(nm::field::PartPicTriple::p1_s); }
    Ref<nm::field::PartPicTriple::p2_s_t> p2_s() const { return at<nm::field::PartPicTriple::p2_s_t>(nm::field::PartPicTriple::p2_s); }
};

// SplineScratchView -- Spline scratch values (two indices, two deltas).
struct SplineScratchView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SplineScratchView from(u32 addr) { return SplineScratchView(addr); }
    static inline SplineScratchView from(P<void> p) { return SplineScratchView(p.a); }
    template <class T> static inline SplineScratchView from(P<T> p) { return SplineScratchView(p.a); }
    Ref<nm::field::SplineScratch::i0_t> i0() const { return at<nm::field::SplineScratch::i0_t>(nm::field::SplineScratch::i0); }
    Ref<nm::field::SplineScratch::i1_t> i1() const { return at<nm::field::SplineScratch::i1_t>(nm::field::SplineScratch::i1); }
    Ref<nm::field::SplineScratch::d0_t> d0() const { return at<nm::field::SplineScratch::d0_t>(nm::field::SplineScratch::d0); }
    Ref<nm::field::SplineScratch::d1_t> d1() const { return at<nm::field::SplineScratch::d1_t>(nm::field::SplineScratch::d1); }
};

// Vec3MixedMidView -- Vector overlay with x / z typed as values and y as raw bits.
struct Vec3MixedMidView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Vec3MixedMidView from(u32 addr) { return Vec3MixedMidView(addr); }
    static inline Vec3MixedMidView from(P<void> p) { return Vec3MixedMidView(p.a); }
    template <class T> static inline Vec3MixedMidView from(P<T> p) { return Vec3MixedMidView(p.a); }
    nm::HybridNativeCell<nm::field::Vec3MixedMid::x_t> x() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3MixedMid::x);
        return {nm::state::native_f32_ptr(ga), ga};
    }
    nm::HybridNativeBitCastCell<nm::field::Vec3MixedMid::y_bits_t, f32> y_bits() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3MixedMid::y_bits);
        return {nm::state::native_f32_ptr(ga), ga};
    }
    nm::HybridNativeCell<nm::field::Vec3MixedMid::z_t> z() const {
        const u32 ga = a + static_cast<u32>(nm::field::Vec3MixedMid::z);
        return {nm::state::native_f32_ptr(ga), ga};
    }
};

// OSScClientView -- Scheduler client list node (next, message queue).
struct OSScClientView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSScClientView from(u32 addr) { return OSScClientView(addr); }
    static inline OSScClientView from(P<void> p) { return OSScClientView(p.a); }
    template <class T> static inline OSScClientView from(P<T> p) { return OSScClientView(p.a); }
    Ref<nm::field::OSScClient::next_t> next() const { return at<nm::field::OSScClient::next_t>(nm::field::OSScClient::next); }
    Ref<nm::field::OSScClient::msg_q_t> msg_q() const { return at<nm::field::OSScClient::msg_q_t>(nm::field::OSScClient::msg_q); }
    Ref<nm::field::OSScClient::msg_q_u_t> msg_q_u() const { return at<nm::field::OSScClient::msg_q_u_t>(nm::field::OSScClient::msg_q_u); }
};

// TextItemNodeView -- Linked text item (next, text, style, position).
struct TextItemNodeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TextItemNodeView from(u32 addr) { return TextItemNodeView(addr); }
    static inline TextItemNodeView from(P<void> p) { return TextItemNodeView(p.a); }
    template <class T> static inline TextItemNodeView from(P<T> p) { return TextItemNodeView(p.a); }
    Ref<nm::field::TextItemNode::next_t> next() const { return at<nm::field::TextItemNode::next_t>(nm::field::TextItemNode::next); }
    Ref<nm::field::TextItemNode::text_t> text() const { return at<nm::field::TextItemNode::text_t>(nm::field::TextItemNode::text); }
    Ref<nm::field::TextItemNode::style_t> style() const { return at<nm::field::TextItemNode::style_t>(nm::field::TextItemNode::style); }
    Ref<nm::field::TextItemNode::x_t> x() const { return at<nm::field::TextItemNode::x_t>(nm::field::TextItemNode::x); }
    Ref<nm::field::TextItemNode::y_t> y() const { return at<nm::field::TextItemNode::y_t>(nm::field::TextItemNode::y); }
    Ref<nm::field::TextItemNode::word_28_t> word_28() const { return at<nm::field::TextItemNode::word_28_t>(nm::field::TextItemNode::word_28); }
};

// PartGroupRecView -- Part group record (three words).
struct PartGroupRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartGroupRecView from(u32 addr) { return PartGroupRecView(addr); }
    static inline PartGroupRecView from(P<void> p) { return PartGroupRecView(p.a); }
    template <class T> static inline PartGroupRecView from(P<T> p) { return PartGroupRecView(p.a); }
    Ref<nm::field::PartGroupRec::word_0_t> word_0() const { return at<nm::field::PartGroupRec::word_0_t>(nm::field::PartGroupRec::word_0); }
    Ref<nm::field::PartGroupRec::word_4_t> word_4() const { return at<nm::field::PartGroupRec::word_4_t>(nm::field::PartGroupRec::word_4); }
    Ref<nm::field::PartGroupRec::word_8_t> word_8() const { return at<nm::field::PartGroupRec::word_8_t>(nm::field::PartGroupRec::word_8); }
    Ref<nm::field::PartGroupRec::word_8_u_t> word_8_u() const { return at<nm::field::PartGroupRec::word_8_u_t>(nm::field::PartGroupRec::word_8_u); }
};

// TitleTableEntryView -- Title table entry (three 16-bit words).
struct TitleTableEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TitleTableEntryView from(u32 addr) { return TitleTableEntryView(addr); }
    static inline TitleTableEntryView from(P<void> p) { return TitleTableEntryView(p.a); }
    template <class T> static inline TitleTableEntryView from(P<T> p) { return TitleTableEntryView(p.a); }
    Ref<nm::field::TitleTableEntry::w0_t> w0() const { return at<nm::field::TitleTableEntry::w0_t>(nm::field::TitleTableEntry::w0); }
    Ref<nm::field::TitleTableEntry::w2_t> w2() const { return at<nm::field::TitleTableEntry::w2_t>(nm::field::TitleTableEntry::w2); }
    Ref<nm::field::TitleTableEntry::w4_t> w4() const { return at<nm::field::TitleTableEntry::w4_t>(nm::field::TitleTableEntry::w4); }
    Ref<nm::field::TitleTableEntry::w4_s_t> w4_s() const { return at<nm::field::TitleTableEntry::w4_s_t>(nm::field::TitleTableEntry::w4_s); }
};

// ParamRowBonesView -- Three bone values for a parameter row.
struct ParamRowBonesView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ParamRowBonesView from(u32 addr) { return ParamRowBonesView(addr); }
    static inline ParamRowBonesView from(P<void> p) { return ParamRowBonesView(p.a); }
    template <class T> static inline ParamRowBonesView from(P<T> p) { return ParamRowBonesView(p.a); }
    Ref<nm::field::ParamRowBones::b0_t> b0() const { return at<nm::field::ParamRowBones::b0_t>(nm::field::ParamRowBones::b0); }
    Ref<nm::field::ParamRowBones::b1_t> b1() const { return at<nm::field::ParamRowBones::b1_t>(nm::field::ParamRowBones::b1); }
    Ref<nm::field::ParamRowBones::b2_t> b2() const { return at<nm::field::ParamRowBones::b2_t>(nm::field::ParamRowBones::b2); }
};

// EffectSpriteRecView -- Partial view of an effect sprite record; only flags, b_d, b_e are named.
struct EffectSpriteRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr EffectSpriteRecView from(u32 addr) { return EffectSpriteRecView(addr); }
    static inline EffectSpriteRecView from(P<void> p) { return EffectSpriteRecView(p.a); }
    template <class T> static inline EffectSpriteRecView from(P<T> p) { return EffectSpriteRecView(p.a); }
    Ref<nm::field::EffectSpriteRec::flags_t> flags() const { return at<nm::field::EffectSpriteRec::flags_t>(nm::field::EffectSpriteRec::flags); }
    Ref<nm::field::EffectSpriteRec::b_d_t> b_d() const { return at<nm::field::EffectSpriteRec::b_d_t>(nm::field::EffectSpriteRec::b_d); }
    Ref<nm::field::EffectSpriteRec::b_e_t> b_e() const { return at<nm::field::EffectSpriteRec::b_e_t>(nm::field::EffectSpriteRec::b_e); }
};

// OSScTaskView -- Partial view of a scheduler task (next, message queue, message); only next, msg_q, msg, msg_u are named.
struct OSScTaskView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSScTaskView from(u32 addr) { return OSScTaskView(addr); }
    static inline OSScTaskView from(P<void> p) { return OSScTaskView(p.a); }
    template <class T> static inline OSScTaskView from(P<T> p) { return OSScTaskView(p.a); }
    Ref<nm::field::OSScTask::next_t> next() const { return at<nm::field::OSScTask::next_t>(nm::field::OSScTask::next); }
    Ref<nm::field::OSScTask::msg_q_t> msg_q() const { return at<nm::field::OSScTask::msg_q_t>(nm::field::OSScTask::msg_q); }
    Ref<nm::field::OSScTask::msg_t> msg() const { return at<nm::field::OSScTask::msg_t>(nm::field::OSScTask::msg); }
    Ref<nm::field::OSScTask::msg_u_t> msg_u() const { return at<nm::field::OSScTask::msg_u_t>(nm::field::OSScTask::msg_u); }
};

// OSContPadView -- libultra controller pad sample (buttons, stick x / y, error number).
struct OSContPadView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSContPadView from(u32 addr) { return OSContPadView(addr); }
    static inline OSContPadView from(P<void> p) { return OSContPadView(p.a); }
    template <class T> static inline OSContPadView from(P<T> p) { return OSContPadView(p.a); }
    Ref<nm::field::OSContPad::button_t> button() const { return at<nm::field::OSContPad::button_t>(nm::field::OSContPad::button); }
    Ref<nm::field::OSContPad::stick_x_t> stick_x() const { return at<nm::field::OSContPad::stick_x_t>(nm::field::OSContPad::stick_x); }
    Ref<nm::field::OSContPad::stick_y_t> stick_y() const { return at<nm::field::OSContPad::stick_y_t>(nm::field::OSContPad::stick_y); }
    Ref<nm::field::OSContPad::err_no_t> err_no() const { return at<nm::field::OSContPad::err_no_t>(nm::field::OSContPad::err_no); }
};

// OSThreadView -- Partial view of a libultra thread (next, priority, queue); only next, priority, queue are named.
struct OSThreadView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSThreadView from(u32 addr) { return OSThreadView(addr); }
    static inline OSThreadView from(P<void> p) { return OSThreadView(p.a); }
    template <class T> static inline OSThreadView from(P<T> p) { return OSThreadView(p.a); }
    Ref<nm::field::OSThread::next_t> next() const { return at<nm::field::OSThread::next_t>(nm::field::OSThread::next); }
    Ref<nm::field::OSThread::priority_t> priority() const { return at<nm::field::OSThread::priority_t>(nm::field::OSThread::priority); }
    Ref<nm::field::OSThread::queue_t> queue() const { return at<nm::field::OSThread::queue_t>(nm::field::OSThread::queue); }
};

// OSPfsStateView -- Partial view of Controller Pak file state (file size, game code, company code); only file_size, game_code, company_code, word_4_u, byte_a are named.
struct OSPfsStateView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OSPfsStateView from(u32 addr) { return OSPfsStateView(addr); }
    static inline OSPfsStateView from(P<void> p) { return OSPfsStateView(p.a); }
    template <class T> static inline OSPfsStateView from(P<T> p) { return OSPfsStateView(p.a); }
    Ref<nm::field::OSPfsState::file_size_t> file_size() const { return at<nm::field::OSPfsState::file_size_t>(nm::field::OSPfsState::file_size); }
    Ref<nm::field::OSPfsState::game_code_t> game_code() const { return at<nm::field::OSPfsState::game_code_t>(nm::field::OSPfsState::game_code); }
    Ref<nm::field::OSPfsState::company_code_t> company_code() const { return at<nm::field::OSPfsState::company_code_t>(nm::field::OSPfsState::company_code); }
    Ref<nm::field::OSPfsState::word_4_u_t> word_4_u() const { return at<nm::field::OSPfsState::word_4_u_t>(nm::field::OSPfsState::word_4_u); }
    Ref<nm::field::OSPfsState::byte_a_t> byte_a() const { return at<nm::field::OSPfsState::byte_a_t>(nm::field::OSPfsState::byte_a); }
};

// ALVoiceView -- Partial view of a libultra audio voice; only pvoice, unity_pitch are named.
struct ALVoiceView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALVoiceView from(u32 addr) { return ALVoiceView(addr); }
    static inline ALVoiceView from(P<void> p) { return ALVoiceView(p.a); }
    template <class T> static inline ALVoiceView from(P<T> p) { return ALVoiceView(p.a); }
    Ref<nm::field::ALVoice::pvoice_t> pvoice() const { return at<nm::field::ALVoice::pvoice_t>(nm::field::ALVoice::pvoice); }
    Ref<nm::field::ALVoice::unity_pitch_t> unity_pitch() const { return at<nm::field::ALVoice::unity_pitch_t>(nm::field::ALVoice::unity_pitch); }
};

// ALPVoiceView -- Partial view of a libultra physical voice; only offset, offset_u are named.
struct ALPVoiceView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALPVoiceView from(u32 addr) { return ALPVoiceView(addr); }
    static inline ALPVoiceView from(P<void> p) { return ALPVoiceView(p.a); }
    template <class T> static inline ALPVoiceView from(P<T> p) { return ALPVoiceView(p.a); }
    Ref<nm::field::ALPVoice::offset_t> offset() const { return at<nm::field::ALPVoice::offset_t>(nm::field::ALPVoice::offset); }
    Ref<nm::field::ALPVoice::offset_u_t> offset_u() const { return at<nm::field::ALPVoice::offset_u_t>(nm::field::ALPVoice::offset_u); }
};

// ALPlayerView -- libultra audio: player node (next, handler, client data, sample time).
struct ALPlayerView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALPlayerView from(u32 addr) { return ALPlayerView(addr); }
    static inline ALPlayerView from(P<void> p) { return ALPlayerView(p.a); }
    template <class T> static inline ALPlayerView from(P<T> p) { return ALPlayerView(p.a); }
    Ref<nm::field::ALPlayer::next_t> next() const { return at<nm::field::ALPlayer::next_t>(nm::field::ALPlayer::next); }
    Ref<nm::field::ALPlayer::handler_t> handler() const { return at<nm::field::ALPlayer::handler_t>(nm::field::ALPlayer::handler); }
    Ref<nm::field::ALPlayer::client_data_t> client_data() const { return at<nm::field::ALPlayer::client_data_t>(nm::field::ALPlayer::client_data); }
    Ref<nm::field::ALPlayer::client_data_u_t> client_data_u() const { return at<nm::field::ALPlayer::client_data_u_t>(nm::field::ALPlayer::client_data_u); }
    Ref<nm::field::ALPlayer::sample_time_t> sample_time() const { return at<nm::field::ALPlayer::sample_time_t>(nm::field::ALPlayer::sample_time); }
};

// TintRgba8View -- RGBA tint, one byte per channel.
struct TintRgba8View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TintRgba8View from(u32 addr) { return TintRgba8View(addr); }
    static inline TintRgba8View from(P<void> p) { return TintRgba8View(p.a); }
    template <class T> static inline TintRgba8View from(P<T> p) { return TintRgba8View(p.a); }
    Ref<nm::field::TintRgba8::r_t> r() const { return at<nm::field::TintRgba8::r_t>(nm::field::TintRgba8::r); }
    Ref<nm::field::TintRgba8::g_t> g() const { return at<nm::field::TintRgba8::g_t>(nm::field::TintRgba8::g); }
    Ref<nm::field::TintRgba8::b_t> b() const { return at<nm::field::TintRgba8::b_t>(nm::field::TintRgba8::b); }
    Ref<nm::field::TintRgba8::a_t> a_() const { return at<nm::field::TintRgba8::a_t>(nm::field::TintRgba8::a); }
};

// RumbleEntryView -- Four-byte rumble table entry (b0 .. b3).
struct RumbleEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr RumbleEntryView from(u32 addr) { return RumbleEntryView(addr); }
    static inline RumbleEntryView from(P<void> p) { return RumbleEntryView(p.a); }
    template <class T> static inline RumbleEntryView from(P<T> p) { return RumbleEntryView(p.a); }
    Ref<nm::field::RumbleEntry::b0_t> b0() const { return at<nm::field::RumbleEntry::b0_t>(nm::field::RumbleEntry::b0); }
    Ref<nm::field::RumbleEntry::b1_t> b1() const { return at<nm::field::RumbleEntry::b1_t>(nm::field::RumbleEntry::b1); }
    Ref<nm::field::RumbleEntry::b2_t> b2() const { return at<nm::field::RumbleEntry::b2_t>(nm::field::RumbleEntry::b2); }
    Ref<nm::field::RumbleEntry::b3_t> b3() const { return at<nm::field::RumbleEntry::b3_t>(nm::field::RumbleEntry::b3); }
};

// WallSlotTriadView -- Partial view of a wall slot record (three words); only w30, w34, w38 are named.
struct WallSlotTriadView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WallSlotTriadView from(u32 addr) { return WallSlotTriadView(addr); }
    static inline WallSlotTriadView from(P<void> p) { return WallSlotTriadView(p.a); }
    template <class T> static inline WallSlotTriadView from(P<T> p) { return WallSlotTriadView(p.a); }
    Ref<nm::field::WallSlotTriad::w30_t> w30() const { return at<nm::field::WallSlotTriad::w30_t>(nm::field::WallSlotTriad::w30); }
    Ref<nm::field::WallSlotTriad::w34_t> w34() const { return at<nm::field::WallSlotTriad::w34_t>(nm::field::WallSlotTriad::w34); }
    Ref<nm::field::WallSlotTriad::w38_t> w38() const { return at<nm::field::WallSlotTriad::w38_t>(nm::field::WallSlotTriad::w38); }
};

// OptionRowChoiceView -- Option-row choice state (count, current, maximum value).
struct OptionRowChoiceView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OptionRowChoiceView from(u32 addr) { return OptionRowChoiceView(addr); }
    static inline OptionRowChoiceView from(P<void> p) { return OptionRowChoiceView(p.a); }
    template <class T> static inline OptionRowChoiceView from(P<T> p) { return OptionRowChoiceView(p.a); }
    Ref<nm::field::OptionRowChoice::count_t> count() const { return at<nm::field::OptionRowChoice::count_t>(nm::field::OptionRowChoice::count); }
    Ref<nm::field::OptionRowChoice::current_t> current() const { return at<nm::field::OptionRowChoice::current_t>(nm::field::OptionRowChoice::current); }
    Ref<nm::field::OptionRowChoice::word_4_t> word_4() const { return at<nm::field::OptionRowChoice::word_4_t>(nm::field::OptionRowChoice::word_4); }
    Ref<nm::field::OptionRowChoice::max_val_t> max_val() const { return at<nm::field::OptionRowChoice::max_val_t>(nm::field::OptionRowChoice::max_val); }
};

// HandPoseStateView -- Hand pose index with an unsigned overlay.
struct HandPoseStateView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr HandPoseStateView from(u32 addr) { return HandPoseStateView(addr); }
    static inline HandPoseStateView from(P<void> p) { return HandPoseStateView(p.a); }
    template <class T> static inline HandPoseStateView from(P<T> p) { return HandPoseStateView(p.a); }
    Ref<nm::field::HandPoseState::index_t> index() const { return at<nm::field::HandPoseState::index_t>(nm::field::HandPoseState::index); }
    Ref<nm::field::HandPoseState::index_u_t> index_u() const { return at<nm::field::HandPoseState::index_u_t>(nm::field::HandPoseState::index_u); }
};

// CardAudienceRecView -- Partial view of a card / audience record; only flags_e, costume_1e, entrant_20, venue_class, audience, word_2, ... are named.
struct CardAudienceRecView : ViewBase {
    NM_CACHED_VIEW_CTORS(CardAudienceRecView, nm::native_data::PresetRecord, nm::state::preset_record_at(a))
    nm::HybridNativeCell<nm::field::CardAudienceRec::flags_e_t> flags_e() const noexcept {
        return { rec_ ? &rec_->mode : nullptr, a + nm::field::CardAudienceRec::flags_e };
    }
    nm::HybridNativeBitCastCell<nm::field::CardAudienceRec::costume_1e_t, u8> costume_1e() const noexcept {
        return { rec_ ? &rec_->kind : nullptr, a + nm::field::CardAudienceRec::costume_1e };
    }
    nm::HybridNativeBitCastCell<nm::field::CardAudienceRec::entrant_20_t, s16> entrant_20() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::CardAudienceRec::entrant_20 };
    }
    Ref<nm::field::CardAudienceRec::venue_class_t> venue_class() const { return at<nm::field::CardAudienceRec::venue_class_t>(nm::field::CardAudienceRec::venue_class); }
    Ref<nm::field::CardAudienceRec::audience_t> audience() const { return at<nm::field::CardAudienceRec::audience_t>(nm::field::CardAudienceRec::audience); }
    nm::HybridNativeCell<nm::field::CardAudienceRec::word_2_t> word_2() const noexcept {
        return { rec_ ? &rec_->superstars[0] : nullptr, a + nm::field::CardAudienceRec::word_2 };
    }
    nm::HybridNativeCell<nm::field::CardAudienceRec::costume_1e_u_t> costume_1e_u() const noexcept {
        return { rec_ ? &rec_->kind : nullptr, a + nm::field::CardAudienceRec::costume_1e_u };
    }
    nm::HybridNativeBitCastCell<nm::field::CardAudienceRec::flags_e_s_t, u8> flags_e_s() const noexcept {
        return { rec_ ? &rec_->mode : nullptr, a + nm::field::CardAudienceRec::flags_e_s };
    }
};

// ResultRecordView -- Result record (three bytes and a word).
struct ResultRecordView : ViewBase {
    NM_CACHED_VIEW_CTORS(ResultRecordView, nm::native_data::PresetRecord, nm::state::preset_result_at(a))
    nm::HybridNativeCell<nm::field::ResultRecord::b0_t> b0() const noexcept {
        return { rec_ ? &rec_->arena : nullptr, a + nm::field::ResultRecord::b0 };
    }
    nm::HybridNativeCell<nm::field::ResultRecord::b1_t> b1() const noexcept {
        return { rec_ ? &rec_->rules : nullptr, a + nm::field::ResultRecord::b1 };
    }
    nm::HybridNativeBitCastCell<nm::field::ResultRecord::b2_t, u8> b2() const noexcept {
        return { rec_ ? &rec_->kind : nullptr, a + nm::field::ResultRecord::b2 };
    }
    nm::HybridNativeCell<nm::field::ResultRecord::word_4_t> word_4() const noexcept {
        return { rec_ ? &rec_->flags : nullptr, a + nm::field::ResultRecord::word_4 };
    }
};

// MoveSlotRecView -- Partial view of a move slot record; only b1, b2, flags are named.
struct MoveSlotRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveSlotRecView from(u32 addr) { return MoveSlotRecView(addr); }
    static inline MoveSlotRecView from(P<void> p) { return MoveSlotRecView(p.a); }
    template <class T> static inline MoveSlotRecView from(P<T> p) { return MoveSlotRecView(p.a); }
    Ref<nm::field::MoveSlotRec::b1_t> b1() const { return at<nm::field::MoveSlotRec::b1_t>(nm::field::MoveSlotRec::b1); }
    Ref<nm::field::MoveSlotRec::b2_t> b2() const { return at<nm::field::MoveSlotRec::b2_t>(nm::field::MoveSlotRec::b2); }
    Ref<nm::field::MoveSlotRec::flags_t> flags() const { return at<nm::field::MoveSlotRec::flags_t>(nm::field::MoveSlotRec::flags); }
};

// WidgetStyleView -- Partial view of a widget style (points, count); only points, count, word_20 are named.
struct WidgetStyleView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WidgetStyleView from(u32 addr) { return WidgetStyleView(addr); }
    static inline WidgetStyleView from(P<void> p) { return WidgetStyleView(p.a); }
    template <class T> static inline WidgetStyleView from(P<T> p) { return WidgetStyleView(p.a); }
    Ref<nm::field::WidgetStyle::points_t> points() const { return at<nm::field::WidgetStyle::points_t>(nm::field::WidgetStyle::points); }
    Ref<nm::field::WidgetStyle::count_t> count() const { return at<nm::field::WidgetStyle::count_t>(nm::field::WidgetStyle::count); }
    Ref<nm::field::WidgetStyle::word_20_t> word_20() const { return at<nm::field::WidgetStyle::word_20_t>(nm::field::WidgetStyle::word_20); }
};

// RgbaQuadView -- Four packed colours (c0 .. c3).
struct RgbaQuadView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr RgbaQuadView from(u32 addr) { return RgbaQuadView(addr); }
    static inline RgbaQuadView from(P<void> p) { return RgbaQuadView(p.a); }
    template <class T> static inline RgbaQuadView from(P<T> p) { return RgbaQuadView(p.a); }
    Ref<nm::field::RgbaQuad::c0_t> c0() const { return at<nm::field::RgbaQuad::c0_t>(nm::field::RgbaQuad::c0); }
    Ref<nm::field::RgbaQuad::c1_t> c1() const { return at<nm::field::RgbaQuad::c1_t>(nm::field::RgbaQuad::c1); }
    Ref<nm::field::RgbaQuad::c2_t> c2() const { return at<nm::field::RgbaQuad::c2_t>(nm::field::RgbaQuad::c2); }
    Ref<nm::field::RgbaQuad::c3_t> c3() const { return at<nm::field::RgbaQuad::c3_t>(nm::field::RgbaQuad::c3); }
};

// PresetNames3View -- Partial view of the preset-name bytes of the save image; only b2c, b2d, b2e are named.
struct PresetNames3View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PresetNames3View from(u32 addr) { return PresetNames3View(addr); }
    static inline PresetNames3View from(P<void> p) { return PresetNames3View(p.a); }
    template <class T> static inline PresetNames3View from(P<T> p) { return PresetNames3View(p.a); }
    Ref<nm::field::PresetNames3::b2c_t> b2c() const { return at<nm::field::PresetNames3::b2c_t>(nm::field::PresetNames3::b2c); }
    Ref<nm::field::PresetNames3::b2d_t> b2d() const { return at<nm::field::PresetNames3::b2d_t>(nm::field::PresetNames3::b2d); }
    Ref<nm::field::PresetNames3::b2e_t> b2e() const { return at<nm::field::PresetNames3::b2e_t>(nm::field::PresetNames3::b2e); }
};

// SaveOptions3View -- Three packed option bytes of the save image.
struct SaveOptions3View : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SaveOptions3View from(u32 addr) { return SaveOptions3View(addr); }
    static inline SaveOptions3View from(P<void> p) { return SaveOptions3View(p.a); }
    template <class T> static inline SaveOptions3View from(P<T> p) { return SaveOptions3View(p.a); }
    Ref<nm::field::SaveOptions3::b0_t> b0() const { return at<nm::field::SaveOptions3::b0_t>(nm::field::SaveOptions3::b0); }
    Ref<nm::field::SaveOptions3::b1_t> b1() const { return at<nm::field::SaveOptions3::b1_t>(nm::field::SaveOptions3::b1); }
    Ref<nm::field::SaveOptions3::b2_t> b2() const { return at<nm::field::SaveOptions3::b2_t>(nm::field::SaveOptions3::b2); }
};

// SceneCastEntryView -- Scene cast entry (id, flags).
struct SceneCastEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SceneCastEntryView from(u32 addr) { return SceneCastEntryView(addr); }
    static inline SceneCastEntryView from(P<void> p) { return SceneCastEntryView(p.a); }
    template <class T> static inline SceneCastEntryView from(P<T> p) { return SceneCastEntryView(p.a); }
    Ref<nm::field::SceneCastEntry::id_t> id() const { return at<nm::field::SceneCastEntry::id_t>(nm::field::SceneCastEntry::id); }
    Ref<nm::field::SceneCastEntry::flags_t> flags() const { return at<nm::field::SceneCastEntry::flags_t>(nm::field::SceneCastEntry::flags); }
};

// EffectSegmentView -- Partial view of an effect segment; only b12, b13 are named.
struct EffectSegmentView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr EffectSegmentView from(u32 addr) { return EffectSegmentView(addr); }
    static inline EffectSegmentView from(P<void> p) { return EffectSegmentView(p.a); }
    template <class T> static inline EffectSegmentView from(P<T> p) { return EffectSegmentView(p.a); }
    Ref<nm::field::EffectSegment::b12_t> b12() const { return at<nm::field::EffectSegment::b12_t>(nm::field::EffectSegment::b12); }
    Ref<nm::field::EffectSegment::b13_t> b13() const { return at<nm::field::EffectSegment::b13_t>(nm::field::EffectSegment::b13); }
};

// PreviewDetailView -- Partial view of a preview detail record; only b4, b12, b13 are named.
struct PreviewDetailView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PreviewDetailView from(u32 addr) { return PreviewDetailView(addr); }
    static inline PreviewDetailView from(P<void> p) { return PreviewDetailView(p.a); }
    template <class T> static inline PreviewDetailView from(P<T> p) { return PreviewDetailView(p.a); }
    Ref<nm::field::PreviewDetail::b4_t> b4() const { return at<nm::field::PreviewDetail::b4_t>(nm::field::PreviewDetail::b4); }
    Ref<nm::field::PreviewDetail::b12_t> b12() const { return at<nm::field::PreviewDetail::b12_t>(nm::field::PreviewDetail::b12); }
    Ref<nm::field::PreviewDetail::b13_t> b13() const { return at<nm::field::PreviewDetail::b13_t>(nm::field::PreviewDetail::b13); }
};

// SoundCmdView -- Sound driver command (opcode, argument).
struct SoundCmdView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SoundCmdView from(u32 addr) { return SoundCmdView(addr); }
    static inline SoundCmdView from(P<void> p) { return SoundCmdView(p.a); }
    template <class T> static inline SoundCmdView from(P<T> p) { return SoundCmdView(p.a); }
    Ref<nm::field::SoundCmd::opcode_t> opcode() const { return at<nm::field::SoundCmd::opcode_t>(nm::field::SoundCmd::opcode); }
    Ref<nm::field::SoundCmd::opcode_s_t> opcode_s() const { return at<nm::field::SoundCmd::opcode_s_t>(nm::field::SoundCmd::opcode_s); }
    Ref<nm::field::SoundCmd::arg_t> arg() const { return at<nm::field::SoundCmd::arg_t>(nm::field::SoundCmd::arg); }
};

// TimerNodeView -- Partial view of a timer list node (next, delay, period); only next, delay, period are named.
struct TimerNodeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TimerNodeView from(u32 addr) { return TimerNodeView(addr); }
    static inline TimerNodeView from(P<void> p) { return TimerNodeView(p.a); }
    template <class T> static inline TimerNodeView from(P<T> p) { return TimerNodeView(p.a); }
    Ref<nm::field::TimerNode::next_t> next() const { return at<nm::field::TimerNode::next_t>(nm::field::TimerNode::next); }
    Ref<nm::field::TimerNode::delay_t> delay() const { return at<nm::field::TimerNode::delay_t>(nm::field::TimerNode::delay); }
    Ref<nm::field::TimerNode::period_t> period() const { return at<nm::field::TimerNode::period_t>(nm::field::TimerNode::period); }
};

// StoryNodeFlagsView -- Partial view of a story node (flag, retry byte, value code); only flag_c, retry_byte, value_code, word_10 are named.
struct StoryNodeFlagsView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr StoryNodeFlagsView from(u32 addr) { return StoryNodeFlagsView(addr); }
    static inline StoryNodeFlagsView from(P<void> p) { return StoryNodeFlagsView(p.a); }
    template <class T> static inline StoryNodeFlagsView from(P<T> p) { return StoryNodeFlagsView(p.a); }
    Ref<nm::field::StoryNodeFlags::flag_c_t> flag_c() const { return at<nm::field::StoryNodeFlags::flag_c_t>(nm::field::StoryNodeFlags::flag_c); }
    Ref<nm::field::StoryNodeFlags::retry_byte_t> retry_byte() const { return at<nm::field::StoryNodeFlags::retry_byte_t>(nm::field::StoryNodeFlags::retry_byte); }
    Ref<nm::field::StoryNodeFlags::value_code_t> value_code() const { return at<nm::field::StoryNodeFlags::value_code_t>(nm::field::StoryNodeFlags::value_code); }
    Ref<nm::field::StoryNodeFlags::word_10_t> word_10() const { return at<nm::field::StoryNodeFlags::word_10_t>(nm::field::StoryNodeFlags::word_10); }
};

// LpFilterRecView -- Partial view of a low-pass filter record; only w2, w18, w2c, w28 are named.
struct LpFilterRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr LpFilterRecView from(u32 addr) { return LpFilterRecView(addr); }
    static inline LpFilterRecView from(P<void> p) { return LpFilterRecView(p.a); }
    template <class T> static inline LpFilterRecView from(P<T> p) { return LpFilterRecView(p.a); }
    Ref<nm::field::LpFilterRec::w2_t> w2() const { return at<nm::field::LpFilterRec::w2_t>(nm::field::LpFilterRec::w2); }
    Ref<nm::field::LpFilterRec::w18_t> w18() const { return at<nm::field::LpFilterRec::w18_t>(nm::field::LpFilterRec::w18); }
    Ref<nm::field::LpFilterRec::w2c_t> w2c() const { return at<nm::field::LpFilterRec::w2c_t>(nm::field::LpFilterRec::w2c); }
    Ref<nm::field::LpFilterRec::w28_t> w28() const { return at<nm::field::LpFilterRec::w28_t>(nm::field::LpFilterRec::w28); }
};

// SceneNodePosView -- Partial view of a scene node (its x, y, z position); only x, y, z are named.
struct SceneNodePosView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SceneNodePosView from(u32 addr) { return SceneNodePosView(addr); }
    static inline SceneNodePosView from(P<void> p) { return SceneNodePosView(p.a); }
    template <class T> static inline SceneNodePosView from(P<T> p) { return SceneNodePosView(p.a); }
    Ref<nm::field::SceneNodePos::x_t> x() const { return at<nm::field::SceneNodePos::x_t>(nm::field::SceneNodePos::x); }
    Ref<nm::field::SceneNodePos::y_t> y() const { return at<nm::field::SceneNodePos::y_t>(nm::field::SceneNodePos::y); }
    Ref<nm::field::SceneNodePos::z_t> z() const { return at<nm::field::SceneNodePos::z_t>(nm::field::SceneNodePos::z); }
};

// SuperstarMovesTailView -- Partial view of the last move bytes of a superstar's move data; only m0, m1, m2 are named.
struct SuperstarMovesTailView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SuperstarMovesTailView from(u32 addr) { return SuperstarMovesTailView(addr); }
    static inline SuperstarMovesTailView from(P<void> p) { return SuperstarMovesTailView(p.a); }
    template <class T> static inline SuperstarMovesTailView from(P<T> p) { return SuperstarMovesTailView(p.a); }
    Ref<nm::field::SuperstarMovesTail::m0_t> m0() const { return at<nm::field::SuperstarMovesTail::m0_t>(nm::field::SuperstarMovesTail::m0); }
    Ref<nm::field::SuperstarMovesTail::m1_t> m1() const { return at<nm::field::SuperstarMovesTail::m1_t>(nm::field::SuperstarMovesTail::m1); }
    Ref<nm::field::SuperstarMovesTail::m2_t> m2() const { return at<nm::field::SuperstarMovesTail::m2_t>(nm::field::SuperstarMovesTail::m2); }
};

// IntroEntryRecView -- Partial view of an intro entry; only w4, w8 are named.
struct IntroEntryRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroEntryRecView from(u32 addr) { return IntroEntryRecView(addr); }
    static inline IntroEntryRecView from(P<void> p) { return IntroEntryRecView(p.a); }
    template <class T> static inline IntroEntryRecView from(P<T> p) { return IntroEntryRecView(p.a); }
    Ref<nm::field::IntroEntryRec::w4_t> w4() const { return at<nm::field::IntroEntryRec::w4_t>(nm::field::IntroEntryRec::w4); }
    Ref<nm::field::IntroEntryRec::w8_t> w8() const { return at<nm::field::IntroEntryRec::w8_t>(nm::field::IntroEntryRec::w8); }
};

// ScreenRecordView -- Menu screen record header (cursor, rows).
// cursor / cursor_s name the halfword at +0xA, which is MenuScreen::moving; field_4 / field_4_u name the
// halfword at +0x4, which is MenuScreen::cursor. Each accessor binds the native member at its own offset.
struct ScreenRecordView : ViewBase {
    NM_CACHED_VIEW_CTORS(ScreenRecordView, nm::native_data::MenuScreen, nm::state::menu_screen_at(a))
    nm::HybridNativeCell<nm::field::ScreenRecord::cursor_t> cursor() const noexcept {
        return { rec_ ? &rec_->moving : nullptr, a + nm::field::ScreenRecord::cursor };
    }
    nm::HybridNativeCell<nm::field::ScreenRecord::rows_t> rows() const noexcept {
        return { rec_ ? &rec_->rows.addr : nullptr, a + nm::field::ScreenRecord::rows };
    }
    nm::HybridNativeCell<nm::field::ScreenRecord::field_4_t> field_4() const noexcept {
        return { rec_ ? &rec_->cursor : nullptr, a + nm::field::ScreenRecord::field_4 };
    }
    nm::HybridNativeBitCastCell<nm::field::ScreenRecord::field_4_u_t, s16> field_4_u() const noexcept {
        return { rec_ ? &rec_->cursor : nullptr, a + nm::field::ScreenRecord::field_4_u };
    }
    nm::HybridNativeBitCastCell<nm::field::ScreenRecord::cursor_s_t, nm::field::MenuScreen::moving_t> cursor_s() const noexcept {
        return { rec_ ? &rec_->moving : nullptr, a + nm::field::ScreenRecord::cursor_s };
    }
};

// CharPairView -- Partial view of a character-pair record; only c0, c1, c1_s, w1_u16, b13_s, b17_u are named.
struct CharPairView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr CharPairView from(u32 addr) { return CharPairView(addr); }
    static inline CharPairView from(P<void> p) { return CharPairView(p.a); }
    template <class T> static inline CharPairView from(P<T> p) { return CharPairView(p.a); }
    Ref<nm::field::CharPair::c0_t> c0() const { return at<nm::field::CharPair::c0_t>(nm::field::CharPair::c0); }
    Ref<nm::field::CharPair::c1_t> c1() const { return at<nm::field::CharPair::c1_t>(nm::field::CharPair::c1); }
    Ref<nm::field::CharPair::c1_s_t> c1_s() const { return at<nm::field::CharPair::c1_s_t>(nm::field::CharPair::c1_s); }
    Ref<nm::field::CharPair::w1_u16_t> w1_u16() const { return at<nm::field::CharPair::w1_u16_t>(nm::field::CharPair::w1_u16); }
    Ref<nm::field::CharPair::b13_s_t> b13_s() const { return at<nm::field::CharPair::b13_s_t>(nm::field::CharPair::b13_s); }
    Ref<nm::field::CharPair::b17_u_t> b17_u() const { return at<nm::field::CharPair::b17_u_t>(nm::field::CharPair::b17_u); }
};

// HeadToHeadGroupView -- Partial view of a head-to-head standings group (group id, points, losses); only group_id, points, losses are named.
struct HeadToHeadGroupView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr HeadToHeadGroupView from(u32 addr) { return HeadToHeadGroupView(addr); }
    static inline HeadToHeadGroupView from(P<void> p) { return HeadToHeadGroupView(p.a); }
    template <class T> static inline HeadToHeadGroupView from(P<T> p) { return HeadToHeadGroupView(p.a); }
    Ref<nm::field::HeadToHeadGroup::group_id_t> group_id() const { return at<nm::field::HeadToHeadGroup::group_id_t>(nm::field::HeadToHeadGroup::group_id); }
    Ref<nm::field::HeadToHeadGroup::points_t> points() const { return at<nm::field::HeadToHeadGroup::points_t>(nm::field::HeadToHeadGroup::points); }
    Ref<nm::field::HeadToHeadGroup::losses_t> losses() const { return at<nm::field::HeadToHeadGroup::losses_t>(nm::field::HeadToHeadGroup::losses); }
};

// WidgetPaletteCycleView -- Partial view of a widget's palette-cycle state; only w4, w1c are named.
struct WidgetPaletteCycleView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WidgetPaletteCycleView from(u32 addr) { return WidgetPaletteCycleView(addr); }
    static inline WidgetPaletteCycleView from(P<void> p) { return WidgetPaletteCycleView(p.a); }
    template <class T> static inline WidgetPaletteCycleView from(P<T> p) { return WidgetPaletteCycleView(p.a); }
    Ref<nm::field::WidgetPaletteCycle::w4_t> w4() const { return at<nm::field::WidgetPaletteCycle::w4_t>(nm::field::WidgetPaletteCycle::w4); }
    Ref<nm::field::WidgetPaletteCycle::w1c_t> w1c() const { return at<nm::field::WidgetPaletteCycle::w1c_t>(nm::field::WidgetPaletteCycle::w1c); }
};

// MatchRecordInitView -- Partial view of a match record being initialised; only b1, w2 are named.
struct MatchRecordInitView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MatchRecordInitView from(u32 addr) { return MatchRecordInitView(addr); }
    static inline MatchRecordInitView from(P<void> p) { return MatchRecordInitView(p.a); }
    template <class T> static inline MatchRecordInitView from(P<T> p) { return MatchRecordInitView(p.a); }
    Ref<nm::field::MatchRecordInit::b1_t> b1() const { return at<nm::field::MatchRecordInit::b1_t>(nm::field::MatchRecordInit::b1); }
    Ref<nm::field::MatchRecordInit::w2_t> w2() const { return at<nm::field::MatchRecordInit::w2_t>(nm::field::MatchRecordInit::w2); }
};

// StoryMatchRoleView -- Partial view of a story match role; only b8, b9 are named.
struct StoryMatchRoleView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr StoryMatchRoleView from(u32 addr) { return StoryMatchRoleView(addr); }
    static inline StoryMatchRoleView from(P<void> p) { return StoryMatchRoleView(p.a); }
    template <class T> static inline StoryMatchRoleView from(P<T> p) { return StoryMatchRoleView(p.a); }
    Ref<nm::field::StoryMatchRole::b8_t> b8() const { return at<nm::field::StoryMatchRole::b8_t>(nm::field::StoryMatchRole::b8); }
    Ref<nm::field::StoryMatchRole::b9_t> b9() const { return at<nm::field::StoryMatchRole::b9_t>(nm::field::StoryMatchRole::b9); }
};

// AnimEffectSpriteView -- Animation effect sprite (three words).
struct AnimEffectSpriteView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr AnimEffectSpriteView from(u32 addr) { return AnimEffectSpriteView(addr); }
    static inline AnimEffectSpriteView from(P<void> p) { return AnimEffectSpriteView(p.a); }
    template <class T> static inline AnimEffectSpriteView from(P<T> p) { return AnimEffectSpriteView(p.a); }
    Ref<nm::field::AnimEffectSprite::w0_t> w0() const { return at<nm::field::AnimEffectSprite::w0_t>(nm::field::AnimEffectSprite::w0); }
    Ref<nm::field::AnimEffectSprite::w4_t> w4() const { return at<nm::field::AnimEffectSprite::w4_t>(nm::field::AnimEffectSprite::w4); }
    Ref<nm::field::AnimEffectSprite::w8_t> w8() const { return at<nm::field::AnimEffectSprite::w8_t>(nm::field::AnimEffectSprite::w8); }
};

// WaveDataRecView -- Partial view of a wave data record; only w28, w2c are named.
struct WaveDataRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WaveDataRecView from(u32 addr) { return WaveDataRecView(addr); }
    static inline WaveDataRecView from(P<void> p) { return WaveDataRecView(p.a); }
    template <class T> static inline WaveDataRecView from(P<T> p) { return WaveDataRecView(p.a); }
    Ref<nm::field::WaveDataRec::w28_t> w28() const { return at<nm::field::WaveDataRec::w28_t>(nm::field::WaveDataRec::w28); }
    Ref<nm::field::WaveDataRec::w2c_t> w2c() const { return at<nm::field::WaveDataRec::w2c_t>(nm::field::WaveDataRec::w2c); }
};

// LadderQuadView -- Partial view of a ladder quad; only f18, f20 are named.
struct LadderQuadView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr LadderQuadView from(u32 addr) { return LadderQuadView(addr); }
    static inline LadderQuadView from(P<void> p) { return LadderQuadView(p.a); }
    template <class T> static inline LadderQuadView from(P<T> p) { return LadderQuadView(p.a); }
    Ref<nm::field::LadderQuad::f18_t> f18() const { return at<nm::field::LadderQuad::f18_t>(nm::field::LadderQuad::f18); }
    Ref<nm::field::LadderQuad::f20_t> f20() const { return at<nm::field::LadderQuad::f20_t>(nm::field::LadderQuad::f20); }
};

// CrowdRowRecView -- Partial view of a crowd row record; only b2, w14 are named.
struct CrowdRowRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr CrowdRowRecView from(u32 addr) { return CrowdRowRecView(addr); }
    static inline CrowdRowRecView from(P<void> p) { return CrowdRowRecView(p.a); }
    template <class T> static inline CrowdRowRecView from(P<T> p) { return CrowdRowRecView(p.a); }
    Ref<nm::field::CrowdRowRec::b2_t> b2() const { return at<nm::field::CrowdRowRec::b2_t>(nm::field::CrowdRowRec::b2); }
    Ref<nm::field::CrowdRowRec::w14_t> w14() const { return at<nm::field::CrowdRowRec::w14_t>(nm::field::CrowdRowRec::w14); }
};

// GfxInitRecView -- Partial view of the graphics init record; only w2f30, w2f34, w2f38 are named.
struct GfxInitRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr GfxInitRecView from(u32 addr) { return GfxInitRecView(addr); }
    static inline GfxInitRecView from(P<void> p) { return GfxInitRecView(p.a); }
    template <class T> static inline GfxInitRecView from(P<T> p) { return GfxInitRecView(p.a); }
    Ref<nm::field::GfxInitRec::w2f30_t> w2f30() const { return at<nm::field::GfxInitRec::w2f30_t>(nm::field::GfxInitRec::w2f30); }
    Ref<nm::field::GfxInitRec::w2f34_t> w2f34() const { return at<nm::field::GfxInitRec::w2f34_t>(nm::field::GfxInitRec::w2f34); }
    Ref<nm::field::GfxInitRec::w2f38_t> w2f38() const { return at<nm::field::GfxInitRec::w2f38_t>(nm::field::GfxInitRec::w2f38); }
};

// MovePageHeaderView -- Partial view of the move page state (pending slot and move); only pending_slot, pending_move are named.
struct MovePageHeaderView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MovePageHeaderView from(u32 addr) { return MovePageHeaderView(addr); }
    static inline MovePageHeaderView from(P<void> p) { return MovePageHeaderView(p.a); }
    template <class T> static inline MovePageHeaderView from(P<T> p) { return MovePageHeaderView(p.a); }
    Ref<nm::field::MovePageHeader::pending_slot_t> pending_slot() const { return at<nm::field::MovePageHeader::pending_slot_t>(nm::field::MovePageHeader::pending_slot); }
    Ref<nm::field::MovePageHeader::pending_move_t> pending_move() const { return at<nm::field::MovePageHeader::pending_move_t>(nm::field::MovePageHeader::pending_move); }
};

// PfsIdHeaderView -- Partial view of a Controller Pak ID header; only w1c, w1e, word_18 are named.
struct PfsIdHeaderView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PfsIdHeaderView from(u32 addr) { return PfsIdHeaderView(addr); }
    static inline PfsIdHeaderView from(P<void> p) { return PfsIdHeaderView(p.a); }
    template <class T> static inline PfsIdHeaderView from(P<T> p) { return PfsIdHeaderView(p.a); }
    Ref<nm::field::PfsIdHeader::w1c_t> w1c() const { return at<nm::field::PfsIdHeader::w1c_t>(nm::field::PfsIdHeader::w1c); }
    Ref<nm::field::PfsIdHeader::w1e_t> w1e() const { return at<nm::field::PfsIdHeader::w1e_t>(nm::field::PfsIdHeader::w1e); }
    Ref<nm::field::PfsIdHeader::word_18_t> word_18() const { return at<nm::field::PfsIdHeader::word_18_t>(nm::field::PfsIdHeader::word_18); }
};

// SaveImageTailView -- Partial view of the save image tail (including money); only b6b83, money are named.
struct SaveImageTailView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SaveImageTailView from(u32 addr) { return SaveImageTailView(addr); }
    static inline SaveImageTailView from(P<void> p) { return SaveImageTailView(p.a); }
    template <class T> static inline SaveImageTailView from(P<T> p) { return SaveImageTailView(p.a); }
    Ref<nm::field::SaveImageTail::b6b83_t> b6b83() const { return at<nm::field::SaveImageTail::b6b83_t>(nm::field::SaveImageTail::b6b83); }
    Ref<nm::field::SaveImageTail::money_t> money() const { return at<nm::field::SaveImageTail::money_t>(nm::field::SaveImageTail::money); }
};

// TallyResultRecView -- Partial view of a tally result record; only b2, b16 are named.
struct TallyResultRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TallyResultRecView from(u32 addr) { return TallyResultRecView(addr); }
    static inline TallyResultRecView from(P<void> p) { return TallyResultRecView(p.a); }
    template <class T> static inline TallyResultRecView from(P<T> p) { return TallyResultRecView(p.a); }
    Ref<nm::field::TallyResultRec::b2_t> b2() const { return at<nm::field::TallyResultRec::b2_t>(nm::field::TallyResultRec::b2); }
    Ref<nm::field::TallyResultRec::b16_t> b16() const { return at<nm::field::TallyResultRec::b16_t>(nm::field::TallyResultRec::b16); }
};

// VtxView -- Display-list vertex: position, flag, texture coordinates and RGBA.
struct VtxView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr VtxView from(u32 addr) { return VtxView(addr); }
    static inline VtxView from(P<void> p) { return VtxView(p.a); }
    template <class T> static inline VtxView from(P<T> p) { return VtxView(p.a); }
    Ref<nm::field::Vtx::x_t> x() const { return at<nm::field::Vtx::x_t>(nm::field::Vtx::x); }
    Ref<nm::field::Vtx::y_t> y() const { return at<nm::field::Vtx::y_t>(nm::field::Vtx::y); }
    Ref<nm::field::Vtx::z_t> z() const { return at<nm::field::Vtx::z_t>(nm::field::Vtx::z); }
    Ref<nm::field::Vtx::flag_t> flag() const { return at<nm::field::Vtx::flag_t>(nm::field::Vtx::flag); }
    Ref<nm::field::Vtx::s_t> s() const { return at<nm::field::Vtx::s_t>(nm::field::Vtx::s); }
    Ref<nm::field::Vtx::t_t> t() const { return at<nm::field::Vtx::t_t>(nm::field::Vtx::t); }
    Ref<nm::field::Vtx::r_t> r() const { return at<nm::field::Vtx::r_t>(nm::field::Vtx::r); }
    Ref<nm::field::Vtx::g_t> g() const { return at<nm::field::Vtx::g_t>(nm::field::Vtx::g); }
    Ref<nm::field::Vtx::b_t> b() const { return at<nm::field::Vtx::b_t>(nm::field::Vtx::b); }
    Ref<nm::field::Vtx::a_t> a_() const { return at<nm::field::Vtx::a_t>(nm::field::Vtx::a); }
};

// SoundBankView -- Partial view of a sound bank; only sound_array is named.
struct SoundBankView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SoundBankView from(u32 addr) { return SoundBankView(addr); }
    static inline SoundBankView from(P<void> p) { return SoundBankView(p.a); }
    template <class T> static inline SoundBankView from(P<T> p) { return SoundBankView(p.a); }
    Ref<nm::field::SoundBank::sound_array_t> sound_array() const { return at<nm::field::SoundBank::sound_array_t>(nm::field::SoundBank::sound_array); }
};

// DataTableHeaderView -- Partial view of a data table header; only count_byte is named.
struct DataTableHeaderView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr DataTableHeaderView from(u32 addr) { return DataTableHeaderView(addr); }
    static inline DataTableHeaderView from(P<void> p) { return DataTableHeaderView(p.a); }
    template <class T> static inline DataTableHeaderView from(P<T> p) { return DataTableHeaderView(p.a); }
    Ref<nm::field::DataTableHeader::count_byte_t> count_byte() const { return at<nm::field::DataTableHeader::count_byte_t>(nm::field::DataTableHeader::count_byte); }
};

// EntrancePhaseTriadView -- Three entrance phase values.
struct EntrancePhaseTriadView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr EntrancePhaseTriadView from(u32 addr) { return EntrancePhaseTriadView(addr); }
    static inline EntrancePhaseTriadView from(P<void> p) { return EntrancePhaseTriadView(p.a); }
    template <class T> static inline EntrancePhaseTriadView from(P<T> p) { return EntrancePhaseTriadView(p.a); }
    Ref<nm::field::EntrancePhaseTriad::p0_t> p0() const { return at<nm::field::EntrancePhaseTriad::p0_t>(nm::field::EntrancePhaseTriad::p0); }
    Ref<nm::field::EntrancePhaseTriad::p1_t> p1() const { return at<nm::field::EntrancePhaseTriad::p1_t>(nm::field::EntrancePhaseTriad::p1); }
    Ref<nm::field::EntrancePhaseTriad::p2_t> p2() const { return at<nm::field::EntrancePhaseTriad::p2_t>(nm::field::EntrancePhaseTriad::p2); }
};

// GroundPlaceRecView -- Partial view of a ground placement record (x, z); only x, z are named.
struct GroundPlaceRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr GroundPlaceRecView from(u32 addr) { return GroundPlaceRecView(addr); }
    static inline GroundPlaceRecView from(P<void> p) { return GroundPlaceRecView(p.a); }
    template <class T> static inline GroundPlaceRecView from(P<T> p) { return GroundPlaceRecView(p.a); }
    Ref<nm::field::GroundPlaceRec::x_t> x() const { return at<nm::field::GroundPlaceRec::x_t>(nm::field::GroundPlaceRec::x); }
    Ref<nm::field::GroundPlaceRec::z_t> z() const { return at<nm::field::GroundPlaceRec::z_t>(nm::field::GroundPlaceRec::z); }
};

// MoveSubcatRecView -- Partial view of a move sub-category record; only b1, b22 are named.
struct MoveSubcatRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveSubcatRecView from(u32 addr) { return MoveSubcatRecView(addr); }
    static inline MoveSubcatRecView from(P<void> p) { return MoveSubcatRecView(p.a); }
    template <class T> static inline MoveSubcatRecView from(P<T> p) { return MoveSubcatRecView(p.a); }
    Ref<nm::field::MoveSubcatRec::b1_t> b1() const { return at<nm::field::MoveSubcatRec::b1_t>(nm::field::MoveSubcatRec::b1); }
    Ref<nm::field::MoveSubcatRec::b22_t> b22() const { return at<nm::field::MoveSubcatRec::b22_t>(nm::field::MoveSubcatRec::b22); }
};

// ALFilterNodeView -- Partial view of an audio filter node (unsigned handler / set-param overlays); only handler_u, set_param_u are named.
struct ALFilterNodeView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ALFilterNodeView from(u32 addr) { return ALFilterNodeView(addr); }
    static inline ALFilterNodeView from(P<void> p) { return ALFilterNodeView(p.a); }
    template <class T> static inline ALFilterNodeView from(P<T> p) { return ALFilterNodeView(p.a); }
    Ref<nm::field::ALFilterNode::handler_u_t> handler_u() const { return at<nm::field::ALFilterNode::handler_u_t>(nm::field::ALFilterNode::handler_u); }
    Ref<nm::field::ALFilterNode::set_param_u_t> set_param_u() const { return at<nm::field::ALFilterNode::set_param_u_t>(nm::field::ALFilterNode::set_param_u); }
};

// IntroLogoEntryView -- Partial view of an intro logo entry; only b1, w2 are named.
struct IntroLogoEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroLogoEntryView from(u32 addr) { return IntroLogoEntryView(addr); }
    static inline IntroLogoEntryView from(P<void> p) { return IntroLogoEntryView(p.a); }
    template <class T> static inline IntroLogoEntryView from(P<T> p) { return IntroLogoEntryView(p.a); }
    Ref<nm::field::IntroLogoEntry::b1_t> b1() const { return at<nm::field::IntroLogoEntry::b1_t>(nm::field::IntroLogoEntry::b1); }
    Ref<nm::field::IntroLogoEntry::w2_t> w2() const { return at<nm::field::IntroLogoEntry::w2_t>(nm::field::IntroLogoEntry::w2); }
};

// SceneFadeCmdView -- Partial view of a scene fade command; only b1, w2 are named.
struct SceneFadeCmdView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SceneFadeCmdView from(u32 addr) { return SceneFadeCmdView(addr); }
    static inline SceneFadeCmdView from(P<void> p) { return SceneFadeCmdView(p.a); }
    template <class T> static inline SceneFadeCmdView from(P<T> p) { return SceneFadeCmdView(p.a); }
    Ref<nm::field::SceneFadeCmd::b1_t> b1() const { return at<nm::field::SceneFadeCmd::b1_t>(nm::field::SceneFadeCmd::b1); }
    Ref<nm::field::SceneFadeCmd::w2_t> w2() const { return at<nm::field::SceneFadeCmd::w2_t>(nm::field::SceneFadeCmd::w2); }
};

// CaptionPieceView -- Partial view of a caption piece; only w8, wa, wc, w10 are named.
struct CaptionPieceView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr CaptionPieceView from(u32 addr) { return CaptionPieceView(addr); }
    static inline CaptionPieceView from(P<void> p) { return CaptionPieceView(p.a); }
    template <class T> static inline CaptionPieceView from(P<T> p) { return CaptionPieceView(p.a); }
    Ref<nm::field::CaptionPiece::w8_t> w8() const { return at<nm::field::CaptionPiece::w8_t>(nm::field::CaptionPiece::w8); }
    Ref<nm::field::CaptionPiece::wa_t> wa() const { return at<nm::field::CaptionPiece::wa_t>(nm::field::CaptionPiece::wa); }
    Ref<nm::field::CaptionPiece::wc_t> wc() const { return at<nm::field::CaptionPiece::wc_t>(nm::field::CaptionPiece::wc); }
    Ref<nm::field::CaptionPiece::w10_t> w10() const { return at<nm::field::CaptionPiece::w10_t>(nm::field::CaptionPiece::w10); }
};

// SlotResultRecView -- Partial view of a slot result record; only b3, b17 are named.
struct SlotResultRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SlotResultRecView from(u32 addr) { return SlotResultRecView(addr); }
    static inline SlotResultRecView from(P<void> p) { return SlotResultRecView(p.a); }
    template <class T> static inline SlotResultRecView from(P<T> p) { return SlotResultRecView(p.a); }
    Ref<nm::field::SlotResultRec::b3_t> b3() const { return at<nm::field::SlotResultRec::b3_t>(nm::field::SlotResultRec::b3); }
    Ref<nm::field::SlotResultRec::b17_t> b17() const { return at<nm::field::SlotResultRec::b17_t>(nm::field::SlotResultRec::b17); }
};

// ObjectShapeRecView -- Partial view of an object shape record; only b0, b3 are named.
struct ObjectShapeRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ObjectShapeRecView from(u32 addr) { return ObjectShapeRecView(addr); }
    static inline ObjectShapeRecView from(P<void> p) { return ObjectShapeRecView(p.a); }
    template <class T> static inline ObjectShapeRecView from(P<T> p) { return ObjectShapeRecView(p.a); }
    Ref<nm::field::ObjectShapeRec::b0_t> b0() const { return at<nm::field::ObjectShapeRec::b0_t>(nm::field::ObjectShapeRec::b0); }
    Ref<nm::field::ObjectShapeRec::b3_t> b3() const { return at<nm::field::ObjectShapeRec::b3_t>(nm::field::ObjectShapeRec::b3); }
};

// Screen39SlotView -- Partial view of a slot entry of menu screen 39; only b1, w6, w6_u are named.
struct Screen39SlotView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr Screen39SlotView from(u32 addr) { return Screen39SlotView(addr); }
    static inline Screen39SlotView from(P<void> p) { return Screen39SlotView(p.a); }
    template <class T> static inline Screen39SlotView from(P<T> p) { return Screen39SlotView(p.a); }
    Ref<nm::field::Screen39Slot::b1_t> b1() const { return at<nm::field::Screen39Slot::b1_t>(nm::field::Screen39Slot::b1); }
    Ref<nm::field::Screen39Slot::w6_t> w6() const { return at<nm::field::Screen39Slot::w6_t>(nm::field::Screen39Slot::w6); }
    Ref<nm::field::Screen39Slot::w6_u_t> w6_u() const { return at<nm::field::Screen39Slot::w6_u_t>(nm::field::Screen39Slot::w6_u); }
};

// ParamGroupRecView -- Partial view of a parameter group record; only w4, w6 are named.
struct ParamGroupRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ParamGroupRecView from(u32 addr) { return ParamGroupRecView(addr); }
    static inline ParamGroupRecView from(P<void> p) { return ParamGroupRecView(p.a); }
    template <class T> static inline ParamGroupRecView from(P<T> p) { return ParamGroupRecView(p.a); }
    Ref<nm::field::ParamGroupRec::w4_t> w4() const { return at<nm::field::ParamGroupRec::w4_t>(nm::field::ParamGroupRec::w4); }
    Ref<nm::field::ParamGroupRec::w6_t> w6() const { return at<nm::field::ParamGroupRec::w6_t>(nm::field::ParamGroupRec::w6); }
};

// IntroMenRecView -- Partial view of an intro men record; only w10, w12 are named.
struct IntroMenRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroMenRecView from(u32 addr) { return IntroMenRecView(addr); }
    static inline IntroMenRecView from(P<void> p) { return IntroMenRecView(p.a); }
    template <class T> static inline IntroMenRecView from(P<T> p) { return IntroMenRecView(p.a); }
    Ref<nm::field::IntroMenRec::w10_t> w10() const { return at<nm::field::IntroMenRec::w10_t>(nm::field::IntroMenRec::w10); }
    Ref<nm::field::IntroMenRec::w12_t> w12() const { return at<nm::field::IntroMenRec::w12_t>(nm::field::IntroMenRec::w12); }
};

// BeltModelRecView -- Partial view of a belt model record; only tex_ptr is named.
struct BeltModelRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BeltModelRecView from(u32 addr) { return BeltModelRecView(addr); }
    static inline BeltModelRecView from(P<void> p) { return BeltModelRecView(p.a); }
    template <class T> static inline BeltModelRecView from(P<T> p) { return BeltModelRecView(p.a); }
    Ref<nm::field::BeltModelRec::tex_ptr_t> tex_ptr() const { return at<nm::field::BeltModelRec::tex_ptr_t>(nm::field::BeltModelRec::tex_ptr); }
};

// HudPicInfoView -- Partial view of a HUD picture info record; only data_ptr is named.
struct HudPicInfoView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr HudPicInfoView from(u32 addr) { return HudPicInfoView(addr); }
    static inline HudPicInfoView from(P<void> p) { return HudPicInfoView(p.a); }
    template <class T> static inline HudPicInfoView from(P<T> p) { return HudPicInfoView(p.a); }
    Ref<nm::field::HudPicInfo::data_ptr_t> data_ptr() const { return at<nm::field::HudPicInfo::data_ptr_t>(nm::field::HudPicInfo::data_ptr); }
};

// PairWordView -- Word pair with an unsigned overlay of the second word.
struct PairWordView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PairWordView from(u32 addr) { return PairWordView(addr); }
    static inline PairWordView from(P<void> p) { return PairWordView(p.a); }
    template <class T> static inline PairWordView from(P<T> p) { return PairWordView(p.a); }
    Ref<nm::field::PairWord::first_t> first() const { return at<nm::field::PairWord::first_t>(nm::field::PairWord::first); }
    Ref<nm::field::PairWord::second_t> second() const { return at<nm::field::PairWord::second_t>(nm::field::PairWord::second); }
    Ref<nm::field::PairWord::second_u_t> second_u() const { return at<nm::field::PairWord::second_u_t>(nm::field::PairWord::second_u); }
};

// AiPlanEntryView -- Partial view of an AI plan entry; only w2, w2_u, w4, b5 are named.
struct AiPlanEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr AiPlanEntryView from(u32 addr) { return AiPlanEntryView(addr); }
    static inline AiPlanEntryView from(P<void> p) { return AiPlanEntryView(p.a); }
    template <class T> static inline AiPlanEntryView from(P<T> p) { return AiPlanEntryView(p.a); }
    Ref<nm::field::AiPlanEntry::w2_t> w2() const { return at<nm::field::AiPlanEntry::w2_t>(nm::field::AiPlanEntry::w2); }
    Ref<nm::field::AiPlanEntry::w2_u_t> w2_u() const { return at<nm::field::AiPlanEntry::w2_u_t>(nm::field::AiPlanEntry::w2_u); }
    Ref<nm::field::AiPlanEntry::w4_t> w4() const { return at<nm::field::AiPlanEntry::w4_t>(nm::field::AiPlanEntry::w4); }
    Ref<nm::field::AiPlanEntry::b5_t> b5() const { return at<nm::field::AiPlanEntry::b5_t>(nm::field::AiPlanEntry::b5); }
};

// MoveListRecView -- Partial view of the move list block (section offsets); only sec0, see4, s1928, s194c, s1b20, s1b68, ... are named.
struct MoveListRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveListRecView from(u32 addr) { return MoveListRecView(addr); }
    static inline MoveListRecView from(P<void> p) { return MoveListRecView(p.a); }
    template <class T> static inline MoveListRecView from(P<T> p) { return MoveListRecView(p.a); }
    Ref<nm::field::MoveListRec::sec0_t> sec0() const { return at<nm::field::MoveListRec::sec0_t>(nm::field::MoveListRec::sec0); }
    Ref<nm::field::MoveListRec::see4_t> see4() const { return at<nm::field::MoveListRec::see4_t>(nm::field::MoveListRec::see4); }
    Ref<nm::field::MoveListRec::s1928_t> s1928() const { return at<nm::field::MoveListRec::s1928_t>(nm::field::MoveListRec::s1928); }
    Ref<nm::field::MoveListRec::s194c_t> s194c() const { return at<nm::field::MoveListRec::s194c_t>(nm::field::MoveListRec::s194c); }
    Ref<nm::field::MoveListRec::s1b20_t> s1b20() const { return at<nm::field::MoveListRec::s1b20_t>(nm::field::MoveListRec::s1b20); }
    Ref<nm::field::MoveListRec::s1b68_t> s1b68() const { return at<nm::field::MoveListRec::s1b68_t>(nm::field::MoveListRec::s1b68); }
    Ref<nm::field::MoveListRec::s1bb0_t> s1bb0() const { return at<nm::field::MoveListRec::s1bb0_t>(nm::field::MoveListRec::s1bb0); }
    Ref<nm::field::MoveListRec::s1bf8_t> s1bf8() const { return at<nm::field::MoveListRec::s1bf8_t>(nm::field::MoveListRec::s1bf8); }
    Ref<nm::field::MoveListRec::s1cd0_t> s1cd0() const { return at<nm::field::MoveListRec::s1cd0_t>(nm::field::MoveListRec::s1cd0); }
    Ref<nm::field::MoveListRec::s2444_t> s2444() const { return at<nm::field::MoveListRec::s2444_t>(nm::field::MoveListRec::s2444); }
    Ref<nm::field::MoveListRec::s2738_t> s2738() const { return at<nm::field::MoveListRec::s2738_t>(nm::field::MoveListRec::s2738); }
};

// ContactListRecView -- Partial view of a contact list record; only dist is named.
struct ContactListRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ContactListRecView from(u32 addr) { return ContactListRecView(addr); }
    static inline ContactListRecView from(P<void> p) { return ContactListRecView(p.a); }
    template <class T> static inline ContactListRecView from(P<T> p) { return ContactListRecView(p.a); }
    Ref<nm::field::ContactListRec::dist_t> dist() const { return at<nm::field::ContactListRec::dist_t>(nm::field::ContactListRec::dist); }
};

// PfsDirEntryView -- Partial view of a Controller Pak directory entry; only b6, b7 are named.
struct PfsDirEntryView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PfsDirEntryView from(u32 addr) { return PfsDirEntryView(addr); }
    static inline PfsDirEntryView from(P<void> p) { return PfsDirEntryView(p.a); }
    template <class T> static inline PfsDirEntryView from(P<T> p) { return PfsDirEntryView(p.a); }
    Ref<nm::field::PfsDirEntry::b6_t> b6() const { return at<nm::field::PfsDirEntry::b6_t>(nm::field::PfsDirEntry::b6); }
    Ref<nm::field::PfsDirEntry::b7_t> b7() const { return at<nm::field::PfsDirEntry::b7_t>(nm::field::PfsDirEntry::b7); }
};

// TitleSaveBytesView -- Partial view of a title's save bytes; only b4, b5 are named.
struct TitleSaveBytesView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr TitleSaveBytesView from(u32 addr) { return TitleSaveBytesView(addr); }
    static inline TitleSaveBytesView from(P<void> p) { return TitleSaveBytesView(p.a); }
    template <class T> static inline TitleSaveBytesView from(P<T> p) { return TitleSaveBytesView(p.a); }
    Ref<nm::field::TitleSaveBytes::b4_t> b4() const { return at<nm::field::TitleSaveBytes::b4_t>(nm::field::TitleSaveBytes::b4); }
    Ref<nm::field::TitleSaveBytes::b5_t> b5() const { return at<nm::field::TitleSaveBytes::b5_t>(nm::field::TitleSaveBytes::b5); }
};

// EffectParticleRecView -- Partial view of an effect particle record (anchored at +0x166 rate); only w0, we are named.
struct EffectParticleRecView : ViewBase {
    NM_CACHED_VIEW_CTORS(EffectParticleRecView, nm::native_data::EffectParticle, (a >= 0x166u) ? nm::state::effect_particle_at(a - 0x166u) : nullptr)
    nm::HybridNativeBitCastCell<nm::field::EffectParticleRec::w0_t, u16> w0() const noexcept {
        return { rec_ ? &rec_->rate : nullptr, a + nm::field::EffectParticleRec::w0 };
    }
    nm::HybridNativeBitCastCell<nm::field::EffectParticleRec::we_t, f32> we() const noexcept {
        return { rec_ ? &rec_->fade_level : nullptr, a + nm::field::EffectParticleRec::we };
    }
};

// PartChoiceApplyRecView -- Partial view of a part-choice apply record; only b1, b2 are named.
struct PartChoiceApplyRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartChoiceApplyRecView from(u32 addr) { return PartChoiceApplyRecView(addr); }
    static inline PartChoiceApplyRecView from(P<void> p) { return PartChoiceApplyRecView(p.a); }
    template <class T> static inline PartChoiceApplyRecView from(P<T> p) { return PartChoiceApplyRecView(p.a); }
    Ref<nm::field::PartChoiceApplyRec::b1_t> b1() const { return at<nm::field::PartChoiceApplyRec::b1_t>(nm::field::PartChoiceApplyRec::b1); }
    Ref<nm::field::PartChoiceApplyRec::b2_t> b2() const { return at<nm::field::PartChoiceApplyRec::b2_t>(nm::field::PartChoiceApplyRec::b2); }
};

// StableRenameRecView -- Partial view of a stable rename record; only we, w18 are named.
struct StableRenameRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr StableRenameRecView from(u32 addr) { return StableRenameRecView(addr); }
    static inline StableRenameRecView from(P<void> p) { return StableRenameRecView(p.a); }
    template <class T> static inline StableRenameRecView from(P<T> p) { return StableRenameRecView(p.a); }
    Ref<nm::field::StableRenameRec::we_t> we() const { return at<nm::field::StableRenameRec::we_t>(nm::field::StableRenameRec::we); }
    Ref<nm::field::StableRenameRec::w18_t> w18() const { return at<nm::field::StableRenameRec::w18_t>(nm::field::StableRenameRec::w18); }
};

// MoveSlotCursorView -- Partial view of a move slot cursor; only b9, ba are named.
struct MoveSlotCursorView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MoveSlotCursorView from(u32 addr) { return MoveSlotCursorView(addr); }
    static inline MoveSlotCursorView from(P<void> p) { return MoveSlotCursorView(p.a); }
    template <class T> static inline MoveSlotCursorView from(P<T> p) { return MoveSlotCursorView(p.a); }
    Ref<nm::field::MoveSlotCursor::b9_t> b9() const { return at<nm::field::MoveSlotCursor::b9_t>(nm::field::MoveSlotCursor::b9); }
    Ref<nm::field::MoveSlotCursor::ba_t> ba() const { return at<nm::field::MoveSlotCursor::ba_t>(nm::field::MoveSlotCursor::ba); }
};

// LevelMetricRecView -- Partial view of a level metric record; only f50, w54, f58, f60, f6c, w4 are named.
struct LevelMetricRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr LevelMetricRecView from(u32 addr) { return LevelMetricRecView(addr); }
    static inline LevelMetricRecView from(P<void> p) { return LevelMetricRecView(p.a); }
    template <class T> static inline LevelMetricRecView from(P<T> p) { return LevelMetricRecView(p.a); }
    Ref<nm::field::LevelMetricRec::f50_t> f50() const { return at<nm::field::LevelMetricRec::f50_t>(nm::field::LevelMetricRec::f50); }
    Ref<nm::field::LevelMetricRec::w54_t> w54() const { return at<nm::field::LevelMetricRec::w54_t>(nm::field::LevelMetricRec::w54); }
    Ref<nm::field::LevelMetricRec::f58_t> f58() const { return at<nm::field::LevelMetricRec::f58_t>(nm::field::LevelMetricRec::f58); }
    Ref<nm::field::LevelMetricRec::f60_t> f60() const { return at<nm::field::LevelMetricRec::f60_t>(nm::field::LevelMetricRec::f60); }
    Ref<nm::field::LevelMetricRec::f6c_t> f6c() const { return at<nm::field::LevelMetricRec::f6c_t>(nm::field::LevelMetricRec::f6c); }
    Ref<nm::field::LevelMetricRec::w4_t> w4() const { return at<nm::field::LevelMetricRec::w4_t>(nm::field::LevelMetricRec::w4); }
};

// PartEntryByteView -- Partial view of a part entry; only b4, b4_u, byte_64 are named.
struct PartEntryByteView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PartEntryByteView from(u32 addr) { return PartEntryByteView(addr); }
    static inline PartEntryByteView from(P<void> p) { return PartEntryByteView(p.a); }
    template <class T> static inline PartEntryByteView from(P<T> p) { return PartEntryByteView(p.a); }
    Ref<nm::field::PartEntryByte::b4_t> b4() const { return at<nm::field::PartEntryByte::b4_t>(nm::field::PartEntryByte::b4); }
    Ref<nm::field::PartEntryByte::b4_u_t> b4_u() const { return at<nm::field::PartEntryByte::b4_u_t>(nm::field::PartEntryByte::b4_u); }
    Ref<nm::field::PartEntryByte::byte_64_t> byte_64() const { return at<nm::field::PartEntryByte::byte_64_t>(nm::field::PartEntryByte::byte_64); }
};

// SceneTextRecView -- Partial view of a scene text record; only w2 is named.
struct SceneTextRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SceneTextRecView from(u32 addr) { return SceneTextRecView(addr); }
    static inline SceneTextRecView from(P<void> p) { return SceneTextRecView(p.a); }
    template <class T> static inline SceneTextRecView from(P<T> p) { return SceneTextRecView(p.a); }
    Ref<nm::field::SceneTextRec::w2_t> w2() const { return at<nm::field::SceneTextRec::w2_t>(nm::field::SceneTextRec::w2); }
};

// GrappleOffsetRecView -- Partial view of a grapple offset record; only w10 is named.
struct GrappleOffsetRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr GrappleOffsetRecView from(u32 addr) { return GrappleOffsetRecView(addr); }
    static inline GrappleOffsetRecView from(P<void> p) { return GrappleOffsetRecView(p.a); }
    template <class T> static inline GrappleOffsetRecView from(P<T> p) { return GrappleOffsetRecView(p.a); }
    Ref<nm::field::GrappleOffsetRec::w10_t> w10() const { return at<nm::field::GrappleOffsetRec::w10_t>(nm::field::GrappleOffsetRec::w10); }
};

// IntroPicDimView -- Partial view of an intro picture's dimensions; only wa is named.
struct IntroPicDimView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr IntroPicDimView from(u32 addr) { return IntroPicDimView(addr); }
    static inline IntroPicDimView from(P<void> p) { return IntroPicDimView(p.a); }
    template <class T> static inline IntroPicDimView from(P<T> p) { return IntroPicDimView(p.a); }
    Ref<nm::field::IntroPicDim::wa_t> wa() const { return at<nm::field::IntroPicDim::wa_t>(nm::field::IntroPicDim::wa); }
};

// GbPakHeaderView -- Partial view of the Game Boy pak header; only b1f, byte_20, byte_30 are named.
struct GbPakHeaderView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr GbPakHeaderView from(u32 addr) { return GbPakHeaderView(addr); }
    static inline GbPakHeaderView from(P<void> p) { return GbPakHeaderView(p.a); }
    template <class T> static inline GbPakHeaderView from(P<T> p) { return GbPakHeaderView(p.a); }
    Ref<nm::field::GbPakHeader::b1f_t> b1f() const { return at<nm::field::GbPakHeader::b1f_t>(nm::field::GbPakHeader::b1f); }
    Ref<nm::field::GbPakHeader::byte_20_t> byte_20() const { return at<nm::field::GbPakHeader::byte_20_t>(nm::field::GbPakHeader::byte_20); }
    Ref<nm::field::GbPakHeader::byte_30_t> byte_30() const { return at<nm::field::GbPakHeader::byte_30_t>(nm::field::GbPakHeader::byte_30); }
};

// PfsCacheHeaderView -- Partial view of a Controller Pak cache header; only b100, b100_s are named.
struct PfsCacheHeaderView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr PfsCacheHeaderView from(u32 addr) { return PfsCacheHeaderView(addr); }
    static inline PfsCacheHeaderView from(P<void> p) { return PfsCacheHeaderView(p.a); }
    template <class T> static inline PfsCacheHeaderView from(P<T> p) { return PfsCacheHeaderView(p.a); }
    Ref<nm::field::PfsCacheHeader::b100_t> b100() const { return at<nm::field::PfsCacheHeader::b100_t>(nm::field::PfsCacheHeader::b100); }
    Ref<nm::field::PfsCacheHeader::b100_s_t> b100_s() const { return at<nm::field::PfsCacheHeader::b100_s_t>(nm::field::PfsCacheHeader::b100_s); }
};

// EffectTimerRecView -- Partial view of an effect timer record (anchored at +0xEC timer); only b2 (+0xEE hidden_flag) is named.
struct EffectTimerRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr EffectTimerRecView from(u32 addr) { return EffectTimerRecView(addr); }
    static inline EffectTimerRecView from(P<void> p) { return EffectTimerRecView(p.a); }
    template <class T> static inline EffectTimerRecView from(P<T> p) { return EffectTimerRecView(p.a); }
    nm::HybridNativeBitCastCell<nm::field::EffectTimerRec::b2_t, u8> b2() const noexcept {
        auto* rec = (a >= 0xECu) ? nm::state::effect_record_at(a - 0xECu) : nullptr;
        return { rec ? &rec->hidden_flag : nullptr, a + nm::field::EffectTimerRec::b2 };
    }
};

// BracketPointRecView -- Partial view of a bracket point record; only w2 is named.
struct BracketPointRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BracketPointRecView from(u32 addr) { return BracketPointRecView(addr); }
    static inline BracketPointRecView from(P<void> p) { return BracketPointRecView(p.a); }
    template <class T> static inline BracketPointRecView from(P<T> p) { return BracketPointRecView(p.a); }
    Ref<nm::field::BracketPointRec::w2_t> w2() const { return at<nm::field::BracketPointRec::w2_t>(nm::field::BracketPointRec::w2); }
};

// OfferedPageRecView -- Partial view of an offered-page record; only w24 is named.
struct OfferedPageRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr OfferedPageRecView from(u32 addr) { return OfferedPageRecView(addr); }
    static inline OfferedPageRecView from(P<void> p) { return OfferedPageRecView(p.a); }
    template <class T> static inline OfferedPageRecView from(P<T> p) { return OfferedPageRecView(p.a); }
    Ref<nm::field::OfferedPageRec::w24_t> w24() const { return at<nm::field::OfferedPageRec::w24_t>(nm::field::OfferedPageRec::w24); }
};

// MatchClockRecView -- Match clock stored as hi / lo 16-bit halves.
struct MatchClockRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr MatchClockRecView from(u32 addr) { return MatchClockRecView(addr); }
    static inline MatchClockRecView from(P<void> p) { return MatchClockRecView(p.a); }
    template <class T> static inline MatchClockRecView from(P<T> p) { return MatchClockRecView(p.a); }
    Ref<nm::field::MatchClockRec::hi_t> hi() const { return at<nm::field::MatchClockRec::hi_t>(nm::field::MatchClockRec::hi); }
    Ref<nm::field::MatchClockRec::lo_t> lo() const { return at<nm::field::MatchClockRec::lo_t>(nm::field::MatchClockRec::lo); }
};

// WallLinkRecView -- Partial view of a wall record (its next link as an unsigned word); only next_u is named.
struct WallLinkRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr WallLinkRecView from(u32 addr) { return WallLinkRecView(addr); }
    static inline WallLinkRecView from(P<void> p) { return WallLinkRecView(p.a); }
    template <class T> static inline WallLinkRecView from(P<T> p) { return WallLinkRecView(p.a); }
    Ref<nm::field::WallLinkRec::next_u_t> next_u() const { return at<nm::field::WallLinkRec::next_u_t>(nm::field::WallLinkRec::next_u); }
};

// ControlHistRecView -- Partial view of a control history record; only w36 is named.
struct ControlHistRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr ControlHistRecView from(u32 addr) { return ControlHistRecView(addr); }
    static inline ControlHistRecView from(P<void> p) { return ControlHistRecView(p.a); }
    template <class T> static inline ControlHistRecView from(P<T> p) { return ControlHistRecView(p.a); }
    nm::HybridNativeCell<nm::field::ControlHistRec::w36_t> w36() const {
        const u32 ga = a + static_cast<u32>(nm::field::ControlHistRec::w36);
        return {nm::state::control_history_u16_ptr(ga), ga};
    }
};

// BitCursorRecView -- Partial view of a bit cursor; only w6 is named.
struct BitCursorRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr BitCursorRecView from(u32 addr) { return BitCursorRecView(addr); }
    static inline BitCursorRecView from(P<void> p) { return BitCursorRecView(p.a); }
    template <class T> static inline BitCursorRecView from(P<T> p) { return BitCursorRecView(p.a); }
    Ref<nm::field::BitCursorRec::w6_t> w6() const { return at<nm::field::BitCursorRec::w6_t>(nm::field::BitCursorRec::w6); }
};

// SoundSongRecView -- Partial view of a sound song record; only w18, w20 are named.
struct SoundSongRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr SoundSongRecView from(u32 addr) { return SoundSongRecView(addr); }
    static inline SoundSongRecView from(P<void> p) { return SoundSongRecView(p.a); }
    template <class T> static inline SoundSongRecView from(P<T> p) { return SoundSongRecView(p.a); }
    Ref<nm::field::SoundSongRec::w18_t> w18() const { return at<nm::field::SoundSongRec::w18_t>(nm::field::SoundSongRec::w18); }
    Ref<nm::field::SoundSongRec::w20_t> w20() const { return at<nm::field::SoundSongRec::w20_t>(nm::field::SoundSongRec::w20); }
};

// FlashValidRecView -- Partial view of a flash validity record; only w10 is named.
struct FlashValidRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr FlashValidRecView from(u32 addr) { return FlashValidRecView(addr); }
    static inline FlashValidRecView from(P<void> p) { return FlashValidRecView(p.a); }
    template <class T> static inline FlashValidRecView from(P<T> p) { return FlashValidRecView(p.a); }
    Ref<nm::field::FlashValidRec::w10_t> w10() const { return at<nm::field::FlashValidRec::w10_t>(nm::field::FlashValidRec::w10); }
};

// StoryChampRecView -- Partial view of a story championship record; only id is named.
struct StoryChampRecView : ViewBase {
    using ViewBase::ViewBase;
    static constexpr StoryChampRecView from(u32 addr) { return StoryChampRecView(addr); }
    static inline StoryChampRecView from(P<void> p) { return StoryChampRecView(p.a); }
    template <class T> static inline StoryChampRecView from(P<T> p) { return StoryChampRecView(p.a); }
    Ref<nm::field::StoryChampRec::id_t> id() const { return at<nm::field::StoryChampRec::id_t>(nm::field::StoryChampRec::id); }
};

#undef NM_CACHED_VIEW_CTORS

// === Convenience constructors ===
// Build the most frequently used views from any address-like value (integer,
// typed pointer or Ref), e.g. nm::view::wrestler(ctx->r4).
template <class T> inline WrestlerView wrestler(T p) { return WrestlerView(p); }
template <class T> inline StepContextView step_ctx(T p) { return StepContextView(p); }
template <class T> inline AiRecordView ai_record(T p) { return AiRecordView(p); }
template <class T> inline MatchInfoView match_info(T p) { return MatchInfoView(p); }
template <class T> inline MatchObjectView match_object(T p) { return MatchObjectView(p); }
template <class T> inline MenuRowView menu_row(T p) { return MenuRowView(p); }
template <class T> inline WidgetView widget(T p) { return WidgetView(p); }
template <class T> inline SceneActorView scene_actor(T p) { return SceneActorView(p); }

}  // namespace view
}  // namespace nm
