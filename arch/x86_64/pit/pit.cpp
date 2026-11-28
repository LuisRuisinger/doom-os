#include "arch/x86_64/pit/pit.hpp"

#include "arch/x86_64/serial/io.hpp"
#include "kernel/core/cast.hpp"

namespace kernel::arch::x86_64::pit {

namespace {

using kernel::core::u8;

constexpr u16 CHANNEL_2 = 0x42;
constexpr u16 COMMAND = 0x43;
constexpr u16 CONTROL_B = 0x61;

constexpr u8 GATE_2 = 1 << 0;
constexpr u8 SPEAKER = 1 << 1;
constexpr u8 OUT_2 = 1 << 5;

constexpr u8 CHANNEL_2_LOHI_ONE_SHOT = 0b1011'0000;

}  // namespace

void arm_one_shot(u16 ticks)
{
    outb(CONTROL_B, ((inb(CONTROL_B) & ~SPEAKER) | GATE_2) as(u8));
    outb(COMMAND, CHANNEL_2_LOHI_ONE_SHOT);
    outb(CHANNEL_2, (ticks & 0xFF) as(u8));
    outb(CHANNEL_2, (ticks >> 8) as(u8));
}

bool expired()
{
    return (inb(CONTROL_B) & OUT_2) != 0;
}

}  // namespace kernel::arch::x86_64::pit
