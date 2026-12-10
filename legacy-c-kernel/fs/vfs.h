/*
 * OrbitOS Virtual Filesystem (VFS)
 * In-memory hierarchical tree filesystem for user files and wallpapers
 */

#ifndef VFS_H
#define VFS_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// File Type Constants
// ============================================================================

#define VFS_TYPE_FILE       0
#define VFS_TYPE_DIRECTORY  1
#define VFS_TYPE_WALLPAPER  2  // For Spotlight wallpapers

// ============================================================================
// File Metadata
// ============================================================================

struct vfs_file_info {
    char name[64];
    char path[128];
    u32 type;           // VFS_TYPE_FILE, VFS_TYPE_DIRECTORY, VFS_TYPE_WALLPAPER
    u32 size;           // File size in bytes (0 for directories)
    i32 width;          // Image width (for wallpapers)
    i32 height;         // Image height (for wallpapers)
    color_t color;      // Preview color (for wallpapers)
};

// ============================================================================
// VFS State
// ============================================================================

struct vfs_entry {
    char name[64];
    char path[128];         // Full path from root
    u32 type;
    u32 size;
    i32 width;
    i32 height;
    color_t color;          // For wallpapers: preview color
    char* content;          // File data (NULL for directories)

    struct vfs_entry* parent;
    struct vfs_entry* children;
    struct vfs_entry* sibling;
};

#define VFS_MAX_PATH_LEN      256
#define VFS_MAX_NAME_LEN      64
#define VFS_MAX_FILE_SIZE     (64 * 1024)  // 64KB max file size

// ============================================================================
// Initialization
// ============================================================================

// Initialize VFS with root directory
void vfs_init(void);

// ============================================================================
// Path Resolution
// ============================================================================

// Resolve a path and return the entry (NULL if not found)
struct vfs_entry* vfs_resolve(const char* path);

// Get current working directory path
const char* vfs_getcwd(void);

// Change current working directory
int vfs_chdir(const char* path);

// ============================================================================
// Directory Operations
// ============================================================================

// List directory contents
// Returns number of entries, or -1 on error
// Entries are stored in the provided array (must be >= max_count)
int vfs_list(const char* path, struct vfs_file_info* entries, int max_count);

// Create a directory
int vfs_mkdir(const char* path);

// Remove a file or directory (must be empty for directories)
int vfs_remove(const char* path);

// ============================================================================
// File Operations
// ============================================================================

// Read entire file into buffer
// Returns bytes read (0 on not found or error)
int vfs_read(const char* path, void* buffer, int max_size);

// Write file (creates if not exists, overwrites if exists)
// Returns bytes written, or -1 on error
int vfs_write(const char* path, const void* buffer, int size);

// Get file info
int vfs_stat(const char* path, struct vfs_file_info* info);

// ============================================================================
// Utility Commands (for OrbitTerm)
// ============================================================================

// ls - list directory contents (for shell)
void vfs_cmd_ls(int argc, char* argv[]);

// cd - change directory (for shell)
void vfs_cmd_cd(int argc, char* argv[]);

// pwd - print working directory (for shell)
void vfs_cmd_pwd(int argc, char* argv[]);

// mkdir - create directory (for shell)
void vfs_cmd_mkdir(int argc, char* argv[]);

// cat - display file contents (for shell)
void vfs_cmd_cat(int argc, char* argv[]);

// rm - remove file (for shell)
void vfs_cmd_rm(int argc, char* argv[]);

// ============================================================================
// Wallpaper-Specific Operations
// ============================================================================

// Pre-populate wallpapers from predefined list
void vfs_init_wallpapers(void);

// Get current wallpaper info
int vfs_get_current_wallpaper(struct vfs_file_info* info);

// Cycle to next wallpaper, return new index
int vfs_wallpaper_next(void);

// Set specific wallpaper by index
int vfs_wallpaper_set(int index);

// Get wallpaper count
int vfs_get_wallpaper_count(void);

#ifdef __cplusplus
}
#endif

#endif // VFS_H