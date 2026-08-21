# FUSE Passthrough Filesystem
This project implements a FUSE (Filesystem in Userspace) passthrough backend, serving as a building block for a more complex filesystem, as well as a testbed for learning more about low-level programming and filesystem design.

This basic implementation forwards filesystem operations to the underlying host filesystem, allowing you to mount a directory and access its contents through FUSE. More importantly, it also includes a virtual node registry for managing virtual directories and files, which can be used to implement custom filesystem features.