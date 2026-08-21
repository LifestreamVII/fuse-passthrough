#include "state.h" // Global shared state for the filesystem
#include "passthrough.h" // For passthrough operations
#include <cstdlib>
#include <iostream>

static struct fuse_lowlevel_ops smartfs_ops = {};

int main(int argc, char *argv[]) {
        struct fuse_args args = FUSE_ARGS_INIT(argc, argv);
        struct fuse_cmdline_opts opts = {};
        struct fuse_session *se;
        struct fuse_loop_config config = {};
        int ret = -1;

        // Map custom operations to the FUSE callbacks
        smartfs_ops.lookup = &passthrough_lookup;
        smartfs_ops.getattr = &passthrough_getattr;
        smartfs_ops.readdir = passthrough_readdir;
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