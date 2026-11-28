#ifdef DOOM_OS_VERIFY

#    include "kernel/core/utils/bitmap.hpp"

#    include "kernel/core/verify.hpp"

KPROOF(bitmap_ranges, 4)
{
    using kernel::core::u64;
    using kernel::core::usize;
    namespace verify = kernel::core::verify;
    using map = kernel::core::utils::bitmap<>;

    u64 words[3];  // three words reach every branch
    u64 ones_words[3];
    u64 zeros_words[3];
    for (usize w = 0; w < 3; ++w)
        words[w] = ones_words[w] = zeros_words[w] = verify::any<u64>();

    const auto first = verify::any<usize>();
    const auto count = verify::any<usize>();
    const auto bit = verify::any<usize>();
    KASSUME(first < 192 && count <= 192 - first && bit < 192);

    const map   m{words};
    map         ones{ones_words};
    map         zeros{zeros_words};
    const bool  in = bit >= first && bit - first < count;
    const usize found = m.find_set_in(first, count);
    ones.set(first, count);
    zeros.clear(first, count);

    KPROVE(
        found == map::NPOS || (found >= first && found - first < count && m.test(found)),
        "find_set_in returns a set bit in range");
    KPROVE(!(in && m.test(bit)) || found <= bit, "find_set_in returns the first one");
    KPROVE(
        ones.test(bit) == (in || m.test(bit)) && zeros.test(bit) == (!in && m.test(bit)),
        "set and clear touch exactly the range");
    KPROVE(
        ones.count_set_in(first, count) == count && zeros.count_set_in(first, count) == 0,
        "count_set_in agrees");
}

#endif  // DOOM_OS_VERIFY
