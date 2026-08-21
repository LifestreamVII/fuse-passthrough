#include "virtual_registry.h"
#include "state.h"

fuse_ino_t VirtualRegistry::register_node(const std::string& name, std::unique_ptr<VirtualNode> node) {
    // Assign the next virtual inode ID
    fuse_ino_t new_inode = next_virtual_inode++;
    // Store both mappings
    ino_to_node[new_inode] = std::move(node); // Give ownership of the node to the registry
    name_to_ino[name] = new_inode;
    // Return the assigned inode
    return new_inode;
};

VirtualNode* VirtualRegistry::get_node(fuse_ino_t ino) {
    auto it = ino_to_node.find(ino);
    if (it != ino_to_node.end()) {
        return it->second.get();
    }
    return nullptr; // Not found
};

fuse_ino_t VirtualRegistry::get_inode(const std::string& name) {
    auto it = name_to_ino.find(name);
    if (it != name_to_ino.end()) {
        return it->second;
    }
    return 0; // Not found
};