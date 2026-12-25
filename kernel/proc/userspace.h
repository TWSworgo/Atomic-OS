#ifndef ATOM_PROC_USERSPACE_H
#define ATOM_PROC_USERSPACE_H

#include <stdint.h>
#include <stddef.h>
#include "../mm/vmm.h"

#define USER_SPACE_MIN      0x0000000000400000ULL
#define USER_SPACE_MAX      0x00007FFFFFFFFFFFULL
#define USER_STACK_TOP      0x00007FFFFFFFE000ULL
#define USER_STACK_PAGES    4
#define KERNEL_STACK_PAGES  2
#define KERNEL_VIRT_MIN     0xFFFF800000000000ULL

typedef enum {
    USPACE_CREATED = 0,
    USPACE_READY,
    USPACE_RUNNING,
    USPACE_EXITED,
    USPACE_FAULTED
} uspace_state_t;

typedef struct {
    uint32_t       pid;
    uint32_t       uid;
    uint32_t       gid;
    uspace_state_t state;
    vmm_space_t    vmm;
    uint64_t       kstack_phys;
    uint64_t       kstack_top;
    uint64_t       user_entry;
    uint64_t       user_rsp;
} user_space_t;

int  uspace_create(user_space_t *us, uint32_t pid, uint32_t uid, uint32_t gid, uint8_t la57);
void uspace_destroy(user_space_t *us);
int  uspace_map_code(user_space_t *us, uint64_t virt_addr, const uint8_t *code, size_t len);
int  uspace_map_data(user_space_t *us, uint64_t virt_addr, const uint8_t *data, size_t len, int writable);
int  uspace_clone_cow(user_space_t *dst, user_space_t *src, uint32_t new_pid);
int  uspace_validate_user_ptr(const user_space_t *us, uint64_t user_ptr, size_t len, int require_write);
void uspace_activate(const user_space_t *us);
void uspace_enter_ring3(uint64_t entry_rip, uint64_t user_rsp);
void uspace_set_phys_map_fn(pmm_phys_map_fn fn);

#endif /* ATOM_PROC_USERSPACE_H */
