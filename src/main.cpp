#include "state.h" // Global shared state for the filesystem
#include "passthrough.h" // For passthrough operations
#include "virtual_registry.h"
#include "nodes/yd_node.h"
#include <cstdlib>
#include <iostream>

static struct fuse_lowlevel_ops smartfs_ops = {};

VirtualRegistry registry;

// Dispatcher: lookup a name inside a directory
static void smartfs_ll_lookup(fuse_req_t req, fuse_ino_t parent, const char* name) {
  // 1. Parent is a virtual node (e.g. looking up a file inside yd/)
  if (VirtualNode* node = registry.get_node(parent)) {
    node->lookup(req, name);
    return;
  }
  // 2. We're at root — check if the name is a registered virtual directory
  if (parent == FUSE_ROOT_ID) {
    fuse_ino_t virt_ino = registry.get_inode(name);
    if (virt_ino != 0) {
      // Build a fake directory entry for the virtual node
      fuse_entry_param e = {};
      e.ino = virt_ino;
      e.attr.st_mode = S_IFDIR | 0555;
      e.attr.st_nlink = 2;
      e.attr_timeout = 1.0;
      e.entry_timeout = 1.0;
      fuse_reply_entry(req, &e);
      return;
    }
  }
  // 3. Normal passthrough
  passthrough_lookup(req, parent, name);
}

static void smartfs_ll_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info* fi) {
  if (VirtualNode* node = registry.get_node(ino)) {
    node->getattr(req);
    return;
  }
  passthrough_getattr(req, ino, fi);
}

static void smartfs_ll_readdir(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info* fi) {
  if (VirtualNode* node = registry.get_node(ino)) {
    node->readdir(req, size, off);
    return;
  }
  passthrough_readdir(req, ino, size, off, fi);
}

int main(int argc, char *argv[]) {
        struct fuse_args args = FUSE_ARGS_INIT(argc, argv);
        struct fuse_cmdline_opts opts = {};
        struct fuse_session *se;
        struct fuse_loop_config config = {};
        int ret = -1;

        // Map custom operations to the FUSE callbacks
        smartfs_ops.lookup = &smartfs_ll_lookup;
        smartfs_ops.getattr = &smartfs_ll_getattr;
        smartfs_ops.readdir = &smartfs_ll_readdir;
        smartfs_ops.open = &passthrough_open;
        smartfs_ops.read = &passthrough_read;
        smartfs_ops.release = &passthrough_release;
        // Parse command line arguments and options (e.g., mountpoint, foreground)
        if (fuse_parse_cmdline(&args, &opts) != 0) return 1;
        if (opts.mountpoint == nullptr) {
            std::cerr << "Error: No mountpoint specified. Usage: ./smartfs <mountpoint> [options]\n";
            fuse_opt_free_args(&args);
            return 1;
        }

        // Init the root inode mapping (1 is reserved for the root folder)
        inode_to_path[FUSE_ROOT_ID] = BACKING_DIR;

        registry.register_node("yd", std::make_unique<YDNode>());

        std::cout << "Starting SmartFS on " << opts.mountpoint << "... \n";

        se = fuse_session_new(&args, &smartfs_ops, sizeof(smartfs_ops), nullptr);


        if (se == nullptr) goto exit_cleanup;

        if (fuse_set_signal_handlers(se) != 0) goto exit_session;
        if (fuse_session_mount(se, opts.mountpoint) != 0) goto exit_signals;

        // Put process in background if needed
        fuse_daemonize(opts.foreground);

        // Start the multi-threaded event loop
        config.clone_fd = opts.clone_fd;
        config.max_idle_threads = opts.max_idle_threads;

        ret = fuse_session_loop_mt(se, &config);

        // Cleanup on exit
        fuse_session_unmount(se);

        exit_signals:
            fuse_remove_signal_handlers(se);
        exit_session:
            fuse_session_destroy(se);
        exit_cleanup:
            free(opts.mountpoint);
            fuse_opt_free_args(&args);

        return ret ? 1 : 0;
}