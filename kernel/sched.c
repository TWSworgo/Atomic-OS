#include "sched.h"
#include "string.h"
#include "serial.h"

static atom_task_t g_tasks[MAX_TASKS];
static int g_task_count = 0;

void sched_init(void) {
    ak_memset(g_tasks, 0, sizeof(g_tasks));
    g_task_count = 0;
    sched_register("atom_kernel",      4096, 1);
    sched_register("atom_mm",          1024, 0);
    sched_register("atom_vfsd",        1536, 0);
    sched_register("ps2_inputd",        256, 1);
    sched_register("atom_compositor",  8192, 3);
    sched_register("atomic_shell",     3072, 1);
    serial_log("SCHED", "Atom Kernel round-robin scheduler ready (6 core services)");
}

void sched_register(const char* name, uint32_t mem_kb, uint8_t cpu_pct) {
    if (g_task_count >= MAX_TASKS) return;
    atom_task_t* t = &g_tasks[g_task_count];
    t->pid = (uint32_t)(g_task_count == 0 ? 0 : g_task_count);
    ak_strncpy(t->name, name, sizeof(t->name) - 1);
    t->state = "RUNNING";
    t->mem_kb = mem_kb;
    t->cpu_pct = cpu_pct;
    g_task_count++;
}

int sched_count(void) { return g_task_count; }
const atom_task_t* sched_get(int idx) {
    if (idx < 0 || idx >= g_task_count) return NULL;
    return &g_tasks[idx];
}
