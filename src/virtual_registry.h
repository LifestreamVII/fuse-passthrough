#ifndef VIRTUAL_REGISTRY_H
#define VIRTUAL_REGISTRY_H
#include "virtual_node.h"
#include <string>
#include <memory>
#include <unordered_map>

class VirtualRegistry {
    public:
        fuse_ino_t register_node(const std::string& name, std::unique_ptr<VirtualNode> node);
        VirtualNode* get_node(fuse_ino_t ino);
        fuse_ino_t get_inode(const std::string& name);
    private:
        std::unordered_map<fuse_ino_t, std::unique_ptr<VirtualNode>> ino_to_node;
        std::unordered_map<std::string, fuse_ino_t> name_to_ino;
        // Start virtual inodes at a high number to avoid collision with real inodes
        fuse_ino_t next_virtual_inode = 1000000;
};


#endif // VIRTUAL_REGISTRY_H