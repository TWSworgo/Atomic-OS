#ifndef ATOM_TYPES_H
#define ATOM_TYPES_H

typedef unsigned char      uint8_t;
typedef unsigned short     uint16_t;
typedef unsigned int       uint32_t;
typedef unsigned long long uint64_t;

typedef signed char        int8_t;
typedef signed short       int16_t;
typedef signed int         int32_t;
typedef signed long long   int64_t;

typedef uint64_t           size_t;
typedef int64_t            ssize_t;
typedef uint64_t           uintptr_t;

#ifndef NULL
#define NULL ((void*)0)
#endif

#ifndef __cplusplus
typedef _Bool bool;
#define true  1
#define false 0
#endif

#define ATOM_OS_NAME       "Atomic OS"
#define ATOM_OS_VERSION    "1.0 Aurora"
#define ATOM_KERNEL_NAME   "Atom Kernel"
#define ATOM_KERNEL_VER    "0.9.4-x86_64"
#define ATOM_BUILD_DATE    "2026-12-25"

typedef struct __attribute__((packed)) {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rdi, rsi, rbp, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} cpu_regs_t;

#endif
