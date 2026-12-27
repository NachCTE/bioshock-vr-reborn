// DR-1: does a 32-bit OpenXR client work on this machine's runtimes
// (VDXR via Virtual Desktop, SteamVR via Steam Link)?
//
// Parts adapted from phunkaeg/xr-sim (MIT License, Copyright (c) 2026 xr-sim contributors),
// a fork of this simulator: the --sync, --order and headset profile probes (issues #165-#167).
//
// Exit codes: 0 = full pass (session ran), 1 = loader/runtime failure,
// 2 = partial pass (runtime OK but no headset connected).
//
// --frame: also bind the Steam Frame controllers and read one button through them. Only
// against the simulator (xrsim-selftest.ps1), whose command file it presses the button with.
// --sync: check that xrSyncActions samples input: a press shows as one changed sync, and a
// per-hand sync activates only that hand's actions. Simulator only, like --frame.
// --profile: check that a boolean on a trigger and a float on a button convert as real runtimes do,
// that the interaction-profile event comes with the first focused sync and not at attach, and
// that `controllers sleep` and `wake` drop and restore the profile. Simulator only.
// --predict: check that a locate answers for the requested time (issue #186).
// --order: check the frame and swapchain call order, that a wait overlapping the rendered
// frame leaves its pose alone, that a bad layer is refused and that `pace free` wakes a
// parked step wait. Simulator only.

#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

static XrInstance g_instance = XR_NULL_HANDLE;

static const char* Res(XrResult r) {
    static char buf[XR_MAX_RESULT_STRING_SIZE];
    if (g_instance != XR_NULL_HANDLE && xrResultToString(g_instance, r, buf) == XR_SUCCESS)
        return buf;
    sprintf_s(buf, "XrResult(%d)", (int)r);
    return buf;
}

static XrPath path(const char* s) {
    XrPath p = XR_NULL_PATH;
    xrStringToPath(g_instance, s, &p);
    return p;
}

// Drive the simulated controllers through the sim's command file.
static bool sim_command(const char* text) {
    char file[MAX_PATH];
    if (!GetEnvironmentVariableA("BVR_XRSIM_DIR", file, MAX_PATH)) return false;
    strcat_s(file, "\\command.txt");
    FILE* f = nullptr;
    if (fopen_s(&f, file, "w") || !f) return false;
    fputs(text, f);
    fclose(f);
    return true;
}

static XrResult suggest(const char* profile, const XrActionSuggestedBinding* b, uint32_t n) {
    XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    sb.interactionProfile = path(profile);
    sb.suggestedBindings = b;
    sb.countSuggestedBindings = n;
    return xrSuggestInteractionProfileBindings(g_instance, &sb);
}

// One boolean action on the Frame's left bumper, plus one bound only on Touch.
struct FrameProbe {
    XrActionSet set = XR_NULL_HANDLE;
    XrAction bumper = XR_NULL_HANDLE;
    XrAction touchOnly = XR_NULL_HANDLE;
    XrAction pose[2] = {}; // left grip and aim, Touch only
    XrSpace space[2] = {};
    XrAction make(const char* name, XrActionType type = XR_ACTION_TYPE_BOOLEAN_INPUT) {
        XrActionCreateInfo ci{XR_TYPE_ACTION_CREATE_INFO};
        ci.actionType = type;
        strcpy_s(ci.actionName, name);
        strcpy_s(ci.localizedActionName, name);
        XrAction a = XR_NULL_HANDLE;
        xrCreateAction(set, &ci, &a);
        return a;
    }
    static XrResult suggest(const char* profile, XrAction action, const char* binding) {
        XrActionSuggestedBinding b{action, path(binding)};
        return ::suggest(profile, &b, 1);
    }
    bool bind(XrSession session) {
        XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy_s(si.actionSetName, "probe");
        strcpy_s(si.localizedActionSetName, "probe");
        xrCreateActionSet(g_instance, &si, &set);
        bumper = make("bumper");
        touchOnly = make("touch_only");
        pose[0] = make("grip", XR_ACTION_TYPE_POSE_INPUT);
        pose[1] = make("aim", XR_ACTION_TYPE_POSE_INPUT);
        for (int i = 0; i < 2; ++i) {
            XrActionSpaceCreateInfo sci{XR_TYPE_ACTION_SPACE_CREATE_INFO};
            sci.action = pose[i];
            sci.poseInActionSpace.orientation.w = 1.0f;
            xrCreateActionSpace(session, &sci, &space[i]);
        }
        const XrActionSuggestedBinding tb[] = {{touchOnly, path("/user/hand/left/input/x/click")},
                                               {pose[0], path("/user/hand/left/input/grip/pose")},
                                               {pose[1], path("/user/hand/left/input/aim/pose")}};
        const XrResult touch = ::suggest("/interaction_profiles/oculus/touch_controller", tb, 3);
        const XrResult frame = suggest("/interaction_profiles/valve/frame_controller_valve", bumper,
                                       "/user/hand/left/input/bumper/click");
        XrSessionActionSetsAttachInfo ai{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        ai.countActionSets = 1;
        ai.actionSets = &set;
        const XrResult attach = xrAttachSessionActionSets(session, &ai);
        if (XR_SUCCEEDED(touch) && XR_SUCCEEDED(frame) && XR_SUCCEEDED(attach)) return true;
        printf("FAIL: Frame bindings: touch %d, frame %d, attach %d\n", (int)touch, (int)frame,
               (int)attach);
        return false;
    }
    static XrActionStateBoolean read(XrSession session, XrAction a) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = a;
        XrActionStateBoolean st{XR_TYPE_ACTION_STATE_BOOLEAN};
        xrGetActionStateBoolean(session, &gi, &st);
        return st;
    }
    bool pressed(XrSession session, XrAction button) {
        XrActiveActionSet active{set, XR_NULL_PATH};
        XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO};
        si.countActiveActionSets = 1;
        si.activeActionSets = &active;
        return xrSyncActions(session, &si) == XR_SUCCESS && read(session, button).currentState;
    }
};

