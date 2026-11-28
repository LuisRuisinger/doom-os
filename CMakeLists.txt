cmake_minimum_required(VERSION 3.22)

# ==================================================================================================
# DoomOS
#
# cmake --preset default
# cmake --build build
# ==================================================================================================

if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/toolchains/x86_64-elf.cmake
        CACHE FILEPATH "Cross toolchain")
endif()

project(DoomOS
        VERSION 0.1.0
        DESCRIPTION "x86_64 kernel"
        LANGUAGES C CXX ASM)

set(DOOM_OS_ROOT ${CMAKE_CURRENT_SOURCE_DIR} CACHE INTERNAL "DoomOS source root")
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(cmake/DoomOSConfig.cmake)

# ==================================================================================================
# Sources
# ==================================================================================================

# arch/, platform/ and the boot protocol directories are globbed by the selected ids rather than
# wholesale. Those settings have to decide which port, machine wiring and boot protocol are compiled,
# or they decide nothing: a sweep of either tree would take every implementation present and hand
# the linker duplicate entry points.

file(GLOB_RECURSE KERNEL_CXX_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_ROOT}/kernel/*.cpp)

file(GLOB_RECURSE KERNEL_ASM_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_ROOT}/kernel/*.S)

list(FILTER KERNEL_CXX_SOURCES EXCLUDE REGEX "/kernel/boot/[^/]+/")
list(FILTER KERNEL_ASM_SOURCES EXCLUDE REGEX "/kernel/boot/[^/]+/")

file(GLOB_RECURSE KERNEL_ARCH_CXX_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_ROOT}/arch/${DOOM_OS_ARCHITECTURE_ID}/*.cpp)

file(GLOB_RECURSE KERNEL_ARCH_ASM_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_ROOT}/arch/${DOOM_OS_ARCHITECTURE_ID}/*.S)

if(NOT KERNEL_ARCH_CXX_SOURCES AND NOT KERNEL_ARCH_ASM_SOURCES)
    message(FATAL_ERROR
            "No sources under arch/${DOOM_OS_ARCHITECTURE_ID}. "
            "DOOM_OS_ARCHITECTURE names a port that is not in the tree.")
endif()

list(FILTER KERNEL_ARCH_CXX_SOURCES EXCLUDE REGEX "/arch/[^/]+/boot/[^/]+/")
list(FILTER KERNEL_ARCH_ASM_SOURCES EXCLUDE REGEX "/arch/[^/]+/boot/[^/]+/")

set(DOOM_OS_PLATFORM_DIR ${DOOM_OS_ROOT}/platform/${DOOM_OS_PLATFORM_ID})

if(NOT EXISTS "${DOOM_OS_PLATFORM_DIR}")
    message(FATAL_ERROR
            "No platform directory at platform/${DOOM_OS_PLATFORM_ID}. "
            "DOOM_OS_PLATFORM names machine wiring that is not in the tree.")
endif()

file(GLOB_RECURSE KERNEL_PLATFORM_CXX_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_PLATFORM_DIR}/*.cpp)

file(GLOB_RECURSE KERNEL_PLATFORM_ASM_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_PLATFORM_DIR}/*.S)

set(DOOM_OS_BOOT_PROTOCOL_DIR ${DOOM_OS_ROOT}/kernel/boot/${DOOM_OS_BOOT_PROTOCOL_ID})
set(DOOM_OS_BOOT_PROTOCOL_ARCH_DIR
        ${DOOM_OS_ROOT}/arch/${DOOM_OS_ARCHITECTURE_ID}/boot/${DOOM_OS_BOOT_PROTOCOL_ID})

if(NOT EXISTS "${DOOM_OS_BOOT_PROTOCOL_DIR}")
    message(FATAL_ERROR
            "No boot protocol directory at kernel/boot/${DOOM_OS_BOOT_PROTOCOL_ID}. "
            "DOOM_OS_BOOT_PROTOCOL names a boot protocol that is not in the tree.")
endif()

file(GLOB_RECURSE KERNEL_BOOT_PROTOCOL_CXX_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_BOOT_PROTOCOL_DIR}/*.cpp
        ${DOOM_OS_BOOT_PROTOCOL_ARCH_DIR}/*.cpp)

file(GLOB_RECURSE KERNEL_BOOT_PROTOCOL_ASM_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_BOOT_PROTOCOL_DIR}/*.S
        ${DOOM_OS_BOOT_PROTOCOL_ARCH_DIR}/*.S)

list(APPEND KERNEL_CXX_SOURCES
        ${KERNEL_ARCH_CXX_SOURCES}
        ${KERNEL_PLATFORM_CXX_SOURCES}
        ${KERNEL_BOOT_PROTOCOL_CXX_SOURCES})

list(APPEND KERNEL_ASM_SOURCES
        ${KERNEL_ARCH_ASM_SOURCES}
        ${KERNEL_PLATFORM_ASM_SOURCES}
        ${KERNEL_BOOT_PROTOCOL_ASM_SOURCES})

file(GLOB_RECURSE KERNEL_HEADERS CONFIGURE_DEPENDS
        ${DOOM_OS_ROOT}/kernel/*.hpp
        ${DOOM_OS_ROOT}/arch/*.hpp
        ${DOOM_OS_ROOT}/platform/*.hpp
        ${DOOM_OS_ROOT}/include/*.hpp)

file(GLOB_RECURSE LIBOS_SOURCES CONFIGURE_DEPENDS
        ${DOOM_OS_ROOT}/entry/*.cpp
        ${DOOM_OS_ROOT}/entry/*.c
        ${DOOM_OS_ROOT}/posix/*.cpp
        ${DOOM_OS_ROOT}/posix/*.c)

# ==================================================================================================
# Dependencies
# ==================================================================================================

include(FetchContent)
set(BUILD_TESTING OFF)

# Freestanding via __STDC_HOSTED__
FetchContent_Declare(result
        GIT_REPOSITORY https://github.com/LuisRuisinger/result.git
        GIT_TAG 57046555b6db0adcb1c9ec1232919cab79397865)
FetchContent_MakeAvailable(result)

# Freestanding via __STDC_HOSTED__
FetchContent_Declare(reflect
        GIT_REPOSITORY https://github.com/LuisRuisinger/cpp-reflect.git
        GIT_TAG experimental)
FetchContent_MakeAvailable(reflect)

# dlmalloc 2.8.6, included into kernel/mm/kheap.cpp; the hash is the pin.
FetchContent_Declare(dlmalloc
        URL https://gee.cs.oswego.edu/pub/misc/malloc.c
        URL_HASH SHA256=be7be56b40b4b31417e74e77687f9b96127ea6cae534cf236aee40a4c739508d
        DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(dlmalloc)

# =================================================================================================
# External directories
#
# DOOM_OS_DRIVER_DIR and DOOM_OS_APPLICATION_DIR are user-specified directories that are
# outside of the project. These directories build against kernel / posix shim APIs.
# =================================================================================================

function(doom_os_resolve_directory out_var directory)
    if(IS_ABSOLUTE "${directory}")
        set(${out_var} "${directory}" PARENT_SCOPE)
    elseif(EXISTS "${CMAKE_SOURCE_DIR}/${directory}/CMakeLists.txt")
        set(${out_var} "${CMAKE_SOURCE_DIR}/${directory}" PARENT_SCOPE)
    else()
        set(${out_var} "${DOOM_OS_ROOT}/${directory}" PARENT_SCOPE)
    endif()
endfunction()

# =================================================================================================
# Public driver API
# =================================================================================================

include(cmake/DoomOSDrivers.cmake)

add_library(doom_os_driver_api INTERFACE)

target_include_directories(doom_os_driver_api INTERFACE
        ${DOOM_OS_ROOT}/include)

target_link_libraries(doom_os_driver_api INTERFACE doom_os_config lsr::result)

set(DOOM_OS_DRIVER_DIR "" CACHE STRING "External DoomOS driver directory")

if(DOOM_OS_DRIVER_DIR)
    doom_os_resolve_directory(DOOM_OS_DRIVER_PATH "${DOOM_OS_DRIVER_DIR}")

    if(NOT EXISTS "${DOOM_OS_DRIVER_PATH}/CMakeLists.txt")
        message(FATAL_ERROR
                "DOOM_OS_DRIVER_DIR must point at a directory with a CMakeLists.txt "
                "(resolved to ${DOOM_OS_DRIVER_PATH})")
    endif()

    add_subdirectory("${DOOM_OS_DRIVER_PATH}" "${CMAKE_BINARY_DIR}/drivers")
endif()

get_property(DOOM_OS_DRIVER_OBJECTS GLOBAL PROPERTY DOOM_OS_DRIVER_OBJECTS)

# =================================================================================================
# Standard libraries
#
# There are none. Which C or C++ library an image carries is the integrator's decision, exactly as
# the application and its drivers are: libos implements the x86_64 Linux ABI those libraries sit
# on, and the objects handed to doom_os_application() bring whatever they were built against.
#
# The kernel itself links no library but libgcc, whose helpers the compiler emits calls to.
# =================================================================================================

# =================================================================================================
# Application
#
# The application is whatever defines main to overwrite weak linkage.
# cmake --preset default -DDOOM_OS_APPLICATION_DIR=examples/helloworld
# =================================================================================================

include(cmake/DoomOSApplication.cmake)
set(DOOM_OS_APPLICATION_DIR "" CACHE STRING "DoomOS application directory")

if(DOOM_OS_APPLICATION_DIR)
    doom_os_resolve_directory(DOOM_OS_APPLICATION_PATH "${DOOM_OS_APPLICATION_DIR}")

    if(NOT EXISTS "${DOOM_OS_APPLICATION_PATH}/CMakeLists.txt")
        message(FATAL_ERROR
                "DOOM_OS_APPLICATION_DIR must point at a directory with a CMakeLists.txt "
                "(resolved to ${DOOM_OS_APPLICATION_PATH})")
    endif()

    add_subdirectory("${DOOM_OS_APPLICATION_PATH}" "${CMAKE_BINARY_DIR}/application")
endif()

get_property(DOOM_OS_APPLICATION_OBJECTS GLOBAL PROPERTY DOOM_OS_APPLICATION_OBJECTS)
get_property(DOOM_OS_APPLICATION_DEPENDS GLOBAL PROPERTY DOOM_OS_APPLICATION_DEPENDS)
get_property(DOOM_OS_APPLICATION_LIBRARIES GLOBAL PROPERTY DOOM_OS_APPLICATION_LIBRARIES)
get_property(DOOM_OS_APPLICATION_TARGET GLOBAL PROPERTY DOOM_OS_APPLICATION_TARGET)
get_property(DOOM_OS_DRIVER_DEPENDS GLOBAL PROPERTY DOOM_OS_DRIVER_DEPENDS)
# =================================================================================================
# Linker script
#
# Preprocessed via shared addresses in config/layout.h.
# =================================================================================================

set(DOOM_OS_LINKER_SCRIPT_IN ${DOOM_OS_ROOT}/config/linker.ld.in)
set(DOOM_OS_LAYOUT_HEADER ${DOOM_OS_ROOT}/config/layout.h)
set(DOOM_OS_LINKER_SCRIPT ${CMAKE_BINARY_DIR}/linker.ld)

add_custom_command(
        OUTPUT ${DOOM_OS_LINKER_SCRIPT}
        COMMAND ${CMAKE_CXX_COMPILER}
        -E -P -x c
        -I${DOOM_OS_ROOT}
        ${DOOM_OS_LINKER_SCRIPT_IN}
        -o ${DOOM_OS_LINKER_SCRIPT}
        DEPENDS ${DOOM_OS_LINKER_SCRIPT_IN} ${DOOM_OS_LAYOUT_HEADER}
        COMMENT "Preprocessing linker script"
        VERBATIM)

add_custom_target(linker-script DEPENDS ${DOOM_OS_LINKER_SCRIPT})

# =================================================================================================
# libos
#
# Library layer to link application code against. The shape is deliberately small:
#   entry/ owns the app lifecycle,
#   posix/ owns ABI declarations, errno storage, weak POSIX fallbacks, and libc/runtime glue,
#   kernel/*/posix/ owns strong subsystem-specific POSIX adapters.
# =================================================================================================

