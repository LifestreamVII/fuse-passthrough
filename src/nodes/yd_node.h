#ifndef YD_NODE_H
#define YD_NODE_H
#include "virtual_node.h"
#include "state.h"

class YDNode : public VirtualNode {
    public:
        void getattr(fuse_req_t req) override;
        void readdir(fuse_req_t req, size_t size, off_t off) override;
        void lookup(fuse_req_t req, const char *name) override;

    private:
        // Helper : returns true if the file at `path` was modified yesterday
        bool wasModifiedYesterday(const std::string& path);
};

#endif // YD_NODE_H