# OpenOrbis PS4 toolchain (https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain, v0.5.4).
# Needs OO_PS4_TOOLCHAIN in the environment plus a host clang and ld.lld (any recent version).
set(OO "$ENV{OO_PS4_TOOLCHAIN}")
if(NOT EXISTS "${OO}/link.x")
    message(FATAL_ERROR "Set OO_PS4_TOOLCHAIN to the OpenOrbis PS4Toolchain folder")
endif()

set(CMAKE_SYSTEM_NAME FreeBSD)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
find_program(CMAKE_C_COMPILER NAMES clang clang-21 clang-20 clang-19 clang-18 REQUIRED)
find_program(OO_LLD NAMES ld.lld ld.lld-21 ld.lld-20 ld.lld-19 ld.lld-18 REQUIRED)
set(CMAKE_C_COMPILER_TARGET x86_64-pc-freebsd12-elf)
set(CMAKE_C_FLAGS_INIT "-fPIC -funwind-tables -isysroot ${OO} -isystem ${OO}/include -include ${CMAKE_CURRENT_LIST_DIR}/ps4_fixups.h")
# Compiler checks can't link without the PS4 startup files, so only compile them.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
# The PS4 wants a PIE linked with OpenOrbis' script; create-fself turns the result into eboot.bin.
set(CMAKE_C_LINK_EXECUTABLE
    "${OO_LLD} <OBJECTS> -o <TARGET> -m elf_x86_64 -pie --script ${OO}/link.x --eh-frame-hdr -L${OO}/lib <LINK_LIBRARIES> ${OO}/lib/crt1.o")

set(CMAKE_FIND_ROOT_PATH "${OO}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
