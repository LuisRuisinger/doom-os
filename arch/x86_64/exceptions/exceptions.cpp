
#include "arch/x86_64/exceptions/exceptions.hpp"

#include "arch/x86_64/cpu/cpu.hpp"
#include "arch/x86_64/cpu/registers.hpp"
#include "arch/x86_64/idt/idt.hpp"
#include "arch/x86_64/tss/tss.hpp"
#include "kernel/core/cast.hpp"
#include "kernel/debug/kpanic.hpp"
#include "kernel/debug/kprint.hpp"

namespace kernel::arch::x86_64::exceptions {

static constexpr const char *EXCEPTION_NAMES[CPU_EXCEPTION_COUNT] = {
    "#DE divide error",
    "#DB debug",
    "NMI interrupt",
    "#BP breakpoint",
    "#OF overflow",
    "#BR bound range exceeded",
    "#UD invalid opcode",
    "#NM device not available",
    "#DF double fault",
    "coprocessor segment overrun",
    "#TS invalid TSS",
    "#NP segment not present",
    "#SS stack-segment fault",
    "#GP general protection fault",
    "#PF page fault",
    "reserved",
    "#MF x87 floating-point exception",
    "#AC alignment check",
    "#MC machine check",
    "#XM SIMD floating-point exception",
    "#VE virtualization exception",
    "#CP control protection exception",

    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",

    "#HV hypervisor injection exception",
    "#VC VMM communication exception",
    "#SX security exception",
    "reserved",
};

const char *exception_name(u8 vector)
{
    return vector < CPU_EXCEPTION_COUNT ? EXCEPTION_NAMES[vector] : "unknown exception";
}

static constexpr bool exception_has_error_code(u8 vector)
{
    switch (vector) {
        case 8:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 17:
        case 21:
        case 29:
        case 30:
            return true;
        default:
            return false;
    }
}

static void validate_exception_frame(const exception_frame &frame, u8 expected)
{
    if (frame.vector != expected)
        KPANIC("[exception] handler/vector mismatch expected={} actual={}", expected, frame.vector);

    if (!exception_has_error_code(expected) && frame.error_code != 0)
        KPANIC(
            "[exception] malformed frame vector={} unexpected error={:#018X}",
            expected,
            frame.error_code);
}

static void capture_ambient_registers(kernel::debug::panic_register_frame &out)
{
#define DOOM_OS_CAPTURE(name__) out.name__ = cpu::read_##name__();

    DOOM_OS_X86_SEGS(DOOM_OS_CAPTURE)
    DOOM_OS_X86_CRS(DOOM_OS_CAPTURE)

#undef DOOM_OS_CAPTURE
}

static kernel::debug::panic_register_frame panic_frame_from(const exception_frame &frame)
{
    kernel::debug::panic_register_frame __panic_frame{};

    capture_ambient_registers(__panic_frame);

    __panic_frame.rax = frame.rax;
    __panic_frame.rbx = frame.rbx;
    __panic_frame.rcx = frame.rcx;
    __panic_frame.rdx = frame.rdx;
    __panic_frame.rsi = frame.rsi;
    __panic_frame.rdi = frame.rdi;
    __panic_frame.rbp = frame.rbp;
    __panic_frame.r8 = frame.r8;
    __panic_frame.r9 = frame.r9;
    __panic_frame.r10 = frame.r10;
    __panic_frame.r11 = frame.r11;
    __panic_frame.r12 = frame.r12;
    __panic_frame.r13 = frame.r13;
    __panic_frame.r14 = frame.r14;
    __panic_frame.r15 = frame.r15;

    __panic_frame.rip = frame.rip;
    __panic_frame.rsp = frame.rsp;
    __panic_frame.rflags = frame.rflags;
    __panic_frame.cs = frame.cs;
    __panic_frame.ss = frame.ss;

    return __panic_frame;
}

struct page_fault_cause {
    bool protection_violation;
    bool write;
    bool user;
    bool reserved_bit;
    bool instruction_fetch;
    bool protection_key;
    bool shadow_stack;
};

static page_fault_cause decode_page_fault(u64 error_code)
{
    const auto bit = [error_code](u64 index) { return (error_code & (u64{1} << index)) != 0; };

    return page_fault_cause{
        .protection_violation = bit(0),
        .write = bit(1),
        .user = bit(2),
        .reserved_bit = bit(3),
        .instruction_fetch = bit(4),
        .protection_key = bit(5),
        .shadow_stack = bit(6),
    };
}

[[noreturn]] void panic_unhandled_exception(const exception_frame &frame)
{
    const auto  vector = frame.vector;
    const auto *name = vector < CPU_EXCEPTION_COUNT ? EXCEPTION_NAMES[vector] : "unknown exception";

    auto dump = panic_frame_from(frame);

    // capture_ambient_registers already read CR2, which is where the #PF address lives.
    if (vector == PAGE_FAULT) {
        KPANIC_WITH_FRAME(
            dump,
            "[exception] {} address={:#018X} error={:#x} cause={}",
            name,
            dump.cr2,
            frame.error_code,
            decode_page_fault(frame.error_code));
    }

    KPANIC_WITH_FRAME(
        dump,
        "[exception] {} vector={} error={:#018X}",
        name,
        vector,
        frame.error_code);
}

struct fault_exception_type {
    static constexpr auto interrupt_stack = kernel::arch::x86_64::tss::interrupt_stack::NONE;
    static constexpr auto gate = idt::gate_type::INTERRUPT;

    template <u8 Vector>
    static void handle(cpu::core this_core [[maybe_unused]], exception_frame &frame)
    {
        static_assert(Vector < CPU_EXCEPTION_COUNT);

        validate_exception_frame(frame, Vector);
        panic_unhandled_exception(frame);
    }
};

struct debug_exception_type : fault_exception_type {};

struct reserved_exception_type : fault_exception_type {};

struct trap_exception_type : fault_exception_type {
    static constexpr auto gate = idt::gate_type::TRAP;
};

template <typename Derived, kernel::arch::x86_64::tss::interrupt_stack Stack>
struct fatal_exception_type {
private:
    fatal_exception_type() = default;

public:
    static constexpr auto interrupt_stack = Stack;
    static constexpr auto gate = idt::gate_type::INTERRUPT;

    template <u8 Vector>
    static void handle(cpu::core this_core, exception_frame &frame)
    {
        static_assert(Vector < CPU_EXCEPTION_COUNT);

        const u64 stack_top = tss::core_component::of(this_core).interrupt_stack_top(Stack);

        validate_exception_frame(frame, Vector);

        auto fatal_dump = panic_frame_from(frame);

        KPANIC_WITH_FRAME(
            fatal_dump,
            "[exception] fatal {}: {} vector={} error={:#018X} "
            "stack=[{:#018X}, {:#018X}) size={}",
            exception_name(frame.vector as(u8)),
            Derived::fatal_reason,
            frame.vector,
            frame.error_code,
            stack_top - tss::IST_STACK_SIZE,
            stack_top,
            tss::IST_STACK_SIZE);
    }
    friend Derived;
};

struct nmi_exception_type
    : fatal_exception_type<nmi_exception_type, kernel::arch::x86_64::tss::interrupt_stack::NMI> {
    static constexpr const char *fatal_reason = "non-maskable interrupt";
};

struct double_fault_exception_type
    : fatal_exception_type<
          double_fault_exception_type, kernel::arch::x86_64::tss::interrupt_stack::DOUBLE_FAULT> {
    static constexpr const char *fatal_reason = "double fault";
};

struct machine_check_exception_type
    : fatal_exception_type<
          machine_check_exception_type, kernel::arch::x86_64::tss::interrupt_stack::MACHINE_CHECK> {
    static constexpr const char *fatal_reason = "machine check";
};

#define DOOM_OS_DEFINE_DEFAULT_HANDLER(name, vector, type)                     \
    extern "C" [[gnu::weak]] void DOOM_OS_EXCEPTION_HANDLER_SYMBOL(            \
        name)(cpu::core this_core, exception_frame & frame, void *);           \
                                                                               \
    extern "C" void DOOM_OS_EXCEPTION_HANDLER_SYMBOL(                          \
        name)(cpu::core this_core, exception_frame & frame, void * /*unused*/) \
    {                                                                          \
        type::handle<vector>(this_core, frame);                                \
    }

DOOM_OS_CPU_EXCEPTIONS(DOOM_OS_DEFINE_DEFAULT_HANDLER)

#undef DOOM_OS_DEFINE_DEFAULT_HANDLER

kernel::init::init_result component::bind_vectors()
{
#define DOOM_OS_BIND_EXCEPTION(name, vector, type)            \
    idt::set_gate(vector, type::gate, type::interrupt_stack); \
    idt::bind(vector, DOOM_OS_EXCEPTION_HANDLER_SYMBOL(name));

    DOOM_OS_CPU_EXCEPTIONS(DOOM_OS_BIND_EXCEPTION)

#undef DOOM_OS_BIND_EXCEPTION

    return kernel::core::Ok();
}

}  // namespace kernel::arch::x86_64::exceptions
