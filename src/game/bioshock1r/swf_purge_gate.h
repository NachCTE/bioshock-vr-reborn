#pragma once
// Which thread may delete the Flash renderer's unused textures. Pure, so tools\tests\swf-purge-tests.cpp covers it.
//
// The list of those textures has no lock. The game thread adds to it while it loads a movie, and the loading screen's
// thread draws at the same time: a delete from there can free one texture twice (ENGINE_NOTES, "The crash while a
// save loads"). So the loading screen's thread leaves the list alone, and the next draw from any other thread
// deletes what has gathered.
#include <atomic>
#include <cstdint>

namespace bvr::b1r::swf_purge {

class LoadingThread {
public:
    void enter(uint32_t threadId) { id_.store(threadId, std::memory_order_release); }

    // The next loading screen may have started before this one returns: only its own id is cleared.
    void leave(uint32_t threadId) { id_.compare_exchange_strong(threadId, 0, std::memory_order_acq_rel); }

    bool may_purge(uint32_t threadId) const { return id_.load(std::memory_order_acquire) != threadId; }

private:
    std::atomic<uint32_t> id_{0};
};

} // namespace bvr::b1r::swf_purge
