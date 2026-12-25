#include "memory.h"
#include "string.h"
#include "serial.h"

#define MB2_TAG_END         0
#define MB2_TAG_MODULE      3
#define MB2_TAG_MMAP        6
#define MB2_TAG_FRAMEBUFFER 8

typedef struct __attribute__((packed)) {
    uint32_t type;
    uint32_t size;
} mb2_tag_t;

typedef struct __attribute__((packed)) {
    uint32_t type;
    uint32_t size;
    uint32_t mod_start;
    uint32_t mod_end;
    char     cmdline[];
} mb2_tag_module_t;

typedef struct __attribute__((packed)) {
    uint64_t addr;
    uint64_t len;
    uint32_t type;
    uint32_t reserved;
} mb2_mmap_entry_t;

typedef struct __attribute__((packed)) {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
} mb2_tag_mmap_t;

typedef struct __attribute__((packed)) {
    uint32_t type;
    uint32_t size;
    uint64_t fb_addr;
    uint32_t fb_pitch;
    uint32_t fb_width;
    uint32_t fb_height;
    uint8_t  fb_bpp;
    uint8_t  fb_type;
    uint16_t reserved;
} mb2_tag_fb_t;

void mb2_parse(uint64_t mb2_info_addr, mb2_boot_info_t* out) {
    ak_memset(out, 0, sizeof(mb2_boot_info_t));
    uint8_t* ptr = (uint8_t*)(mb2_info_addr + 8);
    uint64_t max_addr = mb2_info_addr + *(uint32_t*)mb2_info_addr;

    while ((uint64_t)ptr < max_addr) {
        mb2_tag_t* tag = (mb2_tag_t*)ptr;
        if (tag->type == MB2_TAG_END) break;

        if (tag->type == MB2_TAG_FRAMEBUFFER) {
            mb2_tag_fb_t* fb = (mb2_tag_fb_t*)tag;
            out->fb_addr   = fb->fb_addr;
            out->fb_width  = fb->fb_width;
            out->fb_height = fb->fb_height;
            out->fb_pitch  = fb->fb_pitch;
            out->fb_bpp    = fb->fb_bpp;
            serial_logf("MB2", "Framebuffer %ux%u %ubpp @ 0x%lx pitch=%u",
                        fb->fb_width, fb->fb_height, fb->fb_bpp, fb->fb_addr, fb->fb_pitch);
        } else if (tag->type == MB2_TAG_MODULE) {
            mb2_tag_module_t* mod = (mb2_tag_module_t*)tag;
            out->mod_wallpaper_addr = mod->mod_start;
            out->mod_wallpaper_size = (uint64_t)(mod->mod_end - mod->mod_start);
            serial_logf("MB2", "Module loaded: %s (%lu bytes @ 0x%lx)",
                        mod->cmdline, out->mod_wallpaper_size, out->mod_wallpaper_addr);
        } else if (tag->type == MB2_TAG_MMAP) {
            mb2_tag_mmap_t* mmap = (mb2_tag_mmap_t*)tag;
            uint8_t* ep = ptr + sizeof(mb2_tag_mmap_t);
            uint8_t* end = ptr + mmap->size;
            uint64_t total = 0;
            while (ep < end) {
                mb2_mmap_entry_t* e = (mb2_mmap_entry_t*)ep;
                if (e->type == 1) total += e->len;
                ep += mmap->entry_size;
            }
            out->total_ram_bytes = total;
        }

        uint32_t aligned = (tag->size + 7) & ~7U;
        ptr += aligned;
    }
}

/* Simple coalescing first-fit kernel heap */
typedef struct heap_block {
    size_t size;
    bool   used;
    struct heap_block* next;
} heap_block_t;

static heap_block_t* g_heap_head = NULL;
static uint64_t g_total_ram_bytes = 256ULL * 1024 * 1024;
static uint64_t g_heap_used_bytes = 0;
static uint64_t g_heap_cap_bytes  = 0;

void mem_init(uint64_t heap_start, uint64_t total_ram_bytes) {
    if (total_ram_bytes > 0) g_total_ram_bytes = total_ram_bytes;
    // Align to 16 bytes, place heap after 32 MiB to be safely past kernel & MB2 modules
    uint64_t start = (heap_start < 0x02000000ULL) ? 0x02000000ULL : ((heap_start + 15ULL) & ~15ULL);
    g_heap_cap_bytes = 32ULL * 1024 * 1024; // 32 MiB kernel heap
    g_heap_head = (heap_block_t*)start;
    g_heap_head->size = g_heap_cap_bytes - sizeof(heap_block_t);
    g_heap_head->used = false;
    g_heap_head->next = NULL;
    g_heap_used_bytes = 0;
    serial_logf("MEM", "RAM=%lu MB | Atom Heap 32 MB @ 0x%lx",
                g_total_ram_bytes / (1024 * 1024), start);
}

void* akmalloc(size_t size) {
    if (size == 0) return NULL;
    size = (size + 15ULL) & ~15ULL;
    heap_block_t* cur = g_heap_head;
    while (cur) {
        if (!cur->used && cur->size >= size) {
            if (cur->size >= size + sizeof(heap_block_t) + 32) {
                heap_block_t* split = (heap_block_t*)((uint8_t*)cur + sizeof(heap_block_t) + size);
                split->size = cur->size - size - sizeof(heap_block_t);
                split->used = false;
                split->next = cur->next;
                cur->size = size;
                cur->next = split;
            }
            cur->used = true;
            g_heap_used_bytes += cur->size;
            return (void*)((uint8_t*)cur + sizeof(heap_block_t));
        }
        cur = cur->next;
    }
    return NULL;
}

void* akcalloc(size_t count, size_t size) {
    size_t total = count * size;
    void* p = akmalloc(total);
    if (p) ak_memset(p, 0, total);
    return p;
}

void akfree(void* ptr) {
    if (!ptr) return;
    heap_block_t* b = (heap_block_t*)((uint8_t*)ptr - sizeof(heap_block_t));
    if (!b->used) return;
    b->used = false;
    if (g_heap_used_bytes >= b->size) g_heap_used_bytes -= b->size;
    // Coalesce forward
    while (b->next && !b->next->used) {
        b->size += sizeof(heap_block_t) + b->next->size;
        b->next = b->next->next;
    }
}

uint64_t mem_total_kb(void) { return g_total_ram_bytes / 1024ULL; }
uint64_t mem_used_kb(void)  { return (g_heap_used_bytes + 8ULL * 1024 * 1024) / 1024ULL; }
uint64_t mem_free_kb(void)  {
    uint64_t t = mem_total_kb(), u = mem_used_kb();
    return (t > u) ? (t - u) : 0;
}
