#include "kernel/mm/memblock.hpp"

#include <algorithm>
#include <concepts>

#include "arch/x86_64/mmu/mmu.hpp"
#include "config/layout.h"
#include "kernel/core/cast.hpp"
#include "kernel/core/reflect.hpp"
#include "kernel/core/utils/array.hpp"
#include "kernel/core/utils/bits.hpp"
#include "kernel/debug/kpanic.hpp"

namespace kernel::mm::memblock {

namespace {

using kernel::core::Err;
using kernel::core::Ok;
using kernel::core::uptr;
using kernel::core::usize;
using kernel::core::utils::align_down;
using kernel::core::utils::align_up;
using kernel::core::utils::array;
using kernel::core::utils::is_aligned;
using kernel::core::utils::is_power_of_two;

constexpr usize   RESERVED_REGIONS = 128;
constexpr paddr_t TOP = align_down<paddr_t>(~paddr_t{0}, FRAME_SIZE);
constexpr paddr_t NPOS = ~paddr_t{0};

struct list {
    region *items;
    usize   size;
    usize   capacity;
};

// ingesting the boot map can never outgrow this, so growth is only needed once it is complete
array<region, kernel::boot::MAX_BOOT_MEMORY_REGIONS> m_memory_storage{};
array<region, RESERVED_REGIONS>                      m_reserved_storage{};

list    m_memory = list(m_memory_storage.data(), 0, kernel::boot::MAX_BOOT_MEMORY_REGIONS);
list    m_reserved = list(m_reserved_storage.data(), 0, RESERVED_REGIONS);
paddr_t m_limit = DOOM_OS_EARLY_MAP_SIZE;
bool    m_resizable = false;
bool    m_retired = false;

extern "C" char boot_start[];
extern "C" char kernel_physical_end[];

void check_live()
{
    if (m_retired)
        KPANIC("memblock: used after retire");
}

[[nodiscard]] paddr_t clamp_end(paddr_t base, u64 length)
{
    return length > TOP - base ? TOP : base + length;
}

void shift(list &l, usize from, usize to)
{
    const usize moved = l.size - from;

    if (to > from) {
        for (usize i = moved; i-- > 0;)
            l.items[to + i] = l.items[from + i];
    } else {
        for (usize i = 0; i < moved; ++i)
            l.items[to + i] = l.items[from + i];
    }

    l.size = to + moved;
}

[[nodiscard]] paddr_t find_free(u64 bytes, u64 alignment, paddr_t min, paddr_t max)
{
    for (usize m = m_memory.size; m-- > 0;) {
        const region &memory = m_memory.items[m];
        const paddr_t floor = std::max(memory.base, min);
        paddr_t       high = std::min({memory.end(), m_limit, max});
        usize         r = m_reserved.size;

        while (high > floor) {
            while (r > 0 && m_reserved.items[r - 1].base >= high)
                --r;

            const paddr_t low = r > 0 ? std::max(m_reserved.items[r - 1].end(), floor) : floor;

            if (high > low && high - low >= bytes) {
                const auto base = align_down<paddr_t>(high - bytes, alignment);

                if (base >= low)
                    return base;
            }

            if (r == 0)
                break;

            high = m_reserved.items[r - 1].base;
        }
    }

    return NPOS;
}

[[nodiscard]] Result<void, mm_error> insert(list &l, paddr_t base, paddr_t end);

[[nodiscard]] Result<void, mm_error> grow(list &l)
{
    if (!m_resizable)
        return Err(mm_error::OUT_OF_MEMORY);

    if (&l != &m_reserved && m_reserved.size == m_reserved.capacity)
        KTRY(grow(m_reserved));

    const u64     bytes = align_up<u64>(l.capacity * 2 * sizeof(region), FRAME_SIZE);
    const paddr_t base = find_free(bytes, FRAME_SIZE, 0, NPOS);
    auto         *items = kernel::arch::x86_64::mmu::phy_to_vrt(base) as(region *);

    if (base == NPOS || items == nullptr)
        return Err(mm_error::OUT_OF_MEMORY);

    for (usize i = 0; i < l.size; ++i)
        items[i] = l.items[i];

    l.items = items;
    l.capacity = bytes / sizeof(region);

    return insert(m_reserved, base, base + bytes);
}

[[nodiscard]] Result<void, mm_error> insert(list &l, paddr_t base, paddr_t end)
{
    if (l.size == l.capacity)
        KTRY(grow(l));

    usize first = 0;

    while (first < l.size && l.items[first].end() < base)
        ++first;

    usize last = first;

    while (last < l.size && l.items[last].base <= end)
        ++last;

    if (first == last) {
        shift(l, first, first + 1);
        l.items[first] = {.base = base, .length = end - base};

        return Ok();
    }

    const paddr_t low = std::min(base, l.items[first].base);
    const paddr_t high = std::max(end, l.items[last - 1].end());

    shift(l, last, first + 1);
    l.items[first] = {.base = low, .length = high - low};

    return Ok();
}

[[nodiscard]] Result<void, mm_error> subtract(list &l, paddr_t base, paddr_t end)
{
    if (l.size == l.capacity)
        KTRY(grow(l));

    usize first = 0;

    while (first < l.size && l.items[first].end() <= base)
        ++first;

    usize last = first;

    while (last < l.size && l.items[last].base < end)
        ++last;

    if (first == last)
        return Ok();

    array<region, 2> pieces{};
    usize            count = 0;

    if (l.items[first].base < base)
        pieces[count++] = {.base = l.items[first].base, .length = base - l.items[first].base};

    if (l.items[last - 1].end() > end)
        pieces[count++] = {.base = end, .length = l.items[last - 1].end() - end};

    shift(l, last, first + count);

    for (usize i = 0; i < count; ++i)
        l.items[first + i] = pieces[i];

    return Ok();
}

[[nodiscard]] Result<void, mm_error> describe(const kernel::boot::info &boot, bool usable)
{
    for (const kernel::boot::memory_region &region : boot.memory_map) {
        if ((region.kind == kernel::boot::memory_kind::USABLE) != usable || region.length == 0 ||
            region.base >= TOP)
            continue;

        const paddr_t end = clamp_end(region.base, region.length);

        if (!usable) {
            KTRY(subtract(
                m_memory,
                align_down<paddr_t>(region.base, FRAME_SIZE),
                align_up<paddr_t>(end, FRAME_SIZE)));
            continue;
        }

        const auto first = align_up<paddr_t>(region.base, FRAME_SIZE);
        const auto last = align_down<paddr_t>(end, FRAME_SIZE);

        if (first < last)
            KTRY(insert(m_memory, first, last));
    }

    return Ok();
}

template <typename T>
[[nodiscard]] bool reserve_ranges(const T &value)
{
    if constexpr (std::same_as<T, kernel::boot::address_range>) {
        return reserve(value.base, value.length).is_ok();
    } else if constexpr (requires {
                             value.begin();
                             value.end();
                         }) {
        return std::ranges::all_of(value, [](const auto &entry) { return reserve_ranges(entry); });
    } else if constexpr (reflect::reflectable<T>) {
        return reflect::apply_fields(value, [](const auto &...fields) {
            return (reserve_ranges(fields) && ...);
        });
    } else {
        return true;
    }
}

}  // namespace

Result<paddr_t, mm_error> alloc(u64 bytes, u64 alignment, paddr_t min, paddr_t max)
{
    check_live();

    if (bytes == 0 || bytes > TOP || !is_power_of_two(alignment) || min >= max)
        return Err(mm_error::INVALID_ADDRESS);

    if (m_reserved.size == m_reserved.capacity)
        KTRY(grow(m_reserved));

    const u64     size = align_up<u64>(bytes, FRAME_SIZE);
    const paddr_t base = find_free(size, std::max(alignment, FRAME_SIZE), min, max);

    if (base == NPOS)
        return Err(mm_error::OUT_OF_MEMORY);

    KTRY(insert(m_reserved, base, base + size));

    return Ok(base);
}

void free(paddr_t base, u64 bytes)
{
    check_live();

    const paddr_t end = base + align_up<u64>(bytes, FRAME_SIZE);
    bool          held = false;

    for (usize i = 0; i < m_reserved.size && !held; ++i)
        held = m_reserved.items[i].base <= base && end <= m_reserved.items[i].end();

    if (bytes == 0 || !is_aligned<paddr_t>(base, FRAME_SIZE) || !held)
        KPANIC("memblock: invalid free of {} bytes at {:#018X}", bytes, base);

    if (subtract(m_reserved, base, end).is_err())
        KPANIC("memblock: no room to free {:#018X}", base);
}

Result<void, mm_error> reserve(paddr_t base, u64 length)
{
    check_live();

    if (length == 0 || base >= TOP)
        return Ok();

    return insert(
        m_reserved,
        align_down<paddr_t>(base, FRAME_SIZE),
        align_up<paddr_t>(clamp_end(base, length), FRAME_SIZE));
}

void remove(paddr_t base, u64 bytes)
{
    check_live();

    if (bytes == 0 || base >= TOP)
        return;

    const auto removed = subtract(
        m_memory,
        align_down<paddr_t>(base, FRAME_SIZE),
        align_up<paddr_t>(clamp_end(base, bytes), FRAME_SIZE));

    if (removed.is_err())
        KPANIC("memblock: no room to remove {:#018X}", base);
}

void set_limit(paddr_t limit)
{
    check_live();

    m_limit = limit;
}

paddr_t end()
{
    check_live();

    return m_memory.size == 0 ? 0 : m_memory.items[m_memory.size - 1].end();
}

std::span<const region> memory()
{
    check_live();

    return {m_memory.items, m_memory.size};
}

std::span<const region> reserved()
{
    check_live();

    return {m_reserved.items, m_reserved.size};
}

void retire()
{
    check_live();

    m_retired = true;
}

kernel::init::init_result component::init_lists()
{
    using kernel::init::init_error;

    const kernel::boot::info &boot = kernel::boot::boot_info::current();
    const uptr image = boot_start as(uptr);

    const bool ingested = describe(boot, true).is_ok() && describe(boot, false).is_ok() &&
                          reserve(image, kernel_physical_end as(uptr) - image).is_ok() &&
                          reserve_ranges(boot);

    if (!ingested)
        return Err(init_error::CAPACITY_EXCEEDED);

    if (m_memory.size == 0)
        return Err(init_error::NO_USABLE_MEMORY);

    m_resizable = true;

    return Ok();
}

}  // namespace kernel::mm::memblock
