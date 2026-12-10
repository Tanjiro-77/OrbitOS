/*
 * OrbitOS Virtual Filesystem (VFS) Implementation
 * In-memory hierarchical tree filesystem
 */

#include "vfs.h"
#include "serial.h"
#include "string.h"
#include "heap.h"
#include "kernel.h"

// ============================================================================
// Global State
// ============================================================================

static struct vfs_entry g_root = {0};
static struct vfs_entry* g_cwd = NULL;
static int g_current_wallpaper_index = 0;
static int g_wallpaper_count = 0;

// Spotlight wallpaper definitions
static const struct {
    const char* name;
    const char* description;
    color_t color;
    i32 width;
    i32 height;
} g_spotlight_wallpapers[] = {
    { "Emerald Aurora", "Deep emerald aurora over obsidian peaks", 0xFF070B0E, 1280, 720 },
    { "Obsidian Peaks", "Jagged obsidian mountains under starlight", 0xFF0A1418, 1280, 720 },
    { "Teal Horizon", "Calm teal waters meeting dark horizon", 0xFF081618, 1280, 720 },
    { "Midnight Ridge", "Midnight ridge silhouettes against deep sky", 0xFF061014, 1280, 720 },
    { "Nordic Mist", "Soft nordic mist over fjords", 0xFF0A1216, 1280, 720 },
    { "Solaris Dusk", "Golden dusk light on dark landscapes", 0xFF10180C, 1280, 720 },
    { NULL, NULL, 0, 0, 0 }
};

// ============================================================================
// Helper Functions
// ============================================================================

static struct vfs_entry* vfs_entry_create(const char* name, u32 type, struct vfs_entry* parent) {
    struct vfs_entry* entry = (struct vfs_entry*)kmalloc(sizeof(struct vfs_entry));
    if (!entry) return NULL;

    memset(entry, 0, sizeof(struct vfs_entry));
    strncpy(entry->name, name, VFS_MAX_NAME_LEN - 1);
    entry->name[VFS_MAX_NAME_LEN - 1] = '\0';
    entry->type = type;
    entry->parent = parent;

    // Build full path
    if (parent && parent != &g_root) {
        snprintf(entry->path, sizeof(entry->path), "%s/%s", parent->path, name);
    } else if (parent == &g_root) {
        snprintf(entry->path, sizeof(entry->path), "/%s", name);
    } else {
        strncpy(entry->path, "/", sizeof(entry->path) - 1);
    }

    // Link into parent's children list
    if (parent) {
        entry->sibling = parent->children;
        parent->children = entry;
    }

    return entry;
}

static void vfs_entry_destroy(struct vfs_entry* entry) {
    if (!entry) return;

    // Free file content
    if (entry->content) {
        kfree(entry->content);
    }

    // Recursively destroy children
    struct vfs_entry* child = entry->children;
    while (child) {
        struct vfs_entry* next = child->sibling;
        vfs_entry_destroy(child);
        child = next;
    }

    // Unlink from parent
    if (entry->parent) {
        struct vfs_entry** prev = &entry->parent->children;
        while (*prev) {
            if (*prev == entry) {
                *prev = entry->sibling;
                break;
            }
            prev = &(*prev)->sibling;
        }
    }

    kfree(entry);
}

static struct vfs_entry* vfs_find_child(struct vfs_entry* parent, const char* name) {
    if (!parent) return NULL;
    struct vfs_entry* child = parent->children;
    while (child) {
        if (strcmp(child->name, name) == 0) {
            return child;
        }
        child = child->sibling;
    }
    return NULL;
}

// ============================================================================
// Path Resolution
// ============================================================================

struct vfs_entry* vfs_resolve(const char* path) {
    if (!path || path[0] == '\0') return g_cwd;

    struct vfs_entry* current = (path[0] == '/') ? &g_root : g_cwd;
    if (!current) current = &g_root;

    // Skip leading slash
    if (path[0] == '/') path++;

    if (path[0] == '\0') return current;

    char component[VFS_MAX_NAME_LEN];
    int comp_idx = 0;

    while (*path) {
        if (*path == '/') {
            if (comp_idx > 0) {
                component[comp_idx] = '\0';
                if (strcmp(component, ".") == 0) {
                    // Stay in current
                } else if (strcmp(component, "..") == 0) {
                    if (current->parent) current = current->parent;
                } else {
                    current = vfs_find_child(current, component);
                    if (!current || current->type != VFS_TYPE_DIRECTORY) {
                        return NULL;
                    }
                }
                comp_idx = 0;
            }
        } else if (comp_idx < VFS_MAX_NAME_LEN - 1) {
            component[comp_idx++] = *path;
        }
        path++;
    }

