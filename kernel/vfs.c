#include "vfs.h"
#include "string.h"
#include "serial.h"

static vfs_node_t g_nodes[VFS_MAX_NODES];

static int alloc_node(void) {
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (!g_nodes[i].used) {
            ak_memset(&g_nodes[i], 0, sizeof(vfs_node_t));
            g_nodes[i].used = true;
            return i;
        }
    }
    return -1;
}

vfs_node_t* vfs_node(int idx) {
    if (idx < 0 || idx >= VFS_MAX_NODES || !g_nodes[idx].used) return NULL;
    return &g_nodes[idx];
}

int vfs_find(int parent, const char* name) {
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (g_nodes[i].used && g_nodes[i].parent == parent &&
            ak_stricmp(g_nodes[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

int vfs_mkdir(int parent, const char* name, uint32_t color) {
    int existing = vfs_find(parent, name);
    if (existing >= 0) return existing;
    int idx = alloc_node();
    if (idx < 0) return -1;
    g_nodes[idx].is_dir = true;
    g_nodes[idx].parent = parent;
    g_nodes[idx].color = color ? color : 0xFF38BDF8;
    ak_strncpy(g_nodes[idx].name, name, VFS_NAME_MAX - 1);
    return idx;
}

int vfs_create_file(int parent, const char* name, const char* content) {
    int existing = vfs_find(parent, name);
    if (existing >= 0) {
        if (content) {
            ak_strncpy(g_nodes[existing].content, content, VFS_CONTENT_MAX - 1);
            g_nodes[existing].size = (uint32_t)ak_strlen(g_nodes[existing].content);
        }
        return existing;
    }
    int idx = alloc_node();
    if (idx < 0) return -1;
    g_nodes[idx].is_dir = false;
    g_nodes[idx].parent = parent;
    ak_strncpy(g_nodes[idx].name, name, VFS_NAME_MAX - 1);
    if (content) {
        ak_strncpy(g_nodes[idx].content, content, VFS_CONTENT_MAX - 1);
        g_nodes[idx].size = (uint32_t)ak_strlen(g_nodes[idx].content);
    }
    return idx;
}

int vfs_remove(int idx) {
    if (idx <= 0 || idx >= VFS_MAX_NODES || !g_nodes[idx].used) return -1;
    // Also remove children if directory
    if (g_nodes[idx].is_dir) {
        for (int i = 0; i < VFS_MAX_NODES; i++) {
            if (g_nodes[i].used && g_nodes[i].parent == idx) vfs_remove(i);
        }
    }
    g_nodes[idx].used = false;
    return 0;
}

int vfs_list_children(int parent, int* out_indices, int max_out) {
    int n = 0;
    for (int i = 1; i < VFS_MAX_NODES && n < max_out; i++) {
        if (g_nodes[i].used && g_nodes[i].parent == parent) {
            out_indices[n++] = i;
        }
    }
    return n;
}

int vfs_count_children(int parent) {
    int n = 0;
    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (g_nodes[i].used && g_nodes[i].parent == parent) n++;
    }
    return n;
}

void vfs_get_path(int idx, char* buf, size_t size) {
    if (idx <= 0) { ak_strncpy(buf, "/", size); return; }
    int chain[16];
    int depth = 0;
    int cur = idx;
    while (cur > 0 && depth < 16) {
        chain[depth++] = cur;
        cur = g_nodes[cur].parent;
    }
    buf[0] = '\0';
    for (int i = depth - 1; i >= 0; i--) {
        if (ak_strlen(buf) + 1 + ak_strlen(g_nodes[chain[i]].name) + 1 >= size) break;
        ak_strcat(buf, "/");
        ak_strcat(buf, g_nodes[chain[i]].name);
    }
}

int vfs_resolve(const char* path) {
    if (!path || !*path || ak_strcmp(path, "/") == 0) return 0;
    int cur = 0;
    const char* p = path;
    while (*p == '/') p++;
    char part[VFS_NAME_MAX];
    while (*p) {
        int i = 0;
        while (*p && *p != '/' && i < VFS_NAME_MAX - 1) part[i++] = *p++;
        part[i] = '\0';
        while (*p == '/') p++;
        if (ak_strcmp(part, ".") == 0) continue;
        if (ak_strcmp(part, "..") == 0) { cur = g_nodes[cur].parent; continue; }
        int next = vfs_find(cur, part);
        if (next < 0) return -1;
        cur = next;
    }
    return cur;
}

void vfs_init(void) {
    ak_memset(g_nodes, 0, sizeof(g_nodes));
    // Root node = 0
    g_nodes[0].used = true;
    g_nodes[0].is_dir = true;
    g_nodes[0].parent = 0;
    ak_strcpy(g_nodes[0].name, "/");

    // Atomic Drive hierarchy matching the reference design
    int docs = vfs_mkdir(0, "Documents", 0xFF38BDF8);
    int down = vfs_mkdir(0, "Downloads", 0xFF3B82F6);
    int pics = vfs_mkdir(0, "Pictures",  0xFF2DD4BF);
    int musc = vfs_mkdir(0, "Music",     0xFF34D399);
    int vids = vfs_mkdir(0, "Videos",    0xFF818CF8);
    int proj = vfs_mkdir(0, "Projects",  0xFFFBBF24);
    int sys  = vfs_mkdir(0, "System",    0xFFF97316);

    vfs_create_file(docs, "Welcome.txt",
        "Welcome to Atomic OS 1.0 Aurora!\n\n"
        "Powered by the custom Atom Kernel (x86_64).\n"
        "No Linux kernel. No Windows. 100% built from scratch.\n\n"
        "Features:\n"
        " - 64-bit Long Mode freestanding kernel\n"
        " - Linear 1280x720 32-bit graphical compositor\n"
        " - Glassmorphic dock, Start Menu & Atomic Drive\n"
        " - Live PS/2 keyboard & mouse drivers\n"
        " - AtomVFS in-memory filesystem & Atom Shell\n");

    vfs_create_file(docs, "AtomKernel.spec",
        "ATOM KERNEL ARCHITECTURE SPEC\n"
        "=============================\n"
        "Name:     Atom Kernel 0.9.4-x86_64\n"
        "Mode:     64-bit Long Mode (4 GiB identity map)\n"
        "Boot:     Multiboot2 (1280x720x32 framebuffer)\n"
        "ABI:      int 0x80 syscall gate\n"
        "Memory:   Coalescing heap (32 MiB reserved)\n"
        "Storage:  AtomVFS hierarchical ramfs\n"
        "Timing:   PIT 100 Hz + CMOS Real-Time Clock\n");

    vfs_create_file(docs, "Roadmap.txt",
        "Atomic OS Roadmap:\n"
        "[x] Custom 64-bit Atom Kernel\n"
        "[x] Graphical Boot Splash & Compositor\n"
        "[x] Floating Glassmorphic Dock & Start Menu\n"
        "[x] Atomic Drive File Explorer\n"
        "[x] Interactive Atom Terminal\n"
        "[ ] NVMe/AHCI Persistent Storage Driver\n"
        "[ ] VirtIO-Net TCP/IP Network Stack\n");

    vfs_create_file(down, "atomic-sdk-notes.txt",
        "Atomic OS SDK Documentation\n"
        "Use int 0x80 with RAX = syscall number:\n"
        "  1 = sys_uptime_ms()\n"
        "  2 = sys_mem_total_kb()\n"
        "  3 = sys_mem_used_kb()\n"
        "  4 = sys_log(const char* msg)\n");

    vfs_create_file(pics, "cosmic-wallpaper.meta",
        "Asset: cosmic-wallpaper\nResolution: 1280x720 RGB24\n"
        "Palette: Midnight Navy, Electric Cyan, Solar Amber\n"
        "Emblem: Interlocking Orbital Atom Mark\n");

    vfs_create_file(musc, "aurora-chime.info",
        "Track: Aurora Boot Chime\nArtist: Atomic Sound Lab\nLength: 00:04\n");

    vfs_create_file(vids, "atom-demo.info",
        "Clip: Atomic OS Desktop Showcase\nResolution: 1280x720 @ 60fps\n");

    vfs_create_file(proj, "hello_atom.c",
        "// Native Atom OS program sketch\n"
        "int main(void) {\n"
        "    atom_log(\"Hello from Atom Kernel!\");\n"
        "    return 0;\n"
        "}\n");

    vfs_create_file(sys, "kernel.cfg",
        "os.name=Atomic OS\n"
        "os.edition=Aurora 1.0\n"
        "kernel.name=Atom Kernel\n"
        "kernel.arch=x86_64\n"
        "display.mode=1280x720x32\n"
        "theme.style=Cosmic Glass\n");

    serial_log("VFS", "AtomVFS initialized (7 system folders, 9 files)");
}
