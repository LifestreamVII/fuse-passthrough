## Original Implementation — Unprotected Reads

The original implementation of the inode-to-path mapping used a `std::unordered_map` to store the mapping from inode numbers to file paths. This map was accessed by multiple threads without any synchronization and is read without the lock (`fuse_session_loop_mt` allows multiple threads to call into the FUSE callbacks)

`get_or_assign_inode` takes `state_mutex`, but the reads do not and all touch `inode_to_path[ino]` with no lock held.
In other words, the reads are unprotected. This is a classic race condition. The map is being read while another thread may be writing to it, which can lead to undefined behavior.

## The Bug — Why Unprotected Reads Are Dangerous

First, the elaboration on why this matters:
`std::unordered_map` stores its data in an internal array of "buckets." When you insert a new entry and the map gets too full (past its load factor), it rehashes: it allocates a bigger bucket array, moves everything into it, then frees the old one.

If another thread is mid-read — walking through bucket memory to find `inode_to_path[ino]` — while a write thread frees the old array during rehash, that reader is now dereferencing freed memory. That's use-after-free, which is undefined behaviour. It doesn't crash immediately — it corrupts silently and blows up later as a mysterious segfault with a nonsensical stack trace. Exactly the kind of bug that takes days to diagnose.

The reason it's rare: three conditions must align simultaneously — a new inode being assigned (write), the map being at its load factor threshold (triggering rehash), and another thread actively reading. Rare, but guaranteed to happen eventually under load.

## The Fix — std::shared_mutex

A plain `std::mutex` would work but is too blunt: it serialises reads that could safely run concurrently. The right tool is a readers-writer lock — `std::shared_mutex` (C++17):

    • Multiple threads can hold a shared (read) lock simultaneously — safe because nobody is modifying the map
    • Only one thread can hold an exclusive (write) lock — blocks all readers and other writers

In relevant files, swap the mutex type and add the include `<shared_mutex>`.
In `get_or_assign_inode`, acquire a `std::unique_lock<std::shared_mutex>` (exclusive) for writes. In every read, acquire a `std::shared_lock<std::shared_mutex>` (shared) for reads. :

```cpp
fuse_ino_t get_or_assign_inode(const std::string& path) {
         std::unique_lock<std::shared_mutex> lock(state_mutex);  // exclusive write lock
         fuse_ino_t id = next_inode_id++;
         inode_to_path[id] = path;
         return id;
}
```

for reads, e.g., in `passthrough_lookup`:

```cpp
std::string path;
{
    std::shared_lock<std::shared_mutex> lock(state_mutex);  // shared read lock
    path = inode_to_path.at(ino);   // read-only, throws if missing
}
// use `path` freely here — lock is already released
```

The {} block is intentional: it limits the lock's lifetime to just the map access. The rest of the callback (the lstat, open, pread, etc.) runs without holding the lock, so other threads aren't blocked waiting during slow I/O.

### passthrough.cpp: protect every read, and stop using operator[]

There is a second hidden bug here: `inode_to_path[ino]` uses `operator[]`, which inserts a default value if ino doesn't exist. That's a write, not a read — so it's wrong to protect it with a shared lock. Replace it everywhere with `.at(ino)`, which is a true read-only operation (throws `std::out_of_range` if missing, which you can handle):

### The pattern to follow in every callback:

1. Acquire shared lock
2. Copy the value out while holding it
3. Release the lock immediately
4. Use the copied value for the rest of the callback

See above for the example in `passthrough_lookup`, this pattern must be applied to every function in passthrough.cpp that reads from inode_to_path.

### virtual_registry.h/.cpp: same treatment
`ino_to_node` and `name_to_ino` in `VirtualRegistry` have the same problem — they're written in register_node and read in `get_node`/`get_inode` with no lock. Add a `std::shared_mutex` as a private member and apply the same read/write lock pattern there.