    // Handle last component
    if (comp_idx > 0) {
        component[comp_idx] = '\0';
        if (strcmp(component, ".") == 0) {
            // Stay
        } else if (strcmp(component, "..") == 0) {
            if (current->parent) current = current->parent;
        } else {
            current = vfs_find_child(current, component);
        }
    }

    return current;
}

const char* vfs_getcwd(void) {
    if (g_cwd) return g_cwd->path;
    return "/";
}

int vfs_chdir(const char* path) {
    struct vfs_entry* entry = vfs_resolve(path);
    if (!entry || entry->type != VFS_TYPE_DIRECTORY) {
        return -1;
    }
    g_cwd = entry;
    return 0;
}

// ============================================================================
// Directory Operations
// ============================================================================

int vfs_list(const char* path, struct vfs_file_info* entries, int max_count) {
    struct vfs_entry* dir = vfs_resolve(path);
    if (!dir || dir->type != VFS_TYPE_DIRECTORY) {
        return -1;
    }

    int count = 0;
    struct vfs_entry* child = dir->children;
    while (child && count < max_count) {
        strncpy(entries[count].name, child->name, sizeof(entries[count].name) - 1);
        strncpy(entries[count].path, child->path, sizeof(entries[count].path) - 1);
        entries[count].type = child->type;
        entries[count].size = child->size;
        entries[count].width = child->width;
        entries[count].height = child->height;
        entries[count].color = child->color;
        count++;
        child = child->sibling;
    }
    return count;
}

int vfs_mkdir(const char* path) {
    if (!path || path[0] == '\0') return -1;

    // Find parent directory and new name
    char dir_path[VFS_MAX_PATH_LEN];
    char name[VFS_MAX_NAME_LEN];
    const char* last_slash = strrchr(path, '/');

    if (last_slash == path) {
        // Root level: /name
        strcpy(dir_path, "/");
        strncpy(name, path + 1, sizeof(name) - 1);
    } else if (last_slash) {
        size_t dir_len = last_slash - path;
        if (dir_len >= sizeof(dir_path)) return -1;
        strncpy(dir_path, path, dir_len);
        dir_path[dir_len] = '\0';
        strncpy(name, last_slash + 1, sizeof(name) - 1);
    } else {
        // Relative path
        strncpy(dir_path, g_cwd ? g_cwd->path : "/", sizeof(dir_path) - 1);
        strncpy(name, path, sizeof(name) - 1);
    }
    name[sizeof(name) - 1] = '\0';

    struct vfs_entry* parent = vfs_resolve(dir_path);
    if (!parent || parent->type != VFS_TYPE_DIRECTORY) {
        return -1;
    }

    if (vfs_find_child(parent, name)) {
        return -1;  // Already exists
    }

    struct vfs_entry* new_dir = vfs_entry_create(name, VFS_TYPE_DIRECTORY, parent);
    if (!new_dir) return -1;

    return 0;
}

int vfs_remove(const char* path) {
    struct vfs_entry* entry = vfs_resolve(path);
    if (!entry) return -1;
    if (entry == &g_root) return -1;  // Cannot remove root
    if (entry == g_cwd) return -1;    // Cannot remove CWD

    // Check if directory is not empty
    if (entry->type == VFS_TYPE_DIRECTORY && entry->children) {
        return -1;
    }

    vfs_entry_destroy(entry);
    return 0;
}

// ============================================================================
// File Operations
// ============================================================================

int vfs_read(const char* path, void* buffer, int max_size) {
    struct vfs_entry* entry = vfs_resolve(path);
    if (!entry || entry->type != VFS_TYPE_FILE) {
        return 0;
    }

    if (!entry->content || entry->size == 0) return 0;

    int bytes_to_read = (entry->size < (u32)max_size) ? (int)entry->size : max_size;
    memcpy(buffer, entry->content, bytes_to_read);
    return bytes_to_read;
}

