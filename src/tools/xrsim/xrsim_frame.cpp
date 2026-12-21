// bvr_xrsim32: frame pacing, the per-frame snapshot, xrLocateViews, and the
// xrEndFrame layer capture.
//
// Parts adapted from phunkaeg/xr-sim (MIT License, Copyright (c) 2026 xr-sim contributors),
// a fork of this simulator: the frame call-order checks and the per-frame snapshot history (issue #166).
//
// Threading, as the mod actually calls us (openxr_runtime.cpp):
//   xrWaitFrame   - the mod's dedicated pace thread, or the present thread when
//                   `vrpace thread off`
//   xrBeginFrame  - always the present thread, possibly long after its wait
//   xrEndFrame    - the present thread, sometimes on the NEXT present, sometimes
//                   never for a frame the mod deliberately holds open
// So nothing here may assume same-thread ordering, and no lock is held across a
// block. THE invariant:
//
//   NO WAIT IN THE SIM IS EVER UNBOUNDED.
//
// That is what makes step mode safe. The mod's present thread already abandons
// a pace wait after 200 ms (kPaceDeadlineFocusedMs), so an agent that walks away
// mid-step gates XR submission only - the game keeps running.

#include "xrsim_internal.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>

namespace xrsim {

FrameGate g_gate;

namespace {

std::mutex g_snapMutex;
FrameSnapshot g_snapshot;
FrameSnapshot g_history[8];   // the last waits, for snapshot_at
uint32_t g_historyNext = 0;
FrameSnapshot g_begun;        // the frame xrBeginFrame opened, for xrEndFrame

std::mutex g_paceMutex;
std::condition_variable g_paceCv;
uint64_t g_frameIndex = 0;
XrTime g_nextDisplay = 0;
bool g_paceAbort = false;
uint64_t g_paceRevision = 0;   // bumped by pacing_wake, so a parked wait re-evaluates

// The LOCAL space origin in the sim's world frame. `recenter` moves it onto the
// current head pose, which is what a real runtime does.
Pose g_localOrigin = pose_identity();

// VDXR moves LOCAL onto the head a moment after the session runs: measured 0.3-0.8 s
// after the first frame on a Quest 3, with a change event for LOCAL and STAGE (issue #190).
// Until then LOCAL is wherever the runtime left it. The sim anchors this long after FOCUSED.
constexpr XrDuration kVdxrAnchorDelay = 300000000;   // 300 ms
std::atomic<bool> g_anchorPending{false};
XrTime g_focusedAt = 0;   // wait thread only

// How far past the newest wait (or before the oldest) a locate extrapolates: the
// prediction limit of a real runtime, which stops predicting beyond about this.
constexpr XrDuration kPredictHorizon = 100000000;   // 100 ms

XrDuration period_ns() {
    const double hz = (g.pacing.hz > 1.0) ? g.pacing.hz : 1.0;
    return static_cast<XrDuration>(1000000000.0 / hz);
}

// Build every world pose this frame will be answered from, once.
void compose_snapshot(FrameSnapshot& snap, const Rig& rig) {
    snap.rig = rig;
    snap.localOrigin = g_localOrigin;
    snap.headWorld = rig.head;

    // Last line of defence on the optics. A zero-extent fov produces a degenerate
    // projection: xrLocateViews hands the mod nonsense and every capture comes
    // back black, which reads as a mod bug rather than a sim one. Repair and say
    // so, once, rather than silently rendering nothing.
    for (int e = 0; e < 2; ++e) {
        if (!fov_is_degenerate(snap.rig.fov[e])) continue;
        XRSIM_LOG_ONCE("xrsim: eye %d had a zero-extent fov - restoring the Quest 3 default", e);
        Rig fresh;
        rig_defaults(fresh);
        snap.rig.fov[0] = fresh.fov[0];
        snap.rig.fov[1] = fresh.fov[1];
        break;
    }

    for (int h = 0; h < 2; ++h) {
        if (rig.handFollowsHead[h]) {
            // Parked relative to the head, so a hand stays in frame while the
            // agent sweeps the view. Orientation tracks the head, which makes
            // "point where I look" the default and keeps aim tests simple.
            Pose grip;
            grip.q = snap.headWorld.q;
            grip.p = v3_add(snap.headWorld.p, quat_rotate(snap.headWorld.q, rig.handOffset[h]));
            snap.gripWorld[h] = grip;
        } else {
            snap.gripWorld[h] = rig.grip[h];
        }

        // The aim pose runs along the pointing direction; the grip pose runs
        // along the controller handle. On Touch those differ by tens of degrees
        // (ENGINE_NOTES, M6), so the sim applies the same trim rather than
        // handing the mod two identical poses it could never tell apart.
        const Quat trim = quat_from_ypr(deg2rad(rig.aimTrimYaw[h]),
                                        deg2rad(rig.aimTrimPitch[h]), 0.0f);
        Pose aim = snap.gripWorld[h];
        aim.q = quat_norm(quat_mul(aim.q, trim));
        snap.aimWorld[h] = aim;
    }
    snap.state = current_session_state();
}

} // namespace

const FrameSnapshot& snapshot() { return g_snapshot; }

void snapshot_copy(FrameSnapshot& out) {
    std::lock_guard<std::mutex> lock(g_snapMutex);
    out = g_snapshot;
}

void snapshot_at(XrTime displayTime, FrameSnapshot& out) {
    std::lock_guard<std::mutex> lock(g_snapMutex);
    // Valid waits, oldest first (the ring is not in order once it wraps).
    const FrameSnapshot* h[8];
    int n = 0;
    for (const FrameSnapshot& s : g_history) {
        if (s.index == 0) continue;
        if (s.displayTime == displayTime) { out = s; return; }   // exact: bit-for-bit
        h[n++] = &s;
    }
    if (n < 2 || displayTime <= 0) { out = g_snapshot; return; }
    std::sort(h, h + n, [](const FrameSnapshot* a, const FrameSnapshot* b) {
        return a->displayTime < b->displayTime;
    });

    // Between two waits: interpolate. Outside them: extrapolate the motion of the two
    // nearest, as a real runtime predicts, capped at kPredictHorizon past the newest
    // wait (or before the oldest) so a stale time never flings the head away.
    int lo = 0;
    while (lo < n - 2 && h[lo + 1]->displayTime < displayTime) ++lo;
    const FrameSnapshot& a = *h[lo];
    const FrameSnapshot& b = *h[lo + 1];
    if (b.displayTime == a.displayTime) { out = b; return; }   // no motion to measure
    const XrTime t = std::clamp<XrTime>(displayTime, h[0]->displayTime - kPredictHorizon,
                                        h[n - 1]->displayTime + kPredictHorizon);
    const float f = static_cast<float>(static_cast<double>(t - a.displayTime) /
                                       static_cast<double>(b.displayTime - a.displayTime));
    out = (t > b.displayTime) ? b : (t < a.displayTime ? a : (f < 0.5f ? a : b));
    out.displayTime = t;
    out.headWorld = pose_lerp(a.headWorld, b.headWorld, f);
    for (int i = 0; i < 2; ++i) {
        out.gripWorld[i] = pose_lerp(a.gripWorld[i], b.gripWorld[i], f);
        out.aimWorld[i] = pose_lerp(a.aimWorld[i], b.aimWorld[i], f);
    }
}

const Rig& committed_rig() { return g_snapshot.rig; }

// The single write of the rig, from the control channel's commit point.
void snapshot_set_rig(const Rig& rig) {
    std::lock_guard<std::mutex> lock(g_snapMutex);
    g_snapshot.rig = rig;
}

void frame_session_begun() {
    g_anchorPending = !steamvr_profile();
}

void recenter_local_space() {
    if (steamvr_profile()) {
        // The shim's LOCAL is SteamVR's standing space (ovrshim_main.cpp), which a
        // recenter does not move, and the shim queues no change event.
        XRSIM_LOG("xrsim: recenter ignored - the SteamVR shim's LOCAL is the standing space");
        return;
    }
    std::lock_guard<std::mutex> lock(g_snapMutex);
    // Yaw and position only. Carrying pitch/roll into the origin would tilt the
    // whole world, which no runtime's recenter does.
    float yaw, pitch, roll;
    quat_to_ypr(g_snapshot.headWorld.q, yaw, pitch, roll);
    g_localOrigin.q = quat_from_ypr(yaw, 0.0f, 0.0f);
    g_localOrigin.p = g_snapshot.headWorld.p;
    XRSIM_LOG("xrsim: recentered LOCAL onto the head (yaw %.1f deg, y %.2f m)", rad2deg(yaw),
              g_localOrigin.p.y);

    // VDXR 1.1.0 on a Quest 3 (issue #190): every recenter queues a change for LOCAL
    // and one for STAGE, each with poseValid false and an identity pose, so the event
    // does not say where the origin went.
    for (XrReferenceSpaceType type : {XR_REFERENCE_SPACE_TYPE_LOCAL, XR_REFERENCE_SPACE_TYPE_STAGE}) {
        XrEventDataBuffer buf{};
        auto* ev = reinterpret_cast<XrEventDataReferenceSpaceChangePending*>(&buf);
        ev->type = XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING;
        ev->referenceSpaceType = type;
        ev->changeTime = now_xr_time();
        ev->poseValid = XR_FALSE;
        ev->poseInPreviousSpace = to_xr(pose_identity());
        queue_event(buf);
    }
}

void pacing_grant(uint32_t frames) {
    {
        std::lock_guard<std::mutex> lock(g_paceMutex);
        g.pacing.credits += frames;
    }
    g_paceCv.notify_all();
}

// Wake any waiter so it re-evaluates. This is for CONFIG changes (a new pace
// mode, a new refresh rate) and must NOT signal an error.
//
// Conflating the two produced a self-sustaining teardown loop: `pace step` set
// an abort flag, xrWaitFrame returned SESSION_LOST, the mod tore the session
// down, teardown called this again, and the next session died the same way at
// birth - forever. Waking and aborting are different things.
void pacing_wake() {
    {
        std::lock_guard<std::mutex> lock(g_paceMutex);
        ++g_paceRevision;
    }
    g_paceCv.notify_all();
}

// Abort an in-flight wait because the session is going away. Scoped to one
// session: cleared at create, so it can never leak into the next one.
void pacing_abort() {
    {
        std::lock_guard<std::mutex> lock(g_paceMutex);
        g_paceAbort = true;
    }
    g_paceCv.notify_all();
}

void pacing_reset_for_new_session() {
    std::lock_guard<std::mutex> lock(g_paceMutex);
    g_paceAbort = false;
    g_nextDisplay = 0;
    g_gate.waitPending.store(false);
}

// ---------------------------------------------------------------------------
// xrWaitFrame - the pacing core and the commit point
// ---------------------------------------------------------------------------

static XrResult impl_WaitFrame(XrSession session, const XrFrameWaitInfo*,
                               XrFrameState* state) noexcept {
    if (!session_valid(session)) return XR_ERROR_HANDLE_INVALID;
    if (!state) return XR_ERROR_VALIDATION_FAILURE;

    session_pump_state();
    if (!session_is_running()) return XR_ERROR_SESSION_NOT_RUNNING;

    if (g.hazards.waitFail > 0) {
        --g.hazards.waitFail;
        XRSIM_LOG("xrsim: hazard - xrWaitFrame returning SESSION_LOST on purpose");
        return XR_ERROR_SESSION_LOST;
    }

    // `idle on <ms>` stands in for a headset that has gone to sleep. Bounded by
    // idleMaxMs, because an unbounded stall on the present thread wedged this
    // project's game twice in the field and a test tool must not be able to
    // repeat that.
    if (g.pacing.idleBlockMs > 0) {
        const uint32_t ms = (g.pacing.idleBlockMs > g.pacing.idleMaxMs) ? g.pacing.idleMaxMs
                                                                       : g.pacing.idleBlockMs;
        std::unique_lock<std::mutex> lock(g_paceMutex);
        g_paceCv.wait_for(lock, std::chrono::milliseconds(ms), [] { return g_paceAbort; });
    }

    // `pace free`, `step off` or a new rate (pacing_wake) re-evaluate a parked
    // wait at once instead of leaving it to its old timeout.
    XrDuration period = period_ns();
    for (bool again = true; again;) {
        again = false;
        period = period_ns();
        std::unique_lock<std::mutex> lock(g_paceMutex);
        const uint64_t rev = g_paceRevision;
        const auto changed = [&] { return g_paceAbort || g_paceRevision != rev; };

        switch (g.pacing.mode) {
        case PaceMode::Turbo:
            break;
        case PaceMode::Step: {
            if (g.pacing.credits == 0) {
                const uint32_t timeout = g.pacing.starveMs ? g.pacing.starveMs : kStepStarveMsDefault;
                const bool got = g_paceCv.wait_for(lock, std::chrono::milliseconds(timeout),
                                                   [&] { return g.pacing.credits > 0 || changed(); });
                if (!g_paceAbort && g.pacing.credits == 0 && g_paceRevision != rev) {
                    again = true;
                    break;
                }
                if (!got && !g_paceAbort) {
                    if (g.pacing.starveAdvance) {
                        // The walk-away guarantee. An agent that stops sending steps
                        // leaves a slow game, never a hung one.
                        XRSIM_LOG("xrsim: STEP starved for %u ms - granting one frame "
                                  "(step onstarve hold to disable)", timeout);
                        g.pacing.credits = 1;
                    } else {
                        return XR_ERROR_SESSION_LOST;
                    }
                }
            }
            // Do NOT clear the flag here: it is cleared at session create, so every
            // waiter parked on this gate exits rather than only the first one.
            if (g_paceAbort) return XR_ERROR_SESSION_LOST;
            if (g.pacing.credits > 0) --g.pacing.credits;
            break;
        }
        case PaceMode::Free:
        default: {
            const XrTime now = now_xr_time();
            if (g_nextDisplay == 0 || g_nextDisplay < now - 10 * period) {
                g_nextDisplay = now + period; // first frame, or we fell far behind
            } else {
                const XrTime waitNs = g_nextDisplay - now;
                // Never trust a wait longer than a second. The pacing target can
                // only ever be one period ahead, so a huge waitNs means the clock
                // misbehaved (the session-38 overflow sawtooth wedged the mod's
                // pace thread here for good). A test tool must not be able to hang
                // its host: resync and carry on instead of blocking.
                if (waitNs > 1000000000LL) {
                    XRSIM_LOG("xrsim: free-mode wait computed %lld ms - clock anomaly, "
                              "resyncing the pace target instead of blocking",
                              static_cast<long long>(waitNs / 1000000));
                    g_nextDisplay = now + period;
                } else if (waitNs > 0) {
                    if (g_paceCv.wait_for(lock, std::chrono::nanoseconds(waitNs), changed)
                        && !g_paceAbort) {
                        again = true;
                        break;
                    }
                    g_nextDisplay += period;
                } else {
                    g_nextDisplay += period;
                }
            }
            break;
        }
        }
    }

    // THE COMMIT POINT. Everything the agent staged since the last frame lands
    // here, atomically, so a multi-line command file (head pose + trigger + step)
    // is one instantaneous rig change that never tears across a frame.
    // Interpolated motion is evaluated AT the display time this frame will carry,
    // so a pose and its predictedDisplayTime describe the same instant.
    control_apply_pending((g.pacing.mode == PaceMode::Free && g_nextDisplay != 0)
                              ? static_cast<double>(g_nextDisplay) * 1e-6 : now_fine_ms());

    {
        std::lock_guard<std::mutex> lock(g_snapMutex);
        g_snapshot.index = ++g_frameIndex;
        g_snapshot.displayTime = (g.pacing.mode == PaceMode::Free && g_nextDisplay != 0)
                                     ? g_nextDisplay
                                     : now_xr_time() + period;
        g_snapshot.displayPeriod = period;
        compose_snapshot(g_snapshot, g_snapshot.rig);
        g_history[g_historyNext] = g_snapshot;
        g_historyNext = (g_historyNext + 1) % (sizeof(g_history) / sizeof(g_history[0]));
        state->type = XR_TYPE_FRAME_STATE;
        state->predictedDisplayTime = g_snapshot.displayTime;
        state->predictedDisplayPeriod = period;
        // Session 54: `focus norender on` models VDXR's measured behaviour -
        // shouldRender held FALSE for the whole not-FOCUSED episode.
        state->shouldRender = session_should_render() ? XR_TRUE : XR_FALSE;
    }

    if (g_anchorPending) {
        const XrTime now = now_xr_time();
        if (current_session_state() != XR_SESSION_STATE_FOCUSED) {
            g_focusedAt = 0;
        } else if (g_focusedAt == 0) {
            g_focusedAt = now;
        } else if (now - g_focusedAt >= kVdxrAnchorDelay) {
            g_anchorPending = false;
            XRSIM_LOG("xrsim: anchoring LOCAL on the head, as VDXR does after start-up");
            recenter_local_space();
        }
    }

    g_gate.waited.fetch_add(1);
    // The spec blocks this wait until the previous one is begun; the sim never
    // blocks without a bound, so it only counts it.
    if (g_gate.waitPending.exchange(true)) g_gate.waitsNotBegun.fetch_add(1);
    control_write_state();
    return XR_SUCCESS;
}

static XrResult impl_BeginFrame(XrSession session, const XrFrameBeginInfo*) noexcept {
    if (!session_valid(session)) return XR_ERROR_HANDLE_INVALID;
    if (!session_is_running()) return XR_ERROR_SESSION_NOT_RUNNING;
    if (g.hazards.beginFail > 0) {
        --g.hazards.beginFail;
        return XR_ERROR_SESSION_LOST;
    }
    if (!g_gate.waitPending.exchange(false)) {
        g_gate.beginsWithoutWait.fetch_add(1);
        XRSIM_LOG_ONCE("xrsim: xrBeginFrame with no xrWaitFrame before it - CALL_ORDER_INVALID");
        return XR_ERROR_CALL_ORDER_INVALID;
    }
    {
        // The wait just consumed is the latest one; xrEndFrame composites with it
        // even if the next wait has already moved the snapshot on.
        std::lock_guard<std::mutex> lock(g_snapMutex);
        g_begun = g_snapshot;
    }
    g_gate.begun.fetch_add(1);
    // XR_FRAME_DISCARDED is a SUCCESS-class code, so the mod's XR_FAILED check
    // passes and it carries on - which is the correct behaviour for a second
    // begin against one wait.
    if (g_gate.open.exchange(true)) {
        g_gate.discarded.fetch_add(1);
        return XR_FRAME_DISCARDED;
    }
    return XR_SUCCESS;
}

// ---------------------------------------------------------------------------
// xrEndFrame - deep copy, then composite
// ---------------------------------------------------------------------------

static XrResult impl_EndFrame(XrSession session, const XrFrameEndInfo* info) noexcept {
    if (!session_valid(session)) return XR_ERROR_HANDLE_INVALID;
    if (!info) return XR_ERROR_VALIDATION_FAILURE;
    if (!session_is_running()) return XR_ERROR_SESSION_NOT_RUNNING;
    if (g.hazards.endFail > 0) {
        --g.hazards.endFail;
        return XR_ERROR_SESSION_LOST;
    }
    if (!g_gate.open.exchange(false)) {
        g_gate.outOfOrder.fetch_add(1);
        return XR_ERROR_CALL_ORDER_INVALID;
    }
    if (info->layerCount > kMaxLayers) return XR_ERROR_LAYER_LIMIT_EXCEEDED;
    if (info->layerCount && !info->layers) return XR_ERROR_VALIDATION_FAILURE;

    // Session 54: `focus throttle <ms>` - while the session is not FOCUSED the
    // runtime blocks xrEndFrame, exactly as VDXR was measured doing (~87 ms per
    // call at the raffle wedge). The block is inside the call, so an app that
    // runs its frame loop inline on the present thread is paced by it - the
    // game-freeze half of the wedge, reproducible on a desk.
    {
        const uint32_t throttleMs = g.focusThrottleMs;
        if (throttleMs > 0 && current_session_state() != XR_SESSION_STATE_FOCUSED)
            std::this_thread::sleep_for(std::chrono::milliseconds(throttleMs));
    }

    // The mod hands us pointers into its own STACK FRAME (openxr_runtime.cpp
    // builds `layers[]` as a local). Everything must be copied out before this
    // function returns; nothing app-owned may be read afterwards.
    SimSubmission sub;
    sub.frameIndex = g_gate.ended.load() + 1;
    sub.displayTime = info->displayTime;
    sub.blend = info->environmentBlendMode;
    sub.layerCount = 0;
    {
        std::lock_guard<std::mutex> lock(g_snapMutex);
        sub.snap = g_begun;
    }

    // A real runtime refuses a layer it cannot composite. Count it for state.json
    // and say which layer and why, so a refused frame is not a silent black one.
    const auto reject = [](uint32_t layer, XrResult r, const char* why) {
        g_gate.layersRejected.fetch_add(1);
        g_gate.lastLayerError.store(why);
        static uint32_t s_rejects = 0;
        if (++s_rejects <= 5 || (s_rejects % 300) == 0)
            XRSIM_LOG("xrsim: xrEndFrame layer %u refused (%s) - %d (occurrence %u)", layer, why,
                      static_cast<int>(r), s_rejects);
        return r;
    };

    for (uint32_t i = 0; i < info->layerCount; ++i) {
        const XrCompositionLayerBaseHeader* base = info->layers[i];
        if (!base) continue;
        SimLayer& dst = sub.layers[sub.layerCount];
        dst = SimLayer{};
        dst.type = base->type;
        dst.space = base->space;
        dst.flags = base->layerFlags;

        if (base->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION) {
            const auto* p = reinterpret_cast<const XrCompositionLayerProjection*>(base);
            if (p->viewCount != 2 || !p->views)
                return reject(i, XR_ERROR_LAYER_INVALID, "projection layer without two views");
            dst.viewCount = p->viewCount;
            for (uint32_t v = 0; v < dst.viewCount; ++v) {
                const char* why = nullptr;
                const XrResult r = swapchain_check_subimage(p->views[v].subImage, true, &why);
                if (XR_FAILED(r)) return reject(i, r, why);
                dst.views[v] = p->views[v];
            }
            // The projection shader answers a NaN or non-unit pose, or a fov
            // whose edges cross, with a silent black eye. Say so here, with
            // the value, so a black capture has a cause on the same page.
            for (uint32_t v = 0; v < dst.viewCount; ++v) {
                const XrQuaternionf& q = dst.views[v].pose.orientation;
                const XrFovf& fv = dst.views[v].fov;
                const double qn = sqrt(static_cast<double>(q.x) * q.x + static_cast<double>(q.y) * q.y +
                                       static_cast<double>(q.z) * q.z + static_cast<double>(q.w) * q.w);
                const bool poseBad = !(qn > 0.98 && qn < 1.02);   // also catches NaN
                const bool fovBad = !(fv.angleLeft < fv.angleRight && fv.angleDown < fv.angleUp &&
                                      fv.angleRight - fv.angleLeft < 3.1 && fv.angleUp - fv.angleDown < 3.1);
                if (poseBad || fovBad) {
                    static uint32_t s_badViews = 0;
                    if (++s_badViews <= 5 || (s_badViews % 300) == 0)
                        XRSIM_LOG("xrsim: xrEndFrame layer %u view %u carries a %s (pose norm %.4f, "
                                  "quat %.4f %.4f %.4f %.4f, fov l/r/u/d %.3f/%.3f/%.3f/%.3f rad) - "
                                  "that eye composites BLACK (occurrence %u)",
                                  i, v, poseBad ? "BAD POSE" : "BAD FOV", qn, q.x, q.y, q.z, q.w,
                                  fv.angleLeft, fv.angleRight, fv.angleUp, fv.angleDown, s_badViews);
                }
            }
        } else if (base->type == XR_TYPE_COMPOSITION_LAYER_QUAD) {
            const auto* q = reinterpret_cast<const XrCompositionLayerQuad*>(base);
            const char* why = nullptr;
            const XrResult r = swapchain_check_subimage(q->subImage, true, &why);
            if (XR_FAILED(r)) return reject(i, r, why);
            dst.eyeVisibility = q->eyeVisibility;
            dst.pose = q->pose;
            dst.size = q->size;
            dst.sub = q->subImage;
        } else if (base->type == XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR && g.cylinderEnabled) {
            // The curved F10 panel: a section of a vertical cylinder around pose, centred on its -Z.
            const auto* c = reinterpret_cast<const XrCompositionLayerCylinderKHR*>(base);
            const char* why = nullptr;
            const XrResult r = swapchain_check_subimage(c->subImage, true, &why);
            if (XR_FAILED(r)) return reject(i, r, why);
            if (!(c->radius >= 0) || !(c->centralAngle >= 0 && c->centralAngle <= 6.2832f) ||
                !(c->aspectRatio > 0))
                return reject(i, XR_ERROR_VALIDATION_FAILURE, "cylinder layer with a bad radius, angle or aspect ratio");
            dst.eyeVisibility = c->eyeVisibility;
            dst.pose = c->pose;
            dst.sub = c->subImage;
            dst.radius = c->radius;
            dst.centralAngle = c->centralAngle;
            dst.aspectRatio = c->aspectRatio;
        } else if (base->type == XR_TYPE_COMPOSITION_LAYER_CUBE_KHR && g.cubeEnabled) {
            // The room snapshot: a cubemap at infinity, orientation only.
            const auto* c = reinterpret_cast<const XrCompositionLayerCubeKHR*>(base);
            XrSwapchainSubImage cs{};
            cs.swapchain = c->swapchain;
            cs.imageArrayIndex = c->imageArrayIndex;
            const char* why = nullptr;
            const XrResult r = swapchain_check_subimage(cs, false, &why);
            if (XR_FAILED(r)) return reject(i, r, why);
            dst.eyeVisibility = c->eyeVisibility;
            dst.pose.orientation = c->orientation;
            dst.sub.swapchain = c->swapchain;
            dst.sub.imageArrayIndex = c->imageArrayIndex;
        } else {
            XRSIM_LOG_ONCE("xrsim: unsupported composition layer type %d - skipped",
                           static_cast<int>(base->type));
            continue;
        }
        ++sub.layerCount;
    }

    g_gate.ended.fetch_add(1);
    session_note_submitted_frame(sub.layerCount > 0);
    session_pump_state();

    // Decide whether this frame is a capture BEFORE compositing: the compositor
    // is off on ordinary frames (`compose oncapture`), so the steady-state cost
    // of having the sim attached is zero. This tool must never become the pacing
    // bug it was built to find.
    bool capture = false;
    uint32_t pending = g.captureCountdown.load();
    if (pending > 0) {
        capture = g.captureCountdown.compare_exchange_strong(pending, pending - 1);
    }
    const uint32_t every = g.captureEvery.load();
    if (!capture && every > 0 && (sub.frameIndex % every) == 0) capture = true;

    // The layer census is published EVERY frame, not only on capture frames, or
    // state.json reports whatever the last capture happened to see and an agent
    // polling "is the laser armed yet" reads a stale answer.
    compositor_note_layers(sub);
    const uint32_t hashEvery = g.hashEvery.load();
    if (hashEvery > 0 && (sub.frameIndex % hashEvery) == 0) compositor_hash_frame(sub);
    if (capture || g.composeAlways.load() || window_preview_on()) compositor_on_end_frame(sub, capture);
    swapchains_begin_frame_census();
    return XR_SUCCESS;
}

// ---------------------------------------------------------------------------
// xrLocateViews
// ---------------------------------------------------------------------------

static XrResult impl_LocateViews(XrSession session, const XrViewLocateInfo* info,
                                 XrViewState* viewState, uint32_t capacity,
                                 uint32_t* countOutput, XrView* views) noexcept {
    if (!session_valid(session)) return XR_ERROR_HANDLE_INVALID;
    if (!info || !viewState || !countOutput) return XR_ERROR_VALIDATION_FAILURE;
    if (info->viewConfigurationType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;

    *countOutput = 2;
    viewState->viewStateFlags = 0;
    if (capacity == 0) return XR_SUCCESS;
    if (capacity < 2 || !views) return XR_ERROR_SIZE_INSUFFICIENT;

    SimSpace* base = space_get(info->space);
    if (!base) return XR_ERROR_HANDLE_INVALID;

    FrameSnapshot snap;
    snapshot_at(info->displayTime, snap);

    Pose basePose;
    bool baseTracked = true;
    space_pose(*base, snap, basePose, baseTracked);
    const Pose baseInv = pose_inverse(basePose);

    for (uint32_t eye = 0; eye < 2; ++eye) {
        Pose offset = pose_identity();
        offset.p.x = (eye == 0 ? -0.5f : 0.5f) * snap.rig.ipdM;
        const Pose eyeWorld = pose_mul(snap.headWorld, offset);

        views[eye].type = XR_TYPE_VIEW;
        views[eye].next = nullptr;
        views[eye].pose = to_xr(pose_mul(baseInv, eyeWorld));
        views[eye].fov = to_xr(snap.rig.fov[eye]);
    }

    if (snap.rig.headValid) {
        viewState->viewStateFlags =
            XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT |
            XR_VIEW_STATE_ORIENTATION_TRACKED_BIT | XR_VIEW_STATE_POSITION_TRACKED_BIT;
    }
    return XR_SUCCESS;
}

// ---------------------------------------------------------------------------
// Shims
// ---------------------------------------------------------------------------

XRAPI_ATTR XrResult XRAPI_CALL xrsim_WaitFrame(XrSession s, const XrFrameWaitInfo* i,
                                               XrFrameState* st) {
    XRSIM_ENTRY(impl_WaitFrame(s, i, st), "WaitFrame")
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_BeginFrame(XrSession s, const XrFrameBeginInfo* i) {
    XRSIM_ENTRY(impl_BeginFrame(s, i), "BeginFrame")
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_EndFrame(XrSession s, const XrFrameEndInfo* i) {
    XRSIM_ENTRY(impl_EndFrame(s, i), "EndFrame")
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_LocateViews(XrSession s, const XrViewLocateInfo* i,
                                                 XrViewState* vs, uint32_t c, uint32_t* o,
                                                 XrView* v) {
    XRSIM_ENTRY(impl_LocateViews(s, i, vs, c, o, v), "LocateViews")
}

} // namespace xrsim
