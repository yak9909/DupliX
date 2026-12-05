#pragma once
// Whether an editor write replaces the one still queued (dx2_editor.cpp Commit): a drag's writes to the same effect
// collapse into the last one, so AE gets one undo step and one refresh per idle call, not one per mouse move.
// Kept free of AE types so tests/unit can check it.
#include <cstdint>

namespace ed {

struct QueuedWriteKey {
    uint64_t drag = 0;       // the drag the write belongs to (0: not a drag)
    bool live = false;       // written while the drag still moves
    uint64_t origin = 0;     // the effect (EffectTarget::origin)
    uint64_t instance = 0;   // the copy of its sequence data the command came from
};

inline bool ReplacesQueuedWrite(const QueuedWriteKey& queued, const QueuedWriteKey& next)
{
    return next.drag && queued.drag == next.drag && queued.live && queued.origin == next.origin;
}

}  // namespace ed
