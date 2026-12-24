// Domain: test-support
#pragma once
// Process-scoped temporary file names without relying on transitive POSIX headers.
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace odeum_test {
inline int process_id() {
#ifdef _WIN32
    return ::_getpid();
#else
    return static_cast<int>(::getpid());
#endif
}
}
