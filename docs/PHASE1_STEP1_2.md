# Phase 1, Step 1.2 — Ring 0 & Ring 3 Isolation (64-bit GDT, TSS & Per-Process User Space)

## Added Files
- `kernel/proc/tss.h`, `kernel/proc/tss.c` — 64-bit GDT (`KCode 0x08`, `KData 0x10`, `UData 0x18/0x1B`, `UCode 0x20/0x23` ordered for `STAR` MSR / `syscall`+`sysret`), 16-byte 64-bit TSS descriptor (`0x28`), `IST1`/`IST2` dedicated fault stacks, `iopb_offset` blocking Ring 3 direct port I/O, and `tss_set_kernel_stack`.
- `kernel/proc/userspace.h`, `kernel/proc/userspace.c` — Isolated per-process `user_space_t` backed by Step 1.1's VMM, per-process 8 KiB kernel trap stack, guarded 16 KiB user stack, strict W^X segment mappers (`uspace_map_code` R+X, `uspace_map_data` R(+W)+NX), `uspace_validate_user_ptr` (blocks NULL, overflow, kernel addresses, unmapped/guard pages, RO writes), `uspace_clone_cow`, `uspace_activate`, and `uspace_enter_ring3` (`iretq` trampoline).

## Verification
- Freestanding x86-64 GCC build (`-ffreestanding -fno-stack-protector -mno-red-zone -O2 -Wall -Wextra -Werror`): **0 errors, 0 warnings** (caught and fixed `movw %w0, %%ax` register width in `uspace_enter_ring3`).
- Host unit tests (`test_step1_2.c`): **PASS** (GDT/TSS/IST/IOPB encoding, W^X enforcement, guard page protection, user pointer validation, CoW clone isolation, zero leaks).