int vfs_write(const char* path, const void* buffer, int size) {
    if (size < 0 || size > VFS_MAX_FILE_SIZE) return -1;

    // Find parent and name
    char dir_path[VFS_MAX_PATH_LEN];
    char name[VFS_MAX_NAME_LEN];
    const char* last_slash = strrchr(path, '/');

    if (last_slash == path) {
        strcpy(dir_path, "/");
        strncpy(name, path + 1, sizeof(name) - 1);
    } else if (last_slash) {
        size_t dir_len = last_slash - path;
        if (dir_len >= sizeof(dir_path)) return -1;
        strncpy(dir_path, path, dir_len);
        dir_path[dir_len] = '\0';
        strncpy(name, last_slash + 1, sizeof(name) - 1);
    } else {
        strncpy(dir_path, g_cwd ? g_cwd->path : "/", sizeof(dir_path) - 1);
        strncpy(name, path, sizeof(name) - 1);
    }
    name[sizeof(name) - 1] = '\0';

    struct vfs_entry* parent = vfs_resolve(dir_path);
    if (!parent || parent->type != VFS_TYPE_DIRECTORY) {
        return -1;
    }

    struct vfs_entry* entry = vfs_find_child(parent, name);
    if (!entry) {
        entry = vfs_entry_create(name, VFS_TYPE_FILE, parent);
        if (!entry) return -1;
    }

    if (entry->type != VFS_TYPE_FILE) return -1;

    // Free old content
    if (entry->content) {
        kfree(entry->content);
    }

    if (size > 0) {
        entry->content = (char*)kmalloc(size);
        if (!entry->content) return -1;
        memcpy(entry->content, buffer, size);
    } else {
        entry->content = NULL;
    }
    entry->size = size;

    return size;
}

int vfs_stat(const char* path, struct vfs_file_info* info) {
    struct vfs_entry* entry = vfs_resolve(path);
    if (!entry) return -1;

    strncpy(info->name, entry->name, sizeof(info->name) - 1);
    strncpy(info->path, entry->path, sizeof(info->path) - 1);
    info->type = entry->type;
    info->size = entry->size;
    info->width = entry->width;
    info->height = entry->height;
    info->color = entry->color;
    return 0;
}

// ============================================================================
// Command Helpers (for OrbitTerm)
// ============================================================================

void vfs_cmd_ls(int argc, char* argv[]) {
    const char* path = (argc > 1) ? argv[1] : ".";
    struct vfs_file_info entries[64];
    int count = vfs_list(path, entries, 64);

    if (count < 0) {
        serial_puts("ls: No such directory\n");
        return;
    }

    for (int i = 0; i < count; i++) {
        const char* type_str = (entries[i].type == VFS_TYPE_DIRECTORY) ? "[DIR] " :
                               (entries[i].type == VFS_TYPE_WALLPAPER) ? "[IMG] " : "      ";
        serial_printf("%s%s  (%u bytes)\n", type_str, entries[i].name, entries[i].size);
    }
}

void vfs_cmd_cd(int argc, char* argv[]) {
    if (argc < 2) {
        // Go to home
        vfs_chdir("/home/arnav");
        return;
    }

    if (vfs_chdir(argv[1]) != 0) {
        serial_printf("cd: No such directory: %s\n", argv[1]);
    }
}

void vfs_cmd_pwd(int argc, char* argv[]) {
    (void)argc; (void)argv;
    serial_puts(vfs_getcwd());
    serial_puts("\n");
}

void vfs_cmd_mkdir(int argc, char* argv[]) {
    if (argc < 2) {
        serial_puts("mkdir: missing operand\n");
        return;
    }
    if (vfs_mkdir(argv[1]) != 0) {
        serial_printf("mkdir: cannot create directory '%s'\n", argv[1]);
    }
}

void vfs_cmd_cat(int argc, char* argv[]) {
    if (argc < 2) {
        serial_puts("cat: missing operand\n");
        return;
    }
    char buffer[VFS_MAX_FILE_SIZE + 1];
    int bytes = vfs_read(argv[1], buffer, VFS_MAX_FILE_SIZE);
    if (bytes < 0) {
        serial_printf("cat: %s: No such file\n", argv[1]);
        return;
    }
    buffer[bytes] = '\0';
    serial_puts(buffer);
    if (bytes > 0 && buffer[bytes - 1] != '\n') serial_puts("\n");
}

void vfs_cmd_rm(int argc, char* argv[]) {
    if (argc < 2) {
        serial_puts("rm: missing operand\n");
        return;
    }
    if (vfs_remove(argv[1]) != 0) {
        serial_printf("rm: cannot remove '%s'\n", argv[1]);
    }
}

// ============================================================================
// Wallpaper Operations
// ============================================================================

