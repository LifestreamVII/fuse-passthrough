#include "passthrough.h"
#include <dirent.h>
#include <sys/stat.h>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

// Open callback: open and save the fd (descriptor) in fi->fh for later use in read/write operations
void passthrough_open(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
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
void passthrough_read(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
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

void passthrough_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
    // Close the file descriptor we saved in the open callback
    close(fi->fh);
    // Reply to the OS that the file was closed successfully
    fuse_reply_err(req, 0);
}

// Readdir Callback: inside folder, what files are there"
void passthrough_readdir(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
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
void passthrough_lookup(fuse_req_t req, fuse_ino_t parent, const char *name) {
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

void passthrough_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
    // Translate the ID back to a string path
    std::string path = inode_to_path[ino];

    struct stat stbuf = {};

    if (lstat(path.c_str(), &stbuf) == -1) {
        fuse_reply_err(req, ENOENT); // Not found
        return;
    } else {
        fuse_reply_attr(req, &stbuf, 1.0); // Reply with the attributes of the file/directory
    }
}