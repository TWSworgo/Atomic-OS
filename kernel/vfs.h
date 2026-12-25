#ifndef ATOM_VFS_H
#define ATOM_VFS_H

#include "types.h"

#define VFS_MAX_NODES   128
#define VFS_NAME_MAX    48
#define VFS_CONTENT_MAX 1024

typedef struct {
    bool     used;
    bool     is_dir;
    int      parent;
    char     name[VFS_NAME_MAX];
    char     content[VFS_CONTENT_MAX];
    uint32_t size;
    uint32_t display_items; /* optional rich folder item badge */
    uint32_t color;         /* accent tint for Explorer */
} vfs_node_t;

void vfs_init(void);
int  vfs_find(int parent, const char* name);
int  vfs_resolve(const char* path);
int  vfs_mkdir(int parent, const char* name, uint32_t color);
int  vfs_create_file(int parent, const char* name, const char* content);
int  vfs_remove(int idx);
int  vfs_list_children(int parent, int* out_indices, int max_out);
int  vfs_count_children(int parent);
void vfs_get_path(int idx, char* buf, size_t size);
vfs_node_t* vfs_node(int idx);

#endif
