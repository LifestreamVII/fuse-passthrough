#define FUSE_USE_VERSION 34

#include <fuse_lowlevel.h>
#include <sys/stat.h>
#include <cerrno>
#include <cstdlib>
#include <iostream>
#include <string>
#include <unordered_map>
#include <mutex>
#include <dirent.h>
#include <fcntl.h>   // For open()
#include <unistd.h>  // For pread() and close()

// The real folder on your hard drive that we are mirroring
const std::string BACKING_DIR = "/tmp/smartfs";

// Our dictionary: maps an Inode ID (number) to a Real Path (string)
std::unordered_map<fuse_ino_t, std::string> inode_to_path;
fuse_ino_t next_inode_id = 2; // ID 1 is always reserved for the Root Folder
std::mutex state_mutex;       // To protect our dictionary in a multi-threaded loop

// Helper function to assign a new ID to a path we discover
fuse_ino_t get_or_assign_inode(const std::string& path) {
    std::lock_guard<std::mutex> lock(state_mutex);
    fuse_ino_t id = next_inode_id++;
    inode_to_path[id] = path;
    return id;
}

// Open callback: open and save the fd (descriptor) in fi->fh for later use in read/write operations
static void smartfs_ll_open(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
    // Get the real folder path
    std::string path = inode_to_path[ino];
    int fd = open(path.c_str(), fi->flags);
    if (fd == -1) {
        // Return an error if we can't open the file
        fuse_reply_err(req, errno);
        return;
    }

    // fi->fh (File Handle) is a special variable FUSE gives us to store whatever we want.
    fi->fh = fd;
    // Reply to the OS that the file was opened successfully
    fuse_reply_open(req, fi);
}

// Read Callback: read bytes starting at Z offset for file ID X"
static void smartfs_ll_read(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
    // Get the file descriptor we saved in the open callback
    int fd = fi->fh;

    char *buf = (char *)malloc(size);
    if (buf == nullptr) {
        // Return an error if we can't allocate memory
        fuse_reply_err(req, ENOMEM);
        return;
    }

    // Read from the real file on disk
    ssize_t res = pread(fd, buf, size, off);
    if (res == -1) {
        // Return an error if we can't read the file
        free(buf);
        fuse_reply_err(req, errno);
        return;
    }

    // Reply to the OS with the bytes we read
    fuse_reply_buf(req, buf, res);
    free(buf);
}

static void smartfs_ll_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
    // Close the file descriptor we saved in the open callback
    close(fi->fh);
    // Reply to the OS that the file was closed successfully
    fuse_reply_err(req, 0);
}

// Readdir Callback: inside folder, what files are there"
static void smartfs_ll_readdir(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
    // Get the real folder path
    std::string path = inode_to_path[ino];

    // Open the real folder
    DIR *dp = opendir(path.c_str());
    if (dp == nullptr) {
        fuse_reply_err(req, ENOENT);
        return;
    }

    // Create a buffer to hold the directory entries
    char *buf = (char *)malloc(size);
    if (buf == nullptr) {
        // Return an error if we can't allocate memory
        closedir(dp);
        fuse_reply_err(req, ENOMEM);
        return;
    }

    // Jump to the offset requested by the OS
    seekdir(dp, off);

    struct dirent *entry;
    size_t buf_used = 0;
    while ((entry = readdir(dp)) != nullptr) {
        struct stat stbuf = {};
        stbuf.st_ino = entry->d_ino;
        stbuf.st_mode = entry->d_type << 12; // Convert d_type to st_mode
        // Get the next offset for the next iteration
        off_t next_off = telldir(dp);
        size_t entry_size = fuse_add_direntry(req, buf + buf_used, size - buf_used, entry->d_name, &stbuf, next_off);
        if (buf_used + entry_size > size) {
            // Not enough space in the buffer, break and return what we have
            break;
        }
        buf_used += entry_size;
    }

    // Close the directory
    closedir(dp);

    // Return the buffer back to the OS with the directory entries
    fuse_reply_buf(req, buf, buf_used);
    free(buf);
}

// Lookup Callback: inside parent folder, look for file *name*"
static void smartfs_ll_lookup(fuse_req_t req, fuse_ino_t parent, const char *name) {
    // Translate the parent inode to a real path
    std::string parent_path = inode_to_path[parent];

    // Construct the full path of the requested file/directory
    std::string full_path = parent_path + "/" + name;

    struct stat stbuf = {};

    // Check if the file/directory exists in our backing store
    if (lstat(full_path.c_str(), &stbuf) == -1) {
        fuse_reply_err(req, ENOENT); // Not found
        return;
    }

    // Exists. Assign a new inode ID for this file/directory
    fuse_ino_t new_inode = get_or_assign_inode(full_path);
    fuse_entry_param e = {};
    e.ino = new_inode;
    e.attr = stbuf; // Fill in the attributes from the real file
    fuse_reply_entry(req, &e);
}

static void smartfs_ll_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
    // Translate the ID back to a string path
    std::string path = inode_to_path[ino];

    struct stat stbuf = {};

    if (lstat(path.c_str(), &stbuf) == -1) {
        fuse_reply_err(req, ENOENT); // Not found
        return;
    } else {
        fuse_reply_attr(req, &stbuf, 1.0); // Reply with the attributes of the file/directory
    }
                                        
    // // FUSE_ROOT_ID represents the folder where we mount our filesystem   
    // if (ino == FUSE_ROOT_ID) {
    //     stbuf.st_mode = S_IFDIR | 0755; // It's a directory, readable/executable                    
    //     stbuf.st_nlink = 2;
    //     fuse_reply_attr(req, &stbuf, 1.0); // Reply with the attributes of the root directory
    // } else {
    //     // For any other inode, return ENOENT
    //     fuse_reply_err(req, ENOENT);
    // }
}

static struct fuse_lowlevel_ops smartfs_ops = {};

int main(int argc, char *argv[]) {
        struct fuse_args args = FUSE_ARGS_INIT(argc, argv);
        struct fuse_cmdline_opts opts = {};
        struct fuse_session *se;
        struct fuse_loop_config config = {};
        int ret = -1;

        // Map custom operations to the FUSE callbacks
        smartfs_ops.lookup = &smartfs_ll_lookup;
        smartfs_ops.getattr = &smartfs_ll_getattr;
        smartfs_ops.readdir = smartfs_ll_readdir;
        smartfs_ops.open = &smartfs_ll_open;
        smartfs_ops.read = &smartfs_ll_read;
        smartfs_ops.release = &smartfs_ll_release;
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