add_library(doom_os_libos OBJECT ${LIBOS_SOURCES})

target_include_directories(doom_os_libos PRIVATE
        ${DOOM_OS_ROOT}
        ${DOOM_OS_ROOT}/include)
target_link_libraries(doom_os_libos PRIVATE
        doom_os_config
        lsr::result
        lsr::reflect)

doom_os_configure_freestanding_target(doom_os_libos)

if(DOOM_OS_APPLICATION_TARGET)
    target_compile_definitions(doom_os_libos PRIVATE DOOM_OS_HAS_APPLICATION=1)
endif()

add_executable(kernel.elf
        ${KERNEL_CXX_SOURCES}
        ${KERNEL_ASM_SOURCES}
        ${DOOM_OS_DRIVER_OBJECTS}
        ${DOOM_OS_APPLICATION_OBJECTS}
        $<TARGET_OBJECTS:doom_os_libos>)

add_dependencies(kernel.elf linker-script)

# Objects produced by a custom command rather than a CMake target carry no dependency of their own,
# so an application or driver that builds itself out-of-band names what has to run first.
if(DOOM_OS_APPLICATION_DEPENDS OR DOOM_OS_DRIVER_DEPENDS)
    add_dependencies(kernel.elf ${DOOM_OS_APPLICATION_DEPENDS} ${DOOM_OS_DRIVER_DEPENDS})
