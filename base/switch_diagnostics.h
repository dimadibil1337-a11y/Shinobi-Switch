#pragma once
// Sparse, durable diagnostics. The SD file is owned by this writer alone:
// separate stdout/stderr append descriptors don't provide dependable offsets
// on libnx, and redirecting hot guest logs causes repeated SD I/O stalls.
#if defined(PLATFORM_SWITCH)
#include <cstdio>
#include <cstdarg>
#include <mutex>
#include <unistd.h>
namespace switch_diag
{
inline constexpr char Path[] = "sdmc:/switch/Shinobi/boot.log";
inline std::mutex mutex;
inline unsigned count = 0;
inline void reset() noexcept
{
    std::lock_guard<std::mutex> lock(mutex);
    count = 0;
    if (std::FILE *file = std::fopen(Path, "w"))
    {
        std::fflush(file);
        ::fsync(::fileno(file));
        std::fclose(file);
    }
}
inline void event(const char *format, ...) noexcept
{
    std::lock_guard<std::mutex> lock(mutex);
    // Keep unexpected loops from turning diagnostics into the performance bug.
    if (count >= 512) return;
    if (std::FILE *file = std::fopen(Path, "a"))
    {
        ++count;
        std::fprintf(file, "[%03u] ", count);
        va_list args;
        va_start(args, format);
        std::vfprintf(file, format, args);
        va_end(args);
        std::fputc('\n', file);
        std::fflush(file);
        ::fsync(::fileno(file));
        std::fclose(file);
    }
}
}
#else
namespace switch_diag
{
inline void reset() noexcept {}
inline void event(const char *, ...) noexcept {}
}
#endif
