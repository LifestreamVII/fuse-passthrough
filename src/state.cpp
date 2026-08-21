#include "state.h"

const std::string BACKING_DIR = "/tmp/smartfs";
std::unordered_map<fuse_ino_t, std::string> inode_to_path;
fuse_ino_t next_inode_id = 2;
std::mutex state_mutex;

// Helper function to assign a new ID to a path we discover
fuse_ino_t get_or_assign_inode(const std::string& path) {
    std::lock_guard<std::mutex> lock(state_mutex);
    fuse_ino_t id = next_inode_id++;
    inode_to_path[id] = path;
    return id;
}