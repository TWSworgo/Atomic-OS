#ifndef ATOM_SCHED_H
#define ATOM_SCHED_H

#include "types.h"

#define MAX_TASKS 16

typedef struct {
    uint32_t pid;
    char     name[28];
    const char* state;
    uint32_t mem_kb;
    uint8_t  cpu_pct;
} atom_task_t;

void sched_init(void);
void sched_register(const char* name, uint32_t mem_kb, uint8_t cpu_pct);
int  sched_count(void);
const atom_task_t* sched_get(int idx);

#endif
