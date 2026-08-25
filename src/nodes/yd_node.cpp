#include "nodes/yd_node.h"
#include <sys/stat.h> // for lstat, struct stat
#include <dirent.h> // opendir, readdir, closedir
#include <ctime> // for std::time_t, std::tm, std::localtime
#include <iostream>

bool YDNode::wasModifiedYesterday(const std::string& path) {
    // Call lstat to get file metadata
    struct stat file_stat = {};
    if (lstat(path.c_str(), &file_stat) == -1) {
        // If lstat fails, we can't determine the mtime
        return false;
    }
    // Get current time minus 24 hours (86400 seconds) for yesterday
    std::time_t now = std::time(nullptr);
    std::time_t yesterday_time = now - 86400;
    std::tm file_tm = {};
    std::tm yes_tm  = {};
    localtime_r(&file_stat.st_mtime, &file_tm);
    localtime_r(&yesterday_time, &yes_tm);

    // Check if the file was modified yesterday
    return file_tm.tm_year == yes_tm.tm_year &&
           file_tm.tm_mon  == yes_tm.tm_mon  &&
           file_tm.tm_mday == yes_tm.tm_mday;
};

void YDNode::getattr(fuse_req_t req) {
    struct stat stbuf = {};
    stbuf.st_mode = S_IFDIR | 0555; // Default to directory with read/execute permissions
    stbuf.st_nlink = 2; // Default link count for a directory
    fuse_reply_attr(req, &stbuf, 1.0); // 1.0 seconds cache timeout
};

void YDNode::readdir(fuse_req_t req, size_t size, off_t off) {
    std::string path = BACKING_DIR;
    DIR *dp = opendir(path.c_str());
    if (dp == nullptr) {
        fuse_reply_err(req, ENOENT);
        return;
    }
    char *buf = (char *)malloc(size);
    if (buf == nullptr) {
        closedir(dp);
        fuse_reply_err(req, ENOMEM);
        return;
    }
    seekdir(dp, off);
    struct dirent *entry;
    size_t buf_used = 0;
    while ((entry = ::readdir(dp)) != nullptr) {
        struct stat stbuf = {};
        std::string entry_path = path + "/" + entry->d_name;
        if (std::string(entry->d_name) == "." || std::string(entry->d_name) == "..") {
            continue; // Skip current and parent directory entries
        }
        bool modified_yd = wasModifiedYesterday(entry_path);
        if (!modified_yd) {
            continue; // Skip files not modified yesterday
        }
        stbuf.st_ino = entry->d_ino;
        stbuf.st_mode = entry->d_type << 12; // Convert d_type to st_mode
        off_t next_off = telldir(dp);
        size_t entry_size = fuse_add_direntry(req, buf + buf_used, size - buf_used, entry->d_name, &stbuf, next_off);
        if (buf_used + entry_size > size) {
            // Not enough space in the buffer, break and return what we have
            break;
        }
        buf_used += entry_size;
    };

    // Close the directory
    closedir(dp);

    // Return the buffer back to the OS with the directory entries
    fuse_reply_buf(req, buf, buf_used);
    free(buf);
};

void YDNode::lookup(fuse_req_t req, const char *name) {
    std::string path = BACKING_DIR + "/" + name;
    struct stat stbuf = {};
    if (lstat(path.c_str(), &stbuf) == -1) {
        fuse_reply_err(req, ENOENT); // Not found
        return;
    };
    bool modified_yd = wasModifiedYesterday(path);
    if (!modified_yd) {
        fuse_reply_err(req, ENOENT); // Not found
        return;
    }
    fuse_entry_param e = {};
    e.ino = get_or_assign_inode(path); // Ensure the inode is assigned for this path
    e.attr = stbuf;
    e.attr_timeout = 1.0; // 1 second cache timeout for attributes
    e.entry_timeout = 1.0; // 1 second cache timeout for the entry
    fuse_reply_entry(req, &e);
};