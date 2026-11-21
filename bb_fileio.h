#pragma once
// Buffered sequential reads for asset banks.
//
// libcglue maps read()/lseek() straight onto sceIoRead()/sceIoLseek(), and
// libstdc++'s tellg() is an lseek. The banks are streams of many tiny records
// (header ints, ~1 KB payloads), so the default small stdio buffer turns every
// record into several kernel I/O calls. A 64 KB read buffer collapses those
// into one call per 64 KB; payloads larger than the buffer are still read
// directly into the destination.
#include <cstddef>
#include <fstream>
#include <vector>

// `buffer` must outlive `f` (declare it first). Call with `f` not yet open.
inline bool BBOpenBufferedRead(std::ifstream& f, std::vector<char>& buffer,
                               const char* path,
                               std::size_t bufferBytes = 64 * 1024) {
    try {
        buffer.resize(bufferBytes);
    } catch (...) {
        buffer.clear();
    }
    if (!buffer.empty())
        f.rdbuf()->pubsetbuf(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    f.open(path, std::ios::binary);
    return f.good();
}
