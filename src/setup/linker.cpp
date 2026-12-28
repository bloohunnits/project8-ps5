// LLD (LLVM 18) as a function, after dread-ps5's compile.cpp (GPL-3.0, Copyright its authors). SPDX-License-Identifier: GPL-3.0-or-later
#include "linker.h"

#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/Driver.h"
#include "llvm/Support/Memory.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

LLD_HAS_DRIVER(elf)

#ifdef __PROSPERO__
// LLVM's thread number needs no setting up, so no file has this function; callers ask whether it is there before they call it. The PS5's
// loader must not be asked for it.
extern "C" void nothing_to_set_up(void) __asm__("_ZTHN4llvm8parallel11threadIndexE");
extern "C" void nothing_to_set_up(void) {}

// The whole output lies in memory before it is written. LLVM takes that from mmap, which has less than 1 GB for an app and the thread
// stacks; the heap has the PS5's large memory. These two stand in for LLVM's own (Memory.cpp, which is then left out).
llvm::sys::MemoryBlock llvm::sys::Memory::allocateMappedMemory(size_t size, const MemoryBlock *, unsigned, std::error_code &error) {
    void *p = nullptr;
    size = (size + 0xffff) & ~(size_t)0xffff;
    if (posix_memalign(&p, 0x10000, size)) {
        error = std::make_error_code(std::errc::not_enough_memory);
        return MemoryBlock();
    }
    memset(p, 0, size);
    error = std::error_code();
    MemoryBlock made(p, size);
    return made;
}
std::error_code llvm::sys::Memory::releaseMappedMemory(MemoryBlock &block) {
    free(block.base());
    block = MemoryBlock();
    return std::error_code();
}
#endif

namespace {
// Passes messages on at once: after a fatal one there is no later.
class Messages : public llvm::raw_ostream {
    void (*say)(const char *);
    uint64_t written = 0;
    void write_impl(const char *text, size_t size) override {
        written += size;
        say(std::string(text, size).c_str());
    }
    uint64_t current_pos() const override { return written; }

public:
    explicit Messages(void (*to)(const char *)) : say(to) { SetBufferSize(4096); }
    ~Messages() override { flush(); }
};
}  // namespace

int linker_run(const char *const *args, int count, void (*say)(const char *text)) {
    // An app may not map a file, not even its own output.
    std::vector<const char *> all{"ld.lld", "--no-mmap-output-file"};
    all.insert(all.end(), args, args + count);
    Messages messages(say);
    const bool ok = lld::elf::link(all, messages, messages, /*exitEarly=*/false, /*disableOutput=*/false);
    lld::CommonLinkerContext::destroy();
    return ok;
}
