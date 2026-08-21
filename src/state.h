// state.h
// This file holds all the global shared state.

#ifndef STATE_H
#define STATE_H
#define FUSE_USE_VERSION 34
#include <fuse_lowlevel.h>
#include <unordered_map>
#include <string>
#include <mutex>

// Backing directory for the project
extern const std::string BACKING_DIR;
// Dictionary mapping Inode IDs to real paths
extern std::unordered_map<fuse_ino_t, std::string> inode_to_path;
// Next available Inode ID
extern fuse_ino_t next_inode_id;
// Mutex to protect dictionary in a multi-threaded loop
extern std::mutex state_mutex;
// Helper function to assign a new ID to a path we discover
extern fuse_ino_t get_or_assign_inode(const std::string& path);

#endif // STATE_H