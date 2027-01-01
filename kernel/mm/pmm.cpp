#include "kernel/mm/pmm.hpp"

#include <algorithm>
#include <limits>
#include <span>

#include "arch/x86_64/mmu/mmu.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/core/utils/bitmap.hpp"
#include "kernel/core/utils/bits.hpp"
#include "kernel/debug/kpanic.hpp"
#include "kernel/mm/memblock.hpp"
#include "kernel/sync/ranked_lock.hpp"

namespace kernel::mm::pmm {

namespace {

using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::u16;
using kernel::core::u32;
using kernel::core::utils::align_up;
using kernel::core::utils::bitmap;
using kernel::core::utils::is_aligned;

using frame_map = bitmap<>;
using lock_guard = kernel::sync::guard<component>;

constexpr usize FRAMES_PER_BLOCK = frames_in(page_size::SIZE_2M);
constexpr usize WORDS_PER_BLOCK = FRAMES_PER_BLOCK / frame_map::BITS_PER_STORAGE_TYPE_INSTANCE;
constexpr u32   NIL = ~u32{0};

static_assert(FRAMES_PER_BLOCK <= std::numeric_limits<u16>::max());

struct block {
    u32 next;
    u32 prev;
    u16 free;
};

frame_map m_frames{};
block    *m_blocks = nullptr;
usize     m_frame_count = 0;
usize     m_block_count = 0;
u32       m_whole{NIL};
u32       m_broken{NIL};

// TODO
// finer locking approach for more performance
constinit component::lock m_lock{};

[[nodiscard]] paddr_t address_of(usize frame)
{
    return frame as(paddr_t) << FRAME_SHIFT;
}

[[nodiscard]] u32 *list_of(usize free)
{
    if (free == 0)
        return nullptr;

    if (free == FRAMES_PER_BLOCK)
        return &m_whole;

    return &m_broken;
}

void push(u32 &head, usize index)
{
    m_blocks[index].next = head;
    m_blocks[index].prev = NIL;

    if (head != NIL)
        m_blocks[head].prev = index as(u32);

    head = index as(u32);
}

void unlink(u32 &head, usize index)
{
    const block &b = m_blocks[index];

    if (b.prev == NIL)
        head = b.next;
    else
        m_blocks[b.prev].next = b.next;

    if (b.next != NIL)
        m_blocks[b.next].prev = b.prev;
}

void set_free(usize index, usize free)
{
    u32 *from = list_of(m_blocks[index].free);
    u32 *to = list_of(free);

    if (from != to) {
        if (from != nullptr)
            unlink(*from, index);

        if (to != nullptr)
            push(*to, index);
    }

    m_blocks[index].free = free as(u16);
}

[[nodiscard]] paddr_t take_whole(usize first, usize count)
{
    m_frames.clear(first * FRAMES_PER_BLOCK, count * FRAMES_PER_BLOCK);

    for (usize i = 0; i < count; ++i)
        set_free(first + i, 0);

    return address_of(first * FRAMES_PER_BLOCK);
}

template <usize Blocks>
[[nodiscard]] usize find_whole_run()
{
    if constexpr (Blocks == 1)
        return m_whole;

    for (usize first = 0; first + Blocks <= m_block_count; first += Blocks) {
        usize whole = 0;

        while (whole < Blocks && m_blocks[first + whole].free == FRAMES_PER_BLOCK)
            ++whole;

        if (whole == Blocks)
            return first;
    }

    return NIL;
}

template <page_size S>
[[nodiscard]] Result<paddr_t, mm_error> take()
{
    if constexpr (S == page_size::SIZE_4K) {
        const u32 index = m_broken != NIL ? m_broken : m_whole;

        if (index == NIL)
            return Err(mm_error::OUT_OF_MEMORY);

        const usize frame = m_frames.find_set(index * WORDS_PER_BLOCK, WORDS_PER_BLOCK);

        if (frame == frame_map::NPOS)
            KPANIC("pmm: block {} is listed as free but holds nothing", index);

        m_frames.clear(frame);
        set_free(index, m_blocks[index].free - 1);

        return Ok(address_of(frame));
    } else {
        constexpr usize BLOCKS = frames_in(S) / FRAMES_PER_BLOCK;
        const usize     first = find_whole_run<BLOCKS>();

        if (first == NIL)
            return Err(mm_error::OUT_OF_MEMORY);

        return Ok(take_whole(first, BLOCKS));
    }
}

void mark(const memblock::region &region, bool usable)
{
    const usize first = region.base >> FRAME_SHIFT;

    if (first >= m_frame_count)
        return;

    const usize count = std::min<usize>(region.length >> FRAME_SHIFT, m_frame_count - first);

    if (usable)
        m_frames.set(first, count);
    else
        m_frames.clear(first, count);
}

void populate()
{
    m_frames.reset();

    for (usize index = 0; index < m_block_count; ++index)
        m_blocks[index] = {.next = NIL, .prev = NIL, .free = 0};

    for (const memblock::region &region : memblock::memory())
        mark(region, true);

    for (const memblock::region &region : memblock::reserved())
        mark(region, false);

    for (usize index = 0; index < m_block_count; ++index)
        set_free(index, m_frames.count_set(index * WORDS_PER_BLOCK, WORDS_PER_BLOCK));
}

[[nodiscard]] void *take_early(usize bytes)
{
    const auto base = memblock::alloc(bytes);

    return base.is_ok() ? kernel::arch::x86_64::mmu::phy_to_vrt(base.unwrap_ref()) : nullptr;
}

}  // namespace

Result<paddr_t, mm_error> alloc(permit ctx, page_size size)
{
    lock_guard const guard(ctx, m_lock);

    switch (size) {
        case page_size::SIZE_4K:
            return take<page_size::SIZE_4K>();
        case page_size::SIZE_2M:
            return take<page_size::SIZE_2M>();
        case page_size::SIZE_1G:
            return take<page_size::SIZE_1G>();
    }

    return Err(mm_error::UNSUPPORTED_SIZE);
}

void free(permit ctx, page_size size, paddr_t base)
{
    const usize count = frames_in(size);
    const usize first = base >> FRAME_SHIFT;

    if (!is_aligned<paddr_t>(base, bytes_in(size)) || first >= m_frame_count ||
        count > m_frame_count - first)
        KPANIC("pmm: invalid release of {} frames at {:#018X}", count, base);

    lock_guard const guard(ctx, m_lock);

    if (m_frames.find_set_in(first, count) != frame_map::NPOS)
        KPANIC("pmm: double free of {} frames at {:#018X}", count, base);

    m_frames.set(first, count);

    const usize index = first / FRAMES_PER_BLOCK;

    if (count < FRAMES_PER_BLOCK) {
        set_free(index, m_blocks[index].free + count);
        return;
    }

    for (usize i = 0; i < count / FRAMES_PER_BLOCK; ++i)
        set_free(index + i, FRAMES_PER_BLOCK);
}

kernel::init::init_result component::init_allocator()
{
    using kernel::init::init_error;

    const auto end = align_up<paddr_t>(memblock::end(), bytes_in(page_size::SIZE_2M));

    m_frame_count = end >> FRAME_SHIFT;
    m_block_count = m_frame_count / FRAMES_PER_BLOCK;

    if (m_block_count >= NIL)
        return Err(init_error::CAPACITY_EXCEEDED);

    const usize words = frame_map::words_for(m_frame_count);
    auto       *frames = take_early(words * sizeof(u64)) as(u64 *);
    auto       *blocks = take_early(m_block_count * sizeof(block)) as(block *);

    if (frames == nullptr || blocks == nullptr)
        return Err(init_error::NO_USABLE_MEMORY);

    m_frames = frame_map{
        std::span{frames, words}
    };
    m_blocks = blocks;

    populate();
    memblock::retire();

    if (m_whole == NIL && m_broken == NIL)
        return Err(init_error::NO_USABLE_MEMORY);

    return Ok();
}

}  // namespace kernel::mm::pmm
