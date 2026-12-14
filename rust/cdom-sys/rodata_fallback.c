/* For a linker older than LLVM 23's wasm-ld, which does not define these (build.rs, CDOM_SYS_RODATA). One address
 * for both: an empty range, so cd_tmpz never takes a pointer for read-only data and reads every string on use. */
const char __rodata_start[1] = {0};
extern const char __rodata_end[1] __attribute__((alias("__rodata_start")));