void vfs_init_wallpapers(void) {
    // Create /wallpapers directory
    vfs_mkdir("/wallpapers");

    // Create wallpaper entries
    for (int i = 0; i < 6; i++) {
        const char* name = g_spotlight_wallpapers[i].name;
        struct vfs_entry* wp = vfs_entry_create(name, VFS_TYPE_WALLPAPER, vfs_resolve("/wallpapers"));
        if (wp) {
            wp->width = g_spotlight_wallpapers[i].width;
            wp->height = g_spotlight_wallpapers[i].height;
            wp->color = g_spotlight_wallpapers[i].color;
            wp->size = (u32)(wp->width * wp->height * 4);  // RGBA
            g_wallpaper_count++;
        }
    }
}

int vfs_get_current_wallpaper(struct vfs_file_info* info) {
    if (g_wallpaper_count == 0) return -1;
    struct vfs_entry* wp = vfs_resolve("/wallpapers");
    if (!wp) return -1;

    struct vfs_entry* child = wp->children;
    int idx = 0;
    while (child && idx <= g_current_wallpaper_index) {
        if (idx == g_current_wallpaper_index) {
            strncpy(info->name, child->name, sizeof(info->name) - 1);
            strncpy(info->path, child->path, sizeof(info->path) - 1);
            info->type = child->type;
            info->size = child->size;
            info->width = child->width;
            info->height = child->height;
            info->color = child->color;
            return 0;
        }
        child = child->sibling;
        idx++;
    }
    return -1;
}

int vfs_wallpaper_next(void) {
    if (g_wallpaper_count == 0) return -1;
    g_current_wallpaper_index = (g_current_wallpaper_index + 1) % g_wallpaper_count;
    return g_current_wallpaper_index;
}

int vfs_wallpaper_set(int index) {
    if (index < 0 || index >= g_wallpaper_count) return -1;
    g_current_wallpaper_index = index;
    return 0;
}

int vfs_get_wallpaper_count(void) {
    return g_wallpaper_count;
}

// ============================================================================
// Initialization
// ============================================================================

void vfs_init(void) {
    serial_puts("Initializing VFS...\n");

    // Create root
    memset(&g_root, 0, sizeof(g_root));
    strncpy(g_root.name, "/", sizeof(g_root.name) - 1);
    strncpy(g_root.path, "/", sizeof(g_root.path) - 1);
    g_root.type = VFS_TYPE_DIRECTORY;

    // Create standard directories
    struct vfs_entry* home = vfs_entry_create("home", VFS_TYPE_DIRECTORY, &g_root);
    struct vfs_entry* arnav = vfs_entry_create("arnav", VFS_TYPE_DIRECTORY, home);
    vfs_entry_create("Documents", VFS_TYPE_DIRECTORY, arnav);
    vfs_entry_create("system", VFS_TYPE_DIRECTORY, &g_root);
    vfs_entry_create("wallpapers", VFS_TYPE_DIRECTORY, &g_root);

    // Set initial CWD
    g_cwd = arnav;

    // Pre-populate files
    const char* welcome_txt = "Welcome to OrbitOS!\n\nThis is your personal Documents folder.\nYou can create files, directories, and manage your data here.\n\nTry:\n  ls          - List files\n  mkdir test  - Create a directory\n  cat file    - View file contents\n  clear       - Clear terminal\n";
    vfs_write("/home/arnav/Documents/welcome.txt", welcome_txt, strlen(welcome_txt));

    const char* notes_md = "# OrbitOS Notes\n\n## Getting Started\n- Open OrbitTerm from the dock\n- Type `help` to see available commands\n- Use `orbitfetch` to see system info\n\n## Tips\n- Tab completion works for commands\n- Up/Down arrows for command history\n- `theme accent emerald|cyan|amber` changes accent color\n";
    vfs_write("/home/arnav/Documents/notes.md", notes_md, strlen(notes_md));

    const char* config = "# OrbitOS Configuration\naccent_color=emerald\nauto_rotate_wallpaper=true\ndock_size=56\nglass_opacity=84\n";
    vfs_write("/system/orbitos.conf", config, strlen(config));

    // Initialize wallpapers
    vfs_init_wallpapers();

    serial_puts("VFS initialized\n");
    serial_printf("  Root: /\n");
    serial_printf("  Home: /home/arnav\n");
    serial_printf("  Wallpapers: %d Spotlight wallpapers loaded\n", g_wallpaper_count);
}