// virtual_node.h
// This file defines the VirtualNode abstract base class, which represents a virtual node in a filesystem.
#ifndef VIRTUAL_NODE_H
#define VIRTUAL_NODE_H
#include <fuse_lowlevel.h>
#include <cerrno>

class VirtualNode {
    public:
        virtual ~VirtualNode() = default;

        // Each virtual node only overrides the callback it needs
        // Default implementations return ENOSYS (Function not implemented)
        virtual void getattr(fuse_req_t req) {
            fuse_reply_err(req, ENOSYS);
        }
        virtual void readdir(fuse_req_t req, size_t size, off_t off) {
            fuse_reply_err(req, ENOSYS);
        }
        virtual void lookup(fuse_req_t req, const char *name) {
            fuse_reply_err(req, ENOENT);
        }
        virtual void open(fuse_req_t req, struct fuse_file_info *fi) {
            fuse_reply_err(req, ENOSYS);
        }
        virtual void read(fuse_req_t req, size_t size, off_t off, struct fuse_file_info *fi) {
            fuse_reply_err(req, ENOSYS);
        }
};

#endif // VIRTUAL_NODE_H