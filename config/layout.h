#ifndef DOOM_OS_CONFIG_LAYOUT_H_
#define DOOM_OS_CONFIG_LAYOUT_H_

/*
 * Where the kernel lives.
 *
 * Included by both the linker script and the early boot assembly, so moving the kernel means
 * changing one number here. Preprocessor defines only - this file is consumed by cpp on
 * behalf of ld, by the assembler, and potentially by C++, so it must not contain anything
 * that is syntax in only one of them.
 *
 * DOOM_OS_KERNEL_VMA must stay 1 GiB aligned: the early page tables map the higher half with
 * a single page directory filled from its first entry.
 */

#define DOOM_OS_KERNEL_LMA 0x00100000
#define DOOM_OS_KERNEL_VMA 0xffffffff80000000

/*
 * Permanent physical direct map. Physical address P is reachable at
 * DOOM_OS_DIRECT_MAP_BASE + P. The early boot tables alias its first DOOM_OS_EARLY_MAP_SIZE, so
 * that part is reachable before the MMU switches tables as well. Memory above
 * DOOM_OS_DIRECT_MAP_SIZE is never handed out.
 *
 * Every region below is 512 GiB aligned so whole PML4 slots own it.
 */
#define DOOM_OS_DIRECT_MAP_BASE 0xffff800000000000
#define DOOM_OS_DIRECT_MAP_SIZE 0x400000000000

/*
 * Permanent MMIO window. A device aperture at physical address P is reachable at
 * DOOM_OS_MMIO_MAP_BASE + P, uncached, once a driver has asked for it.
 *
 * A second window rather than a wider direct map, because the two want opposite flags. The direct
 * map deliberately covers described memory only, so that an aperture never gains a writeback
 * cached alias; this is the alias those apertures do get, with the cache disabled.
 *
 * It needs no allocator for the same reason the direct map does not: base + P is injective, so two
 * devices cannot collide and mapping one twice yields the same address. Unlike the direct map,
 * nothing is mapped until asked for, and the levels are allocated then.
 */
#define DOOM_OS_MMIO_MAP_BASE 0xffffc00000000000

/*
 * The highest physical address map_mmio will accept an aperture at. A bound on requests rather
 * than a reservation: the window costs nothing until a page in it is mapped.
 */
#define DOOM_OS_MMIO_MAP_SIZE 0x200000000000

/*
 * Kernel virtual allocations. vmm::alloc hands out ranges from here, each backed by frames taken
 * from the PMM one at a time, so an allocation is contiguous in this window but never needs to be
 * contiguous physically.
 */
#define DOOM_OS_VMALLOC_BASE 0xffffe00000000000
#define DOOM_OS_VMALLOC_SIZE 0x8000000000

/*
 * How much the early page tables cover, from DOOM_OS_KERNEL_VMA and from 0. One page directory
 * of 2 MiB entries, so this caps at 1 GiB. The linker script asserts the kernel image fits.
 */
#define DOOM_OS_EARLY_MAP_SIZE 0x40000000

/*
 * Stack sizes: the BSP's are static, the APs' are allocated at bring-up. Both use these.
 */
#define DOOM_OS_KERNEL_STACK_SIZE 0x4000
#define DOOM_OS_IST_STACK_SIZE    0x4000

#endif /* DOOM_OS_CONFIG_LAYOUT_H_ */
