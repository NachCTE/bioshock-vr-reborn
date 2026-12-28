#pragma once
#include <cstdint>

namespace bvr::b1r {

// Decides whether command.txt holds something to run. Times are FILETIME values as integers.
struct CommandFileGate {
    uint64_t lastWritten = 0;

    // A file left from an earlier run is not for this game. The first poll comes seconds after the
    // start, so the file is compared with the start itself: a command sent in between still runs.
    bool take(uint64_t written, uint64_t gameStarted) {
        if (written == lastWritten) return false;
        lastWritten = written;
        return written >= gameStarted;
    }
};

} // namespace bvr::b1r