endif()

target_include_directories(kernel.elf PRIVATE
        ${DOOM_OS_ROOT}
        ${DOOM_OS_ROOT}/include
        ${dlmalloc_SOURCE_DIR})

# Hacky fix, given result and reflex default to the same namespace and their freestanding dependencies violate ODR
target_compile_definitions(kernel.elf PRIVATE REFLECT_NAMESPACE=reflect)

target_link_libraries(kernel.elf PRIVATE doom_os_config lsr::result lsr::reflect)

target_compile_options(kernel.elf PRIVATE
        -ffile-prefix-map=${DOOM_OS_ROOT}/=
        -ffreestanding
        -mno-red-zone

        # currently forcing the kernel to not omit SSE instructions
        -mno-sse
        -mno-sse2
        -mno-mmx
        -mno-80387

        # freestanding force
        -nostdlib
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-stack-protector>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-use-cxa-atexit>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
        $<$<COMPILE_LANGUAGE:CXX>:-mcmodel=kernel>
        $<$<COMPILE_LANGUAGE:CXX>:-Wall>
        $<$<COMPILE_LANGUAGE:CXX>:-Wextra>
        $<$<COMPILE_LANGUAGE:CXX>:-Wpedantic>)

target_link_options(kernel.elf PRIVATE
        -nostdlib
        -mcmodel=kernel
        -T ${DOOM_OS_LINKER_SCRIPT}

        # TODO
        # look into max-page-size
        -Wl,-z,max-page-size=0x1000)