// Left X and right trigger, both declared for both hands, so a per-hand sync can pick one.
struct SyncProbe {
    XrActionSet set = XR_NULL_HANDLE;
    XrAction x = XR_NULL_HANDLE;
    XrAction trigger = XR_NULL_HANDLE;
    int pressedAt = 0;   // frame of the first sync that saw X down
    bool done = false;
    bool failed = false;

    XrAction make(const char* name, XrActionType type, const XrPath* hands) {
        XrActionCreateInfo ci{XR_TYPE_ACTION_CREATE_INFO};
        ci.actionType = type;
        strcpy_s(ci.actionName, name);
        strcpy_s(ci.localizedActionName, name);
        ci.countSubactionPaths = 2;
        ci.subactionPaths = hands;
        XrAction a = XR_NULL_HANDLE;
        xrCreateAction(set, &ci, &a);
        return a;
    }
    bool bind(XrSession session) {
        XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy_s(si.actionSetName, "sync_probe");
        strcpy_s(si.localizedActionSetName, "sync_probe");
        xrCreateActionSet(g_instance, &si, &set);
        const XrPath hands[2] = {path("/user/hand/left"), path("/user/hand/right")};
        x = make("x", XR_ACTION_TYPE_BOOLEAN_INPUT, hands);
        trigger = make("trigger", XR_ACTION_TYPE_FLOAT_INPUT, hands);
        const XrActionSuggestedBinding b[] = {
            {x, path("/user/hand/left/input/x/click")},
            {trigger, path("/user/hand/right/input/trigger/value")}};
        const XrResult s = suggest("/interaction_profiles/oculus/touch_controller", b, 2);
        XrSessionActionSetsAttachInfo ai{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        ai.countActionSets = 1;
        ai.actionSets = &set;
        const XrResult attach = xrAttachSessionActionSets(session, &ai);
        if (XR_SUCCEEDED(s) && XR_SUCCEEDED(attach)) return true;
        printf("FAIL: sync probe bindings: suggest %d, attach %d\n", (int)s, (int)attach);
        return false;
    }
    XrResult sync(XrSession session, const char* hand) {
        XrActiveActionSet active{set, hand ? path(hand) : XR_NULL_PATH};
        XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO};
        si.countActiveActionSets = 1;
        si.activeActionSets = &active;
        return xrSyncActions(session, &si);
    }
    XrActionStateBoolean readX(XrSession session) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = x;
        XrActionStateBoolean st{XR_TYPE_ACTION_STATE_BOOLEAN};
        xrGetActionStateBoolean(session, &gi, &st);
        return st;
    }
    XrActionStateFloat readTrigger(XrSession session) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = trigger;
        XrActionStateFloat st{XR_TYPE_ACTION_STATE_FLOAT};
        xrGetActionStateFloat(session, &gi, &st);
        return st;
    }
    void fail(const char* what) {
        printf("FAIL: sync: %s\n", what);
        failed = done = true;
    }
    // Called once per frame after xrEndFrame; X and the trigger go down at frame 30.
    void step(XrSession session, int frame) {
        if (sync(session, nullptr) != XR_SUCCESS) return;   // not focused yet
        const XrActionStateBoolean st = readX(session);
        if (!pressedAt) {
            if (st.changedSinceLastSync && !st.currentState) return fail("change reported with no input");
            if (!st.currentState) return;
            if (!st.changedSinceLastSync || st.lastChangeTime == 0)
                return fail("the press did not show as a change");
            pressedAt = frame;
            return;
        }
        if (!st.currentState || st.changedSinceLastSync)
            return fail("a held button still reads as changed one sync later");
        if (sync(session, "/user/hand/left") != XR_SUCCESS) return fail("left-hand sync failed");
        if (!readX(session).isActive || readTrigger(session).isActive)
            return fail("a left-hand sync left the right trigger active");
        if (sync(session, "/user/hand/right") != XR_SUCCESS) return fail("right-hand sync failed");
        const XrActionStateFloat t = readTrigger(session);
        if (readX(session).isActive || !t.isActive || t.currentState < 0.49f)
            return fail("a right-hand sync did not read the right trigger alone");
        if (sync(session, "/user/gamepad") != XR_ERROR_PATH_UNSUPPORTED)
            return fail("a subaction path no action declared was accepted");
        printf("sync: press changed at frame %d, steady after, per-hand syncs keep to their hand, "
               "undeclared path rejected\n", pressedAt);
        done = true;
    }
};

