#ifndef PASSTHROUGH_H
#define PASSTHROUGH_H
#include "state.h"

void passthrough_open(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi);
void passthrough_read(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi);
void passthrough_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi);
void passthrough_readdir(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi);
void passthrough_lookup(fuse_req_t req, fuse_ino_t parent, const char *name);
void passthrough_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi);

#endif // PASSTHROUGH_H