if(DOOM_OS_APPLICATION_LIBRARIES)
    target_link_libraries(kernel.elf PRIVATE ${DOOM_OS_APPLICATION_LIBRARIES})
endif()

target_link_libraries(kernel.elf PRIVATE gcc)

# Relink linker script if changes are applied
set_target_properties(kernel.elf PROPERTIES LINK_DEPENDS ${DOOM_OS_LINKER_SCRIPT})

# Only meaningful with no application linked, where everything in the image is the kernel's.
if(NOT DOOM_OS_APPLICATION_DIR)
    add_custom_command(TARGET kernel.elf POST_BUILD
            COMMAND ${CMAKE_COMMAND}
            -DNM=${CMAKE_NM}
            -DKERNEL_ELF=$<TARGET_FILE:kernel.elf>
            -P ${DOOM_OS_ROOT}/cmake/CheckKernelRuntime.cmake
            COMMENT "Checking the kernel needs no C++ runtime"
            VERBATIM)
endif()

# =================================================================================================
# Bootable image
# =================================================================================================

set(DOOM_OS_ISO_DIR ${CMAKE_BINARY_DIR}/iso)
set(DOOM_OS_ISO ${CMAKE_BINARY_DIR}/DoomOS.iso)

add_custom_command(
        OUTPUT ${DOOM_OS_ISO}

        # Forces the multiboot2 header to land within the first 32KiB of the image
        COMMAND grub-file --is-x86-multiboot2 $<TARGET_FILE:kernel.elf>
        COMMAND ${CMAKE_COMMAND} -E make_directory ${DOOM_OS_ISO_DIR}/boot/grub
        COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:kernel.elf> ${DOOM_OS_ISO_DIR}/boot/kernel.elf
        COMMAND ${CMAKE_COMMAND} -E copy ${DOOM_OS_ROOT}/config/grub.cfg
        ${DOOM_OS_ISO_DIR}/boot/grub/grub.cfg
        COMMAND grub-mkrescue -o ${DOOM_OS_ISO} ${DOOM_OS_ISO_DIR}
        DEPENDS kernel.elf ${DOOM_OS_ROOT}/config/grub.cfg
        COMMENT "Building bootable ISO"
        VERBATIM)

add_custom_target(iso ALL DEPENDS ${DOOM_OS_ISO})

# =================================================================================================
# Proofs
#
# Every KPROOF(name, unwind) in a kernel source is an ESBMC harness. CTest discovers them on each run
# and checks each one with the include paths and defines of its source's compile command.
# ctest --preset proofs
# =================================================================================================

find_program(DOOM_OS_ESBMC esbmc)