// Path-type conversion and interaction-profile timing (issues #187 and #189). A boolean on the
// right trigger, a float on the left X button and a pose on the left grip, on Touch.
struct ProfileProbe {
    XrActionSet set = XR_NULL_HANDLE;
    XrAction boolOnTrigger = XR_NULL_HANDLE;
    XrAction floatOnButton = XR_NULL_HANDLE;
    XrAction pose = XR_NULL_HANDLE;
    int events = 0;          // interaction-profile-changed events seen by the main loop
    int phase = 0;
    int phaseFrame = 0;
    int eventsAtPhase = 0;
    bool done = false;
    bool failed = false;

    XrAction make(const char* name, XrActionType type) {
        XrActionCreateInfo ci{XR_TYPE_ACTION_CREATE_INFO};
        ci.actionType = type;
        strcpy_s(ci.actionName, name);
        strcpy_s(ci.localizedActionName, name);
        XrAction a = XR_NULL_HANDLE;
        xrCreateAction(set, &ci, &a);
        return a;
    }
    XrPath profile(XrSession session) {
        XrInteractionProfileState ps{XR_TYPE_INTERACTION_PROFILE_STATE};
        xrGetCurrentInteractionProfile(session, path("/user/hand/left"), &ps);
        return ps.interactionProfile;
    }
    bool bind(XrSession session) {
        XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy_s(si.actionSetName, "profile_probe");
        strcpy_s(si.localizedActionSetName, "profile_probe");
        xrCreateActionSet(g_instance, &si, &set);
        boolOnTrigger = make("bool_on_trigger", XR_ACTION_TYPE_BOOLEAN_INPUT);
        floatOnButton = make("float_on_button", XR_ACTION_TYPE_FLOAT_INPUT);
        pose = make("pose", XR_ACTION_TYPE_POSE_INPUT);
        const XrActionSuggestedBinding b[] = {
            {boolOnTrigger, path("/user/hand/right/input/trigger/value")},
            {floatOnButton, path("/user/hand/left/input/x/click")},
            {pose, path("/user/hand/left/input/grip/pose")}};
        const XrResult s = suggest("/interaction_profiles/oculus/touch_controller", b, 3);
        XrSessionActionSetsAttachInfo ai{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        ai.countActionSets = 1;
        ai.actionSets = &set;
        const XrResult attach = xrAttachSessionActionSets(session, &ai);
        if (XR_FAILED(s) || XR_FAILED(attach)) {
            printf("FAIL: profile probe bindings: suggest %d, attach %d\n", (int)s, (int)attach);
            return false;
        }
        // Attached, not yet synced: no event, and no profile bound.
        if (profile(session) != XR_NULL_PATH) { fail("a profile was bound before any sync"); return true; }
        return true;
    }
    void fail(const char* what) {
        printf("FAIL: profile: %s\n", what);
        failed = done = true;
    }
    XrActionStateBoolean readBool(XrSession session) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = boolOnTrigger;
        XrActionStateBoolean st{XR_TYPE_ACTION_STATE_BOOLEAN};
        xrGetActionStateBoolean(session, &gi, &st);
        return st;
    }
    XrActionStateFloat readFloat(XrSession session) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = floatOnButton;
        XrActionStateFloat st{XR_TYPE_ACTION_STATE_FLOAT};
        xrGetActionStateFloat(session, &gi, &st);
        return st;
    }
    bool poseActive(XrSession session) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = pose;
        XrActionStatePose st{XR_TYPE_ACTION_STATE_POSE};
        xrGetActionStatePose(session, &gi, &st);
        return st.isActive == XR_TRUE;
    }
    void next(const char* cmd) {
        ++phase;
        phaseFrame = 0;
        eventsAtPhase = events;
        if (cmd && !sim_command(cmd)) fail("could not write the command file");
    }
    // One call per frame after xrEndFrame. Each phase sends a command (or none), then waits up
    // to 20 frames for its condition, syncing every frame.
    void step(XrSession session, int) {
        XrActiveActionSet active{set, XR_NULL_PATH};
        XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO};
        si.countActiveActionSets = 1;
        si.activeActionSets = &active;
        const XrResult r = xrSyncActions(session, &si);
        if (phase == 0) {
            // Until the first focused sync there is no event and no profile.
            if (r != XR_SUCCESS) {
                if (events) return fail("a profile-changed event arrived before the first focused sync");
                return;
            }
            if (events) return fail("the event arrived before the first focused sync");
            next("trigger r 0.8\n");
            return;
        }
        if (r != XR_SUCCESS) return;
        if (++phaseFrame > 20) {
            printf("FAIL: profile: phase %d never reached its condition\n", phase);
            failed = done = true;
            return;
        }
        const XrPath touch = path("/interaction_profiles/oculus/touch_controller");
        const XrActionStateBoolean b = readBool(session);
        const XrActionStateFloat f = readFloat(session);
        switch (phase) {
        case 1:   // bound -> event once, profile known, a trigger at 0.8 reads as a press
            if (!b.currentState) return;
            if (events != 1) return fail("expected exactly one profile-changed event after the first focused sync");
            if (profile(session) != touch) return fail("no Touch profile after the first focused sync");
            if (!b.isActive || !b.changedSinceLastSync) return fail("bool on trigger/value: active or changed missing");
            next("trigger r 0.5\n");
            return;
        case 2:   // 0.5 is between the thresholds: it keeps the pressed state
            if (phaseFrame < 4) return;
            if (!b.currentState) return fail("bool on trigger/value released at 0.5 (no hysteresis)");
            next("trigger r 0.2\n");
            return;
        case 3:
            if (b.currentState) return;
            if (!b.isActive || !b.changedSinceLastSync) return fail("bool on trigger/value: release not reported as a change");
            if (f.currentState != 0.0f || !f.isActive) return fail("float on a released button is not 0.0 and active");
            next("btn x down\n");
            return;
        case 4:
            if (f.currentState != 1.0f) return;
            if (!f.changedSinceLastSync) return fail("float on a button: press not reported as a change");
            if (!poseActive(session)) return fail("the grip pose is not active while awake");
            next("controllers sleep\n");
            return;
        case 5:   // sleep: a second event, no profile, everything inactive
            if (events == eventsAtPhase) return;
            if (events != eventsAtPhase + 1) return fail("sleep queued more than one event");
            if (profile(session) != XR_NULL_PATH) return fail("a profile is still bound while asleep");
            if (b.isActive || f.isActive || poseActive(session)) return fail("an action is still active while asleep");
            next("controllers wake\n");
            return;
        case 6:   // wake: a third event, the profile and the held X are back
            if (events == eventsAtPhase) return;
            if (events != eventsAtPhase + 1) return fail("wake queued more than one event");
            if (profile(session) != touch) return fail("the profile did not come back on wake");
            if (!f.isActive || f.currentState != 1.0f || !poseActive(session)) return fail("actions did not come back on wake");
            printf("profile: bool on trigger/value (press 0.6, release 0.4), float on a button 0/1, "
                   "one event at the first focused sync, sleep and wake each null/restore the profile "
                   "with one event\n");
            done = true;
            return;
        }
    }
};

// Runs once, right after xrBeginSession, before the ordinary frame loop.
struct OrderProbe {
    XrSession session = XR_NULL_HANDLE;
    XrSpace local = XR_NULL_HANDLE;
    XrSwapchain released = XR_NULL_HANDLE;   // has released an image
    XrSwapchain fresh = XR_NULL_HANDLE;      // never released one

    bool ok = true;
    // Every check runs, so one run lists everything an old runtime gets wrong.
    void expect(bool cond, const char* what) {
        if (!cond) printf("FAIL: order: %s\n", what);
        ok = ok && cond;
    }
    XrTime wait() {
        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState fs{XR_TYPE_FRAME_STATE};
        return XR_SUCCEEDED(xrWaitFrame(session, &wi, &fs)) ? fs.predictedDisplayTime : 0;
    }
    XrResult begin() {
        XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
        return xrBeginFrame(session, &bi);
    }
    XrResult end(XrTime t, const XrCompositionLayerBaseHeader* layer) {
        XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
        ei.displayTime = t;
        ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        ei.layerCount = layer ? 1 : 0;
        ei.layers = layer ? &layer : nullptr;
        return xrEndFrame(session, &ei);
    }
    XrView view(XrTime t) {
        XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};
        li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        li.displayTime = t;
        li.space = local;
        XrViewState vs{XR_TYPE_VIEW_STATE};
        XrView v[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
        uint32_t n = 0;
        xrLocateViews(session, &li, &vs, 2, &n, v);
        return v[0];
    }
    XrSwapchain swapchain(int64_t format) {
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format = format;
        ci.sampleCount = ci.faceCount = ci.arraySize = ci.mipCount = 1;
        ci.width = ci.height = 64;
        XrSwapchain sc = XR_NULL_HANDLE;
        xrCreateSwapchain(session, &ci, &sc);
        return sc;
    }
    // A stereo projection layer over the released swapchain; `bad` spoils one field.
    XrResult submit(int bad) {
        const XrTime t = wait();
        begin();
        const XrView v = view(t);
        XrCompositionLayerProjectionView pv[2] = {{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
                                                  {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        for (auto& p : pv) {
            p.pose = v.pose;
            p.fov = v.fov;
            p.subImage.swapchain = released;
            p.subImage.imageRect = {{0, 0}, {64, 64}};
        }
        if (bad == 1) pv[1].subImage.imageRect.extent.width = 128;
        if (bad == 2) pv[1].subImage.imageArrayIndex = 1;
        if (bad == 4) pv[1].subImage.swapchain = fresh;
        XrCompositionLayerProjection proj{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        proj.space = local;
        proj.viewCount = bad == 3 ? 1 : 2;
        proj.views = pv;
        return end(t, reinterpret_cast<const XrCompositionLayerBaseHeader*>(&proj));
    }

    bool run(XrSession s) {
        session = s;
        XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        rs.poseInReferenceSpace.orientation.w = 1.0f;
        xrCreateReferenceSpace(session, &rs, &local);

        expect(begin() == XR_ERROR_CALL_ORDER_INVALID, "xrBeginFrame with no wait accepted");

        int64_t formats[32];
        uint32_t nf = 0;
        xrEnumerateSwapchainFormats(session, 32, &nf, formats);
        if (!nf) {
            expect(false, "no swapchain format");
            return false;
        }
        released = swapchain(formats[0]);
        fresh = swapchain(formats[0]);
        uint32_t idx = 0;
        XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wi.timeout = XR_INFINITE_DURATION;
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        expect(xrAcquireSwapchainImage(released, &ai, &idx) == XR_SUCCESS, "acquire failed");
        expect(xrReleaseSwapchainImage(released, &ri) == XR_ERROR_CALL_ORDER_INVALID,
               "release before wait accepted");
        expect(xrWaitSwapchainImage(released, &wi) == XR_SUCCESS, "wait failed");
        expect(xrWaitSwapchainImage(released, &wi) == XR_ERROR_CALL_ORDER_INVALID,
               "second wait on one image accepted");
        expect(xrReleaseSwapchainImage(released, &ri) == XR_SUCCESS, "release failed");

        // Wait for frame 1, begin it, move the head, wait for frame 2: frame 1 must
        // still locate and composite with its own pose.
        sim_command("head rot 0 0 0\n");
        Sleep(150);
        const XrTime t1 = wait();
        begin();
        const XrQuaternionf q1 = view(t1).pose.orientation;
        sim_command("head rot 90 0 0\n");
        Sleep(150);
        const XrTime t2 = wait();
        const XrQuaternionf q2 = view(t2).pose.orientation;
        const XrQuaternionf q1again = view(t1).pose.orientation;
        const XrResult e1 = end(t1, nullptr);
        const XrResult b2 = begin();
        expect(e1 == XR_SUCCESS && b2 == XR_SUCCESS && end(t2, nullptr) == XR_SUCCESS,
               "overlapped frame sequence refused");
        expect(memcmp(&q1, &q2, sizeof(q1)) != 0, "the head command did not land");
        expect(memcmp(&q1, &q1again, sizeof(q1)) == 0, "the rendered frame took the next wait's pose");

        expect(submit(1) == XR_ERROR_SWAPCHAIN_RECT_INVALID, "imageRect outside the swapchain accepted");
        expect(submit(2) == XR_ERROR_LAYER_INVALID, "imageArrayIndex past the array accepted");
        expect(submit(3) == XR_ERROR_LAYER_INVALID, "projection with one view accepted");
        expect(submit(4) == XR_ERROR_LAYER_INVALID, "never-released swapchain accepted");
        expect(submit(0) == XR_SUCCESS, "a valid stereo layer was refused");

        // Park a wait in step mode with no credits, then switch to free pacing.
        sim_command("pace step\n");
        Sleep(150);
        std::thread release([] {
            Sleep(300);
            sim_command("pace free\n");
        });
        const ULONGLONG t0 = GetTickCount64();
        const XrTime t3 = wait();
        const ULONGLONG parked = GetTickCount64() - t0;
        release.join();
        begin();
        end(t3, nullptr);
        if (parked > 5000) printf("FAIL: order: `pace free` left a step wait parked for %llu ms\n", parked);
        ok = ok && parked <= 5000;
        if (!ok) return false;
        printf("order: begin with no wait refused, image order enforced, overlapped wait kept the "
               "rendered frame's pose, 4 bad layers refused, `pace free` woke a step wait after "
               "%llu ms\n", parked);
        return true;
    }
};

// --predict: xrLocateViews answers for the requested time (issue #186). Once the rig sits
// still, a locate one frame past the last wait equals the wait's own; with the head yawing
// at a steady rate, it lands one frame of that motion further on.
// Runs once, right after xrBeginSession. Simulator only.
struct PredictProbe {
    XrSession session = XR_NULL_HANDLE;
    XrSpace local = XR_NULL_HANDLE;
    XrDuration period = 0;

    XrTime wait() {
        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState fs{XR_TYPE_FRAME_STATE};
        if (XR_FAILED(xrWaitFrame(session, &wi, &fs))) return 0;
        period = fs.predictedDisplayPeriod;
        XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
        xrBeginFrame(session, &bi);
        XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
        ei.displayTime = fs.predictedDisplayTime;
        ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        xrEndFrame(session, &ei);
        return fs.predictedDisplayTime;
    }
    XrView view(XrTime t) {
        XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};
        li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        li.displayTime = t;
        li.space = local;
        XrViewState vs{XR_TYPE_VIEW_STATE};
        XrView v[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
        uint32_t n = 0;
        xrLocateViews(session, &li, &vs, 2, &n, v);
        return v[0];
    }
    // The angle between two orientations, in degrees.
    static double angle(const XrQuaternionf& a, const XrQuaternionf& b) {
        double d = fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
        if (d > 1.0) d = 1.0;
        return 2.0 * acos(d) * 57.29577951308232;
    }

    bool run(XrSession s) {
        session = s;
        XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        rs.poseInReferenceSpace.orientation.w = 1.0f;
        xrCreateReferenceSpace(session, &rs, &local);

        sim_command("head rot 0 0 0\n");
        Sleep(150);
        for (int i = 0; i < 4; ++i) wait();
        XrTime t = wait();
        const double still = angle(view(t).pose.orientation, view(t + period).pose.orientation);

        // A smoothstep move peaks mid-way, where its speed is steady for a few frames.
        sim_command("head to 0 1.6 0 170 0 0 3000\n");
        const XrTime t0 = wait();
        while (wait() - t0 < 1400000000LL) {}   // the move runs on display time
        t = wait();
        const double atWait = angle(view(t).pose.orientation, view(t - period).pose.orientation);
        const double ahead = angle(view(t).pose.orientation, view(t + period).pose.orientation);
        const double between = angle(view(t).pose.orientation, view(t - period / 2).pose.orientation);
        const double capped = angle(view(t).pose.orientation, view(t + 30 * period).pose.orientation);
        sim_command("head rot 0 0 0\n");

        const double perFrame = atWait;   // degrees per frame, measured between two waits
        bool ok = true;
        auto expect = [&ok](bool cond, const char* what) {
            if (!cond) printf("FAIL: predict: %s\n", what);
            ok = ok && cond;
        };
        expect(period > 0, "no frame period");
        expect(still < 0.001, "a still rig located past the wait moved");
        expect(perFrame > 0.3 && fabs(ahead - perFrame) < 0.1 * perFrame, "a locate one frame ahead did not extrapolate the motion");
        expect(fabs(between - perFrame / 2) < 0.1 * perFrame, "a locate between two waits did not interpolate");
        expect(capped > 6 * perFrame && capped < 12 * perFrame,
               "a locate far ahead was not bounded by the 100 ms prediction horizon");
        if (!ok) return false;
        printf("predict: still rig %.4f deg ahead, moving head %.2f deg per frame (back %.2f, half %.2f), "
               "30 frames ahead capped at %.1f deg\n", still, ahead, atWait, between, capped);
        return true;
    }
};

int main(int argc, char** argv) {
    const bool frameTest = argc > 1 && strcmp(argv[1], "--frame") == 0;
    // A headset profile whose runtime offers the Steam Frame extension while Touch controllers are held.
    const bool questTest = argc > 1 && strcmp(argv[1], "--quest") == 0;
    const bool syncTest = argc > 1 && strcmp(argv[1], "--sync") == 0;
    const bool orderTest = argc > 1 && strcmp(argv[1], "--order") == 0;
    const bool profileTest = argc > 1 && strcmp(argv[1], "--profile") == 0;
    const bool predictTest = argc > 1 && strcmp(argv[1], "--predict") == 0;
    bool orderOk = !orderTest;
    bool predictOk = !predictTest;
    printf("xr-hello32: 32-bit OpenXR probe (pointer size: %zu bytes)\n\n", sizeof(void*));

    // 1. Extensions
    uint32_t extCount = 0;
    XrResult r = xrEnumerateInstanceExtensionProperties(nullptr, 0, &extCount, nullptr);
    if (XR_FAILED(r)) {
        printf("FAIL: xrEnumerateInstanceExtensionProperties: %s\n", Res(r));
        printf("      (no 32-bit runtime reachable by the loader)\n");
        return 1;
    }
    std::vector<XrExtensionProperties> exts(extCount, {XR_TYPE_EXTENSION_PROPERTIES});
    xrEnumerateInstanceExtensionProperties(nullptr, extCount, &extCount, exts.data());
    bool hasD3D11 = false;
    for (const auto& e : exts)
        if (strcmp(e.extensionName, XR_KHR_D3D11_ENABLE_EXTENSION_NAME) == 0) hasD3D11 = true;
    printf("runtime extensions: %u (XR_KHR_D3D11_enable: %s)\n", extCount, hasD3D11 ? "YES" : "NO");
    for (const auto& e : exts) printf("  offers %s\n", e.extensionName);
    if (!hasD3D11) {
        printf("FAIL: runtime lacks D3D11 support\n");
        return 1;
    }

    // 2. Instance
    const char* enabled[] = {XR_KHR_D3D11_ENABLE_EXTENSION_NAME,
                             "XR_VALVE_frame_controller_interaction"};
    XrInstanceCreateInfo ici{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(ici.applicationInfo.applicationName, "xr-hello32");
    ici.applicationInfo.applicationVersion = 1;
    strcpy_s(ici.applicationInfo.engineName, "bioshock-vr");
    ici.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    ici.enabledExtensionCount = questTest || frameTest ? 2 : 1;
    ici.enabledExtensionNames = enabled;
    r = xrCreateInstance(&ici, &g_instance);
    if (XR_FAILED(r)) {
        printf("FAIL: xrCreateInstance: %s\n", Res(r));
        return 1;
    }

    XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES};
    xrGetInstanceProperties(g_instance, &ip);
    printf("runtime: %s (version %u.%u.%u)\n", ip.runtimeName,
           XR_VERSION_MAJOR(ip.runtimeVersion), XR_VERSION_MINOR(ip.runtimeVersion),
           XR_VERSION_PATCH(ip.runtimeVersion));

    // 3. System (needs the headset connected)
    XrSystemGetInfo sgi{XR_TYPE_SYSTEM_GET_INFO};
    sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId system = XR_NULL_SYSTEM_ID;
    r = xrGetSystem(g_instance, &sgi, &system);
    if (r == XR_ERROR_FORM_FACTOR_UNAVAILABLE) {
        printf("\nPARTIAL PASS: 32-bit loader + runtime work, but no headset is connected.\n");
        printf("Connect the Quest 3 (Virtual Desktop or Steam Link) and rerun for the full test.\n");
        xrDestroyInstance(g_instance);
        return 2;
    }
    if (XR_FAILED(r)) {
        printf("FAIL: xrGetSystem: %s\n", Res(r));
        xrDestroyInstance(g_instance);
        return 1;
    }
    XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES};
    xrGetSystemProperties(g_instance, system, &sp);
    printf("system: %s (max layers %u, max swapchain %ux%u)\n", sp.systemName,
           sp.graphicsProperties.maxLayerCount,
           sp.graphicsProperties.maxSwapchainImageWidth,
           sp.graphicsProperties.maxSwapchainImageHeight);
    XrViewConfigurationView vcv[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    uint32_t nViews = 0;
    if (XR_SUCCEEDED(xrEnumerateViewConfigurationViews(g_instance, system,
                                                       XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2,
                                                       &nViews, vcv)) && nViews == 2)
        printf("views: %ux%u and %ux%u recommended, %ux%u and %ux%u max\n",
               vcv[0].recommendedImageRectWidth, vcv[0].recommendedImageRectHeight,
               vcv[1].recommendedImageRectWidth, vcv[1].recommendedImageRectHeight,
               vcv[0].maxImageRectWidth, vcv[0].maxImageRectHeight, vcv[1].maxImageRectWidth,
               vcv[1].maxImageRectHeight);

    // 4. D3D11 device on the runtime's required adapter
    PFN_xrGetD3D11GraphicsRequirementsKHR getReqs = nullptr;
    xrGetInstanceProcAddr(g_instance, "xrGetD3D11GraphicsRequirementsKHR",
                          reinterpret_cast<PFN_xrVoidFunction*>(&getReqs));
    XrGraphicsRequirementsD3D11KHR reqs{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
    r = getReqs(g_instance, system, &reqs);
    if (XR_FAILED(r)) {
        printf("FAIL: xrGetD3D11GraphicsRequirementsKHR: %s\n", Res(r));
        xrDestroyInstance(g_instance);
        return 1;
    }
    printf("required min feature level: 0x%X, adapter LUID %08lX-%08lX\n",
           reqs.minFeatureLevel, reqs.adapterLuid.HighPart, reqs.adapterLuid.LowPart);

    IDXGIFactory1* factory = nullptr;
    CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    IDXGIAdapter1* adapter = nullptr;
    IDXGIAdapter1* found = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);
        if (desc.AdapterLuid.HighPart == reqs.adapterLuid.HighPart &&
            desc.AdapterLuid.LowPart == reqs.adapterLuid.LowPart) {
            found = adapter;
            printf("matched adapter: %ls\n", desc.Description);
            break;
        }
        adapter->Release();
    }

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    HRESULT hr = D3D11CreateDevice(found, found ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
                                   nullptr, 0, levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
                                   &device, nullptr, &context);
    if (FAILED(hr)) {
        printf("FAIL: D3D11CreateDevice: 0x%08lX\n", hr);
        xrDestroyInstance(g_instance);
        return 1;
    }

    // 5. Session
    XrGraphicsBindingD3D11KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
    binding.device = device;
    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO};
    sci.next = &binding;
    sci.systemId = system;
    XrSession session = XR_NULL_HANDLE;
    r = xrCreateSession(g_instance, &sci, &session);
    if (XR_FAILED(r)) {
        printf("FAIL: xrCreateSession: %s\n", Res(r));
        xrDestroyInstance(g_instance);
        return 1;
    }
    printf("session created\n");
    FrameProbe probe;
    bool frameOk = !frameTest && !questTest;
    if ((frameTest || questTest) && !probe.bind(session)) {
        xrDestroyInstance(g_instance);
        return 1;
    }
    SyncProbe syncProbe;
    if (syncTest && !syncProbe.bind(session)) {
        xrDestroyInstance(g_instance);
        return 1;
    }
    syncProbe.done = !syncTest;
    ProfileProbe profileProbe;
    if (profileTest && !profileProbe.bind(session)) {
        xrDestroyInstance(g_instance);
        return 1;
    }
    profileProbe.done = !profileTest;

    // 6. Wait for READY, run a short empty frame loop, shut down
    bool ready = false;
    bool running = false;
    bool stopping = false;
    int frames = 0;
    DWORD start = GetTickCount();
    while (GetTickCount() - start < 15000 && !stopping &&
           (frames < 60 || !frameOk || !syncProbe.done || !profileProbe.done)) {
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(g_instance, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                auto* sc = reinterpret_cast<XrEventDataSessionStateChanged*>(&ev);
                if (sc->state == XR_SESSION_STATE_READY) ready = true;
                if (sc->state == XR_SESSION_STATE_STOPPING) stopping = true;
            } else if (ev.type == XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) {
                ++profileProbe.events;
            }
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
        if (ready && !running) {
            XrSessionBeginInfo sbi{XR_TYPE_SESSION_BEGIN_INFO};
            sbi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            r = xrBeginSession(session, &sbi);
            if (XR_FAILED(r)) { printf("FAIL: xrBeginSession: %s\n", Res(r)); break; }
            printf("session running; pumping %d empty frames...\n", 60);
            running = true;
            if (orderTest) orderOk = OrderProbe().run(session);
            if (predictTest) predictOk = PredictProbe().run(session);
        }
        if (running) {
            XrFrameState fs{XR_TYPE_FRAME_STATE};
            XrFrameWaitInfo fwi{XR_TYPE_FRAME_WAIT_INFO};
            if (XR_FAILED(xrWaitFrame(session, &fwi, &fs))) break;
            XrFrameBeginInfo fbi{XR_TYPE_FRAME_BEGIN_INFO};
            xrBeginFrame(session, &fbi);
            XrFrameEndInfo fei{XR_TYPE_FRAME_END_INFO};
            fei.displayTime = fs.predictedDisplayTime;
            fei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
            fei.layerCount = 0; // headset shows black; loop mechanics are what we test
            xrEndFrame(session, &fei);
            ++frames;
            if (frameTest && frames == 30 && !sim_command("btn bumper_l down\n")) break;
            if (questTest && frames == 30 && !sim_command("btn x down\n")) break;
            if (syncTest && frames == 30 && !sim_command("btn x down\ntrigger r 0.5\n")) break;
            if (!syncProbe.done) syncProbe.step(session, frames);
            if (!profileProbe.done) profileProbe.step(session, frames);
            if (!frameOk && probe.pressed(session, questTest ? probe.touchOnly : probe.bumper)) {
                frameOk = true;
                XrInteractionProfileState ps{XR_TYPE_INTERACTION_PROFILE_STATE};
                xrGetCurrentInteractionProfile(session, path("/user/hand/left"), &ps);
                char profile[XR_MAX_PATH_LENGTH] = "";
                uint32_t len = 0;
                xrPathToString(g_instance, ps.interactionProfile, sizeof(profile), &len, profile);
                if (questTest) {
                    XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
                    xrLocateSpace(probe.space[1], probe.space[0], fs.predictedDisplayTime, &loc);
                    printf("quest: X pressed at frame %d on %s, Frame-only action %s, aim in grip pitch %.1f at %.3f %.3f %.3f\n",
                           frames, profile, FrameProbe::read(session, probe.bumper).isActive ? "ACTIVE" : "inactive",
                           2.0f * atan2f(loc.pose.orientation.x, loc.pose.orientation.w) * 57.29578f,
                           loc.pose.position.x, loc.pose.position.y, loc.pose.position.z);
                } else
                    printf("frame: bumper pressed at frame %d on %s, Touch-only action %s\n", frames,
                       profile, FrameProbe::read(session, probe.touchOnly).isActive ? "ACTIVE" : "inactive");
            }
        } else {
            Sleep(50);
        }
    }

    const bool pass = running && frames >= 60 && frameOk && syncProbe.done && !syncProbe.failed &&
                      profileProbe.done && !profileProbe.failed && orderOk && predictOk;
    if (pass) {
        printf("\nFULL PASS: 32-bit OpenXR session ran %d frames on '%s'.\n", frames, ip.runtimeName);
    } else if (!ready) {
        printf("\nPARTIAL: session created but never reached READY in 15 s\n");
        printf("(headset idle/standby? wake it and rerun)\n");
    }

    xrDestroySession(session);
    context->Release();
    device->Release();
    if (found) found->Release();
    factory->Release();
    xrDestroyInstance(g_instance);
    return pass ? 0 : 2;
}