if(DOOM_OS_ESBMC)
    enable_testing()

    # ESBMC's clang does not know the cross compiler's libstdc++
    set(DOOM_OS_PROOF_LIBSTDCXX ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
    list(FILTER DOOM_OS_PROOF_LIBSTDCXX INCLUDE REGEX "/c\\+\\+/")

    file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/proofs.cmake CONTENT [==[
set(root [[@DOOM_OS_ROOT@]])
set(esbmc [[@DOOM_OS_ESBMC@]])
set(sources [[@KERNEL_CXX_SOURCES@]])
set(libstdcxx [[@DOOM_OS_PROOF_LIBSTDCXX@]])

file(READ [[@CMAKE_BINARY_DIR@/compile_commands.json]] database)
string(JSON entries LENGTH "${database}")
math(EXPR last "${entries} - 1")

foreach(source IN LISTS sources)
    file(STRINGS "${source}" proofs REGEX "^KPROOF\\([A-Za-z0-9_]+, *[0-9]+\\)")

    if(NOT proofs)
        continue()
    endif()

    set(command "")

    foreach(i RANGE ${last})
        string(JSON file GET "${database}" ${i} file)

        if(file STREQUAL source)
            string(JSON command GET "${database}" ${i} command)
            string(JSON directory GET "${database}" ${i} directory)
            break()
        endif()
    endforeach()

    if(NOT command)
        message(FATAL_ERROR "proofs: no compile command for ${source}")
    endif()

    separate_arguments(command UNIX_COMMAND "${command}")

    # ESBMC has no model for __builtin_popcountg and the other generic builtins libstdc++ prefers
    set(frontend -D DOOM_OS_VERIFY -D _GLIBCXX_DO_NOT_USE_BUILTIN_TRAITS --no-abstracted-cpp-includes)
    set(isystem FALSE)

    foreach(dir IN LISTS libstdcxx)
        list(APPEND frontend -I "${dir}")
    endforeach()

    foreach(arg IN LISTS command)
        if(isystem)
            list(APPEND frontend -I "${arg}")
            set(isystem FALSE)
        elseif(arg STREQUAL "-isystem")
            set(isystem TRUE)
        elseif(arg MATCHES "^-([ID])(.+)$")
            list(APPEND frontend -${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
        elseif(arg MATCHES "^-std=(.+)$")
            list(APPEND frontend --std "${CMAKE_MATCH_1}")
        endif()
    endforeach()

    file(RELATIVE_PATH unit "${root}" "${source}")
    string(REGEX REPLACE "\\.cpp$" "" unit "${unit}")

    foreach(proof IN LISTS proofs)
        string(REGEX REPLACE "^KPROOF\\(([A-Za-z0-9_]+), *([0-9]+)\\).*" "\\1;\\2" proof "${proof}")
        list(GET proof 0 name)
        list(GET proof 1 unwind)

        add_test(${unit}:${name} "${esbmc}" "${source}" ${frontend}
                --function doom_os_proof_${name}
                --unwind ${unwind}
                --overflow-check
                --unsigned-overflow-check
                --ub-shift-check)
        set_tests_properties(${unit}:${name} PROPERTIES WORKING_DIRECTORY "${directory}" LABELS proof)
    endforeach()
endforeach()
]==] @ONLY)

    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES ${CMAKE_BINARY_DIR}/proofs.cmake)
else()
    message(STATUS "esbmc not found, proofs disabled")
endif()

# =================================================================================================
# Developer targets
# =================================================================================================

if(PROJECT_IS_TOP_LEVEL)
    set(DOOM_OS_QEMU_MEMORY 8G CACHE STRING "Guest memory")
    set(DOOM_OS_QEMU_SMP "8,sockets=1,cores=4,threads=2" CACHE STRING "Guest CPU topology")
    set(DOOM_OS_QEMU_DISPLAY "none" CACHE STRING "QEMU display backend (none, gtk, sdl)")
    set(DOOM_OS_QEMU_FLAGS
            -cdrom ${DOOM_OS_ISO}
            -m ${DOOM_OS_QEMU_MEMORY}
            -smp ${DOOM_OS_QEMU_SMP}
            -display ${DOOM_OS_QEMU_DISPLAY}
            -serial mon:stdio
            -no-reboot
            -no-shutdown)

    # QEMU emulation
    add_custom_target(run
            COMMAND qemu-system-x86_64 ${DOOM_OS_QEMU_FLAGS}
            USES_TERMINAL
            VERBATIM)
    add_dependencies(run iso)

    # GDB stub on tcp::1234
    add_custom_target(debug
            COMMAND qemu-system-x86_64 ${DOOM_OS_QEMU_FLAGS} -s -S
            USES_TERMINAL
            VERBATIM)
    add_dependencies(debug iso)
endif()
