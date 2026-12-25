/* OpenXR session, frames, layers and controllers. The interface and its threads: dah_xr.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dah_xr.h"

int dah_xr_wanted(void)
{
    const char *e = getenv("DAH_XR");
    return e && e[0] && e[0] != '0';
}

#ifndef DAH_HAVE_XR

SDL_GPUDevice *dah_xr_create_device(void)
{
    fprintf(stderr, "[XR] this build has no OpenXR (-DDAH_SDL3_XR=ON); playing flat\n");
    return NULL;
}
int  dah_xr_start(SDL_GPUDevice *dev) { (void)dev; return 0; }
int  dah_xr_frame_begin(DahXrFrame *f) { memset(f, 0, sizeof *f); return 0; }
int  dah_xr_put_eye(SDL_GPUCommandBuffer *cmd, int eye, SDL_GPUTexture *src, uint32_t pose_id)
{ (void)cmd; (void)eye; (void)src; (void)pose_id; return 0; }
int  dah_xr_put_panel(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *src, uint32_t w, uint32_t h, int alpha)
{ (void)cmd; (void)src; (void)w; (void)h; (void)alpha; return 0; }
int  dah_xr_frame_end(SDL_GPUCommandBuffer *cmd) { (void)cmd; return 0; }
void dah_xr_stop(void) {}
void dah_xr_quit(void) {}
DahXrState dah_xr_state(void) { return DAH_XR_OFF; }
void dah_xr_recentre(void) {}
void dah_xr_set_scale(float u) { (void)u; }
void dah_xr_touch(DahTouchState *out) { memset(out, 0, sizeof *out); }
void dah_xr_rumble(float l, float r) { (void)l; (void)r; }

#else

#include <pthread.h>
#include <openxr/openxr.h>          /* SDL's own copy (CMakeLists.txt) */
#include <SDL3/SDL.h>
#include <SDL3/SDL_openxr.h>
#include "dah_xr_gpu.h"
#include "dah_xr_math.h"

#define XLOG(...) fprintf(stderr, "[XR] " __VA_ARGS__)

#define XR_FUNCS(X) \
    X(xrResultToString) X(xrPollEvent) X(xrGetInstanceProperties) X(xrGetSystemProperties) \
    X(xrDestroyInstance) \
    X(xrEnumerateViewConfigurationViews) X(xrBeginSession) X(xrEndSession) X(xrDestroySession) \
    X(xrCreateReferenceSpace) X(xrDestroySpace) X(xrLocateSpace) \
    X(xrWaitFrame) X(xrBeginFrame) X(xrEndFrame) X(xrLocateViews) \
    X(xrAcquireSwapchainImage) X(xrWaitSwapchainImage) X(xrReleaseSwapchainImage) \
    X(xrStringToPath) X(xrCreateActionSet) X(xrDestroyActionSet) X(xrCreateAction) \
    X(xrSuggestInteractionProfileBindings) X(xrAttachSessionActionSets) X(xrSyncActions) \
    X(xrGetActionStateBoolean) X(xrGetActionStateFloat) X(xrGetActionStateVector2f) \
    X(xrGetCurrentInteractionProfile) X(xrPathToString) \
    X(xrApplyHapticFeedback) X(xrStopHapticFeedback)
#define X(n) static PFN_##n p_##n;
XR_FUNCS(X)
#undef X

/* What other threads read or ask for. */
static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;
static DahXrState s_state = DAH_XR_OFF;
static DahTouchState s_touch;
static float s_rumble[2];
static float s_scale;               /* game units per metre; 0 = not known */
static int s_recentre;

/* The XR thread's own. */
typedef struct {
    XrSwapchain h;
    SDL_GPUTexture **img;
    uint32_t w, h_px, index;
    int acquired;                   /* since the last xrEndFrame: release after the submit */
    int filled;                     /* has shown a picture */
} Chain;

static SDL_GPUDevice *s_dev;
static XrInstance s_inst;
static XrSystemId s_sys;
static XrSession s_ses;
static XrSpace s_local, s_view, s_space;    /* LOCAL, the head, LOCAL recentred */
static int s_running, s_in_frame;
static XrTime s_time, s_space_reset;
static int s_should_render;

/* The views of recent frames, by pose_id. They were located in s_space as it was then, which
 * recentring moves; `v` is the same poses in LOCAL, the space the layer is submitted in, so
 * an old picture stays where it was drawn. */
typedef struct {
    uint32_t id;
    XrPosef pose[2];
    XrFovf fov[2];
} Views;
static Views s_poses[DAH_XR_POSES];
static uint32_t s_pose_n;
static DahXrPose s_origin = { .qw = 1.0f };     /* of s_space, in LOCAL */
static struct { uint32_t id; XrPosef pose; XrFovf fov; int show; } s_eye_at[2];
static uint32_t s_eye_w, s_eye_h;
static SDL_GPUTextureFormat s_sc_format, s_src_format;
static Chain s_eye[2], s_panel;
static int s_panel_show, s_panel_alpha;
static float s_panel_dist = 2.0f, s_panel_width = 2.4f;   /* metres: comfort, not game data */
static unsigned long s_frames;

static const char *s_shot_dir;              /* DAH_XR_SHOT_DIR: what the headset was given */
static unsigned long s_shot_every = 300;

static XrActionSet s_set;
static XrAction s_a_btn, s_a_stick, s_a_trig, s_a_grip, s_a_haptic;
static XrAction s_a_face1, s_a_face2, s_a_menu;
static XrPath s_hand[2];

/* ---- the lock around the GPU queue ------------------------------------ */

static pthread_mutex_t s_gpu_mu = PTHREAD_MUTEX_INITIALIZER;
static int s_gpu_live;      /* set once, before any other thread has the device */

void dah_xr_gpu_lock(void)   { if (s_gpu_live) pthread_mutex_lock(&s_gpu_mu); }
void dah_xr_gpu_unlock(void) { if (s_gpu_live) pthread_mutex_unlock(&s_gpu_mu); }

/* An OpenXR call that may use the queue. */
#define XR_GPU(call) DAH_XR_LOCKED(XrResult, call)

/* ---- helpers ------------------------------------------------------------ */

static const char *res(XrResult r)
{
    static char b[XR_MAX_RESULT_STRING_SIZE];
    if (!p_xrResultToString || XR_FAILED(p_xrResultToString(s_inst, r, b)))
        snprintf(b, sizeof b, "%d", (int)r);
    return b;
}

/* 1 if it failed; the first few of each run of failures are logged. */
static int bad(XrResult r, const char *what)
{
    static int n;
    if (!XR_FAILED(r))
        return 0;
    if (n++ < 20)
        XLOG("%s failed: %s\n", what, res(r));
    return 1;
}

static void set_state(DahXrState st)
{
    static const char *const name[] = { "off", "idle", "hidden", "visible", "focused", "ended" };
    pthread_mutex_lock(&s_mu);
    if (st != s_state) {
        s_state = st;
        XLOG("session %s (after %lu frames)\n", name[st], s_frames);
    }
    if (st != DAH_XR_FOCUSED)
        memset(&s_touch, 0, sizeof s_touch);      /* nothing stays pressed */
    pthread_mutex_unlock(&s_mu);
}

/* ---- start --------------------------------------------------------------- */

SDL_GPUDevice *dah_xr_create_device(void)
{
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_GPUDevice *dev;

    /* The loader otherwise adds its own lines when there is no runtime. */
    SDL_setenv_unsafe("XR_LOADER_DEBUG", "none", 0);
    SDL_SetStringProperty(p, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, "vulkan");
    SDL_SetBooleanProperty(p, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
    /* SDL's debug mode is left off: it asserts on the copy from the picture's UNORM format to
     * the swapchain's sRGB one, which Vulkan allows and dah_xr_put_* relies on. */
    SDL_SetBooleanProperty(p, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false);
    SDL_SetBooleanProperty(p, SDL_PROP_GPU_DEVICE_CREATE_XR_ENABLE_BOOLEAN, true);
    SDL_SetPointerProperty(p, SDL_PROP_GPU_DEVICE_CREATE_XR_INSTANCE_POINTER, &s_inst);
    SDL_SetPointerProperty(p, SDL_PROP_GPU_DEVICE_CREATE_XR_SYSTEM_ID_POINTER, &s_sys);
    SDL_SetStringProperty(p, SDL_PROP_GPU_DEVICE_CREATE_XR_APPLICATION_NAME_STRING, "dah_recomp");
#ifdef __ANDROID__
    /* For the clock speeds (clocks_ask). An instance is refused outright for an extension the
     * runtime does not have, so then once more without. */
    static const char *const names[] = { XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME };
    SDL_SetPointerProperty(p, SDL_PROP_GPU_DEVICE_CREATE_XR_EXTENSION_NAMES_POINTER, (void *)names);
    SDL_SetNumberProperty(p, SDL_PROP_GPU_DEVICE_CREATE_XR_EXTENSION_COUNT_NUMBER, 1);
    dev = SDL_CreateGPUDeviceWithProperties(p);
    if (!dev) {
        XLOG("not with " XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME " (%s)\n", SDL_GetError());
        s_inst = XR_NULL_HANDLE;
        SDL_SetNumberProperty(p, SDL_PROP_GPU_DEVICE_CREATE_XR_EXTENSION_COUNT_NUMBER, 0);
        dev = SDL_CreateGPUDeviceWithProperties(p);
    }
#else
    dev = SDL_CreateGPUDeviceWithProperties(p);
#endif
    SDL_DestroyProperties(p);
    if (!dev || !s_inst) {
        XLOG("no OpenXR runtime or headset (%s); playing flat\n", SDL_GetError());
        if (dev)
            SDL_DestroyGPUDevice(dev);
        s_inst = XR_NULL_HANDLE;
        return NULL;
    }
    s_gpu_live = 1;
    return dev;
}

static XrAction action(XrActionType type, const char *name, const char *label)
{
    XrActionCreateInfo ci = { .type = XR_TYPE_ACTION_CREATE_INFO };
    XrAction a = XR_NULL_HANDLE;
    SDL_strlcpy(ci.actionName, name, sizeof ci.actionName);
    SDL_strlcpy(ci.localizedActionName, label, sizeof ci.localizedActionName);
    ci.actionType = type;
    ci.countSubactionPaths = 2;
    ci.subactionPaths = s_hand;
    bad(p_xrCreateAction(s_set, &ci, &a), name);
    return a;
}

typedef struct { XrAction *a; const char *path; } Bind;

static void suggest(const char *profile, const Bind *b, int n)
{
    XrActionSuggestedBinding sb[24];
    XrInteractionProfileSuggestedBinding si = {
        .type = XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING, .suggestedBindings = sb };
    int i;
    for (i = 0; i < n; i++) {
        sb[i].action = *b[i].a;
        p_xrStringToPath(s_inst, b[i].path, &sb[i].binding);
    }
    si.countSuggestedBindings = (uint32_t)n;
    p_xrStringToPath(s_inst, profile, &si.interactionProfile);
    bad(p_xrSuggestInteractionProfileBindings(s_inst, &si), profile);
}

static int actions_init(void)
{
    /* Touch: what the mapping (issue 064) needs. Face 1 is X or A, face 2 is Y or B. */
    static const Bind touch[] = {
        { &s_a_face1, "/user/hand/left/input/x/click" },
        { &s_a_face1, "/user/hand/right/input/a/click" },
        { &s_a_face2, "/user/hand/left/input/y/click" },
        { &s_a_face2, "/user/hand/right/input/b/click" },
        { &s_a_menu,  "/user/hand/left/input/menu/click" },
        { &s_a_btn,   "/user/hand/left/input/thumbstick/click" },
        { &s_a_btn,   "/user/hand/right/input/thumbstick/click" },
        { &s_a_stick, "/user/hand/left/input/thumbstick" },
        { &s_a_stick, "/user/hand/right/input/thumbstick" },
        { &s_a_trig,  "/user/hand/left/input/trigger/value" },
        { &s_a_trig,  "/user/hand/right/input/trigger/value" },
        { &s_a_grip,  "/user/hand/left/input/squeeze/value" },
        { &s_a_grip,  "/user/hand/right/input/squeeze/value" },
        { &s_a_haptic, "/user/hand/left/output/haptic" },
        { &s_a_haptic, "/user/hand/right/output/haptic" },
    };
    /* The Windows headsets' controllers: no face buttons, so not enough to play, but it is
     * what Monado's simulated pair is, and so how this code is tested without a headset. */
    static const Bind wmr[] = {
        { &s_a_menu,  "/user/hand/left/input/menu/click" },
        { &s_a_btn,   "/user/hand/left/input/thumbstick/click" },
        { &s_a_btn,   "/user/hand/right/input/thumbstick/click" },
        { &s_a_stick, "/user/hand/left/input/thumbstick" },
        { &s_a_stick, "/user/hand/right/input/thumbstick" },
        { &s_a_trig,  "/user/hand/left/input/trigger/value" },
        { &s_a_trig,  "/user/hand/right/input/trigger/value" },
        { &s_a_grip,  "/user/hand/left/input/squeeze/click" },
        { &s_a_grip,  "/user/hand/right/input/squeeze/click" },
        { &s_a_haptic, "/user/hand/left/output/haptic" },
        { &s_a_haptic, "/user/hand/right/output/haptic" },
    };
    XrActionSetCreateInfo ci = { .type = XR_TYPE_ACTION_SET_CREATE_INFO,
                                 .actionSetName = "game", .localizedActionSetName = "Game" };
    XrSessionActionSetsAttachInfo at = { .type = XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO,
                                         .countActionSets = 1, .actionSets = &s_set };

    p_xrStringToPath(s_inst, "/user/hand/left", &s_hand[0]);
    p_xrStringToPath(s_inst, "/user/hand/right", &s_hand[1]);
    if (bad(p_xrCreateActionSet(s_inst, &ci, &s_set), "xrCreateActionSet"))
        return 0;
    s_a_face1  = action(XR_ACTION_TYPE_BOOLEAN_INPUT, "lower_button", "X and A");
    s_a_face2  = action(XR_ACTION_TYPE_BOOLEAN_INPUT, "upper_button", "Y and B");
    s_a_menu   = action(XR_ACTION_TYPE_BOOLEAN_INPUT, "menu", "Menu");
    s_a_btn    = action(XR_ACTION_TYPE_BOOLEAN_INPUT, "stick_click", "Stick click");
    s_a_stick  = action(XR_ACTION_TYPE_VECTOR2F_INPUT, "stick", "Stick");
    s_a_trig   = action(XR_ACTION_TYPE_FLOAT_INPUT, "trigger", "Trigger");
    s_a_grip   = action(XR_ACTION_TYPE_FLOAT_INPUT, "grip", "Grip");
    s_a_haptic = action(XR_ACTION_TYPE_VIBRATION_OUTPUT, "vibration", "Vibration");
    suggest("/interaction_profiles/oculus/touch_controller", touch, SDL_arraysize(touch));
    suggest("/interaction_profiles/microsoft/motion_controller", wmr, SDL_arraysize(wmr));
    return !bad(p_xrAttachSessionActionSets(s_ses, &at), "xrAttachSessionActionSets");
}

static XrSpace ref_space(XrReferenceSpaceType type, const DahXrPose *at)
{
    XrReferenceSpaceCreateInfo ci = { .type = XR_TYPE_REFERENCE_SPACE_CREATE_INFO,
                                      .referenceSpaceType = type,
                                      .poseInReferenceSpace.orientation.w = 1.0f };
    XrSpace s = XR_NULL_HANDLE;
    if (at)
        memcpy(&ci.poseInReferenceSpace, at, sizeof ci.poseInReferenceSpace);
    bad(p_xrCreateReferenceSpace(s_ses, &ci, &s), "xrCreateReferenceSpace");
    return s;
}

static int pick_format(void)
{
    /* sRGB images, so the runtime reads the game's already encoded colours as what they are.
     * The caller's picture has the UNORM twin and is copied byte for byte. */
    static const SDL_GPUTextureFormat want[][2] = {
        { SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM },
        { SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM },
    };
    int n = 0, i, k;
    SDL_GPUTextureFormat *f = SDL_GetGPUXRSwapchainFormats(s_dev, s_ses, &n);
    for (k = 0; f && k < 2; k++)
        for (i = 0; i < n; i++)
            if (f[i] == want[k][0]) {
                s_sc_format = want[k][0];
                s_src_format = want[k][1];
                SDL_free(f);
                return 1;
            }
    SDL_free(f);
    XLOG("the runtime offers no 8-bit sRGB image format\n");
    return 0;
}

int dah_xr_start(SDL_GPUDevice *dev)
{
    PFN_xrGetInstanceProcAddr gipa;
    XrSessionCreateInfo sci = { .type = XR_TYPE_SESSION_CREATE_INFO };
    XrInstanceProperties ip = { .type = XR_TYPE_INSTANCE_PROPERTIES };
    XrSystemProperties sp = { .type = XR_TYPE_SYSTEM_PROPERTIES };
    XrViewConfigurationView v[2] = { { .type = XR_TYPE_VIEW_CONFIGURATION_VIEW },
                                     { .type = XR_TYPE_VIEW_CONFIGURATION_VIEW } };
    uint32_t n = 0;
    const char *e;

    if (!s_inst || s_ses)
        return 0;
    s_dev = dev;
    gipa = (PFN_xrGetInstanceProcAddr)SDL_OpenXR_GetXrGetInstanceProcAddr();
    if (!gipa)
        return 0;
#define X(fn) \
    if (XR_FAILED(gipa(s_inst, #fn, (PFN_xrVoidFunction *)&p_##fn)) || !p_##fn) { \
        XLOG("the runtime has no " #fn "; playing flat\n"); \
        return 0; \
    }
    XR_FUNCS(X)
#undef X
    p_xrGetInstanceProperties(s_inst, &ip);
    p_xrGetSystemProperties(s_inst, s_sys, &sp);
    if (bad(p_xrEnumerateViewConfigurationViews(s_inst, s_sys,
                XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &n, v), "view configuration") || n != 2) {
        XLOG("no stereo view (%u views); playing flat\n", n);
        return 0;
    }
    /* One size for both eyes, so the caller needs one set of targets. */
    s_eye_w = SDL_max(v[0].recommendedImageRectWidth, v[1].recommendedImageRectWidth);
    s_eye_h = SDL_max(v[0].recommendedImageRectHeight, v[1].recommendedImageRectHeight);
    if (bad(XR_GPU(SDL_CreateGPUXRSession(s_dev, &sci, &s_ses)), "SDL_CreateGPUXRSession")) {
        s_ses = XR_NULL_HANDLE;
        return 0;
    }
    if (!pick_format() || !(s_local = ref_space(XR_REFERENCE_SPACE_TYPE_LOCAL, NULL)) ||
        !(s_view = ref_space(XR_REFERENCE_SPACE_TYPE_VIEW, NULL)) ||
        !(s_space = ref_space(XR_REFERENCE_SPACE_TYPE_LOCAL, NULL))) {
        dah_xr_stop();
        return 0;
    }
    if (!actions_init())
        XLOG("no controllers\n");
    if ((e = getenv("DAH_XR_SCALE")) && *e)
        dah_xr_set_scale((float)atof(e));
    if ((e = getenv("DAH_XR_PANEL")) && *e)        /* distance,width in metres */
        sscanf(e, "%f,%f", &s_panel_dist, &s_panel_width);
    s_shot_dir = getenv("DAH_XR_SHOT_DIR");
    if (s_shot_dir && !*s_shot_dir)
        s_shot_dir = NULL;
    if ((e = getenv("DAH_XR_SHOT_EVERY")) && atol(e) > 0)
        s_shot_every = (unsigned long)atol(e);
    dah_xr_recentre();                             /* start facing the game, wherever the head is */
    XLOG("%s, %s: %ux%u per eye, %s images; scale %s\n", ip.runtimeName, sp.systemName,
         s_eye_w, s_eye_h, s_sc_format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB ? "BGRA" : "RGBA",
         s_scale > 0 ? "set" : "NOT set (DAH_XR_SCALE): the picture stays on the panel");
    set_state(DAH_XR_IDLE);
    return 1;
}

/* ---- images --------------------------------------------------------------- */

static void chain_free(Chain *c)
{
    if (c->h)
        XR_GPU(SDL_DestroyGPUXRSwapchain(s_dev, c->h, c->img));
    memset(c, 0, sizeof *c);
}

/* Size it, and acquire this frame's image. */
static int chain_next(Chain *c, uint32_t w, uint32_t h)
{
    XrSwapchainImageWaitInfo wi = { .type = XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO,
                                    .timeout = XR_INFINITE_DURATION };
    if (c->acquired)
        return 0;                                  /* twice in one frame */
    if (c->h && (c->w != w || c->h_px != h))
        chain_free(c);
    if (!c->h) {
        XrSwapchainCreateInfo ci = { .type = XR_TYPE_SWAPCHAIN_CREATE_INFO,
            .usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT |
                          XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT |
                          (s_shot_dir ? XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT : 0),
            .sampleCount = 1, .width = w, .height = h, .faceCount = 1, .arraySize = 1, .mipCount = 1 };
        if (bad(XR_GPU(SDL_CreateGPUXRSwapchain(s_dev, s_ses, &ci, s_sc_format, &c->h, &c->img)),
                "SDL_CreateGPUXRSwapchain")) {
            memset(c, 0, sizeof *c);
            return 0;
        }
        c->w = w; c->h_px = h;
    }
    if (bad(XR_GPU(p_xrAcquireSwapchainImage(c->h, NULL, &c->index)), "xrAcquireSwapchainImage"))
        return 0;
    c->acquired = 1;
    return !bad(p_xrWaitSwapchainImage(c->h, &wi), "xrWaitSwapchainImage");
}

static int put(SDL_GPUCommandBuffer *cmd, Chain *c, SDL_GPUTexture *src, uint32_t w, uint32_t h)
{
    SDL_GPUCopyPass *cp;
    if (!s_in_frame || !s_should_render || !cmd || !src || !w || !h || !chain_next(c, w, h))
        return 0;
    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_CopyGPUTextureToTexture(cp, &(SDL_GPUTextureLocation){ .texture = src },
                                &(SDL_GPUTextureLocation){ .texture = c->img[c->index] }, w, h, 1, false);
    SDL_EndGPUCopyPass(cp);
    c->filled = 1;
    return 1;
}

int dah_xr_put_eye(SDL_GPUCommandBuffer *cmd, int eye, SDL_GPUTexture *src, uint32_t pose_id)
{
    const Views *v;
    if (eye < 0 || eye > 1 || !s_in_frame)
        return 0;
    if (!src) {
        if (!s_eye[eye].filled || (pose_id && pose_id != s_eye_at[eye].id))
            return 0;
        s_eye_at[eye].show = 1;
        return 1;
    }
    v = &s_poses[pose_id % DAH_XR_POSES];
    if (!pose_id || v->id != pose_id) {
        static int once;
        if (!once++)
            XLOG("eye picture with pose %u, unknown or older than %d frames (now at %u): "
                 "the last pair stays\n", pose_id, DAH_XR_POSES, s_pose_n);
        s_eye_at[eye].show = s_eye[eye].filled;
        return 0;
    }
    if (!put(cmd, &s_eye[eye], src, s_eye_w, s_eye_h))
        return 0;
    s_eye_at[eye].id = pose_id;
    s_eye_at[eye].pose = v->pose[eye];
    s_eye_at[eye].fov = v->fov[eye];
    s_eye_at[eye].show = 1;
    return 1;
}

int dah_xr_put_panel(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *src, uint32_t w, uint32_t h, int alpha)
{
    if (!s_in_frame)
        return 0;
    if (src ? !put(cmd, &s_panel, src, w, h) : !s_panel.filled)
        return 0;
    s_panel_show = 1;
    s_panel_alpha = alpha;
    return 1;
}

/* DAH_XR_SHOT_DIR: the swapchain images themselves, read back after the copy. */
static void shot_save(SDL_GPUTransferBuffer *tb, uint32_t w, uint32_t h, const char *name)
{
    char path[512];
    void *px = SDL_MapGPUTransferBuffer(s_dev, tb, false);
    SDL_Surface *sf = px ? SDL_CreateSurfaceFrom((int)w, (int)h,
        s_src_format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ? SDL_PIXELFORMAT_BGRX32
                                                             : SDL_PIXELFORMAT_RGBX32,
        px, (int)w * 4) : NULL;
    SDL_CreateDirectory(s_shot_dir);
    snprintf(path, sizeof path, "%s/xr%06lu-%s.png", s_shot_dir, s_frames, name);
    if (!sf || !SDL_SavePNG(sf, path))
        XLOG("%s: %s\n", path, SDL_GetError());
    else
        XLOG("saved %s\n", path);
    SDL_DestroySurface(sf);
    if (px)
        SDL_UnmapGPUTransferBuffer(s_dev, tb);
}

static int submit(SDL_GPUCommandBuffer *cmd)
{
    static const char *const name[3] = { "left", "right", "panel" };
    Chain *const c[3] = { &s_eye[0], &s_eye[1], &s_panel };
    SDL_GPUTransferBuffer *tb[3] = { 0 };
    SDL_GPUFence *f;
    int i;

    if (!s_shot_dir || s_frames % s_shot_every)
        return SDL_SubmitGPUCommandBuffer(cmd);
    for (i = 0; i < 3; i++)
        if (c[i]->acquired) {
            SDL_GPUCopyPass *cp;
            tb[i] = SDL_CreateGPUTransferBuffer(s_dev, &(SDL_GPUTransferBufferCreateInfo){
                .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = c[i]->w * c[i]->h_px * 4 });
            if (!tb[i])
                continue;
            cp = SDL_BeginGPUCopyPass(cmd);
            SDL_DownloadFromGPUTexture(cp,
                &(SDL_GPUTextureRegion){ .texture = c[i]->img[c[i]->index],
                                         .w = c[i]->w, .h = c[i]->h_px, .d = 1 },
                &(SDL_GPUTextureTransferInfo){ .transfer_buffer = tb[i] });
            SDL_EndGPUCopyPass(cp);
        }
    f = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (f)
        SDL_WaitForGPUFences(s_dev, true, &f, 1);
    for (i = 0; i < 3; i++)
        if (tb[i]) {
            if (f)
                shot_save(tb[i], c[i]->w, c[i]->h_px, name[i]);
            SDL_ReleaseGPUTransferBuffer(s_dev, tb[i]);
        }
    if (f)
        SDL_ReleaseGPUFence(s_dev, f);
    return f != NULL;
}

/* ---- the session ----------------------------------------------------------- */

void dah_xr_stop(void)
{
    if (!s_ses)
        return;
    SDL_WaitForGPUIdle(s_dev);
    chain_free(&s_eye[0]);
    chain_free(&s_eye[1]);
    chain_free(&s_panel);
    XR_GPU(p_xrDestroySession(s_ses));             /* its spaces go with it */
    if (s_set)
        p_xrDestroyActionSet(s_set);
    s_ses = XR_NULL_HANDLE;
    s_set = XR_NULL_HANDLE;
    s_local = s_view = s_space = XR_NULL_HANDLE;
    s_running = s_in_frame = 0;
    set_state(DAH_XR_ENDED);
}

void dah_xr_quit(void)
{
    dah_xr_stop();
    if (s_inst && p_xrDestroyInstance)
        p_xrDestroyInstance(s_inst);
    s_inst = XR_NULL_HANDLE;
}

/* Ask the headset for the highest clocks it can hold; it still lowers them when it gets hot. */
static void clocks_ask(void)
{
#ifdef __ANDROID__
    PFN_xrGetInstanceProcAddr gipa = (PFN_xrGetInstanceProcAddr)SDL_OpenXR_GetXrGetInstanceProcAddr();
    PFN_xrPerfSettingsSetPerformanceLevelEXT set = NULL;
    if (!gipa || XR_FAILED(gipa(s_inst, "xrPerfSettingsSetPerformanceLevelEXT", (PFN_xrVoidFunction *)&set)) || !set)
        return;
    const XrResult c = set(s_ses, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
    const XrResult g = set(s_ses, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
    XLOG("asked for high clocks: processor %s, graphics %s\n", XR_FAILED(c) ? "refused" : "yes", XR_FAILED(g) ? "refused" : "yes");
#endif
}

static void state_changed(XrSessionState st)
{
    switch (st) {
    case XR_SESSION_STATE_READY: {
        XrSessionBeginInfo bi = { .type = XR_TYPE_SESSION_BEGIN_INFO,
            .primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO };
        s_running = !bad(p_xrBeginSession(s_ses, &bi), "xrBeginSession");
        if (s_running)
            clocks_ask();
        break;
    }
    case XR_SESSION_STATE_SYNCHRONIZED: set_state(DAH_XR_HIDDEN); break;
    case XR_SESSION_STATE_VISIBLE:      set_state(DAH_XR_VISIBLE); break;
    case XR_SESSION_STATE_FOCUSED:      set_state(DAH_XR_FOCUSED); break;
    case XR_SESSION_STATE_STOPPING:     /* headset off: may become READY again */
        s_running = 0;
        bad(XR_GPU(p_xrEndSession(s_ses)), "xrEndSession");
        set_state(DAH_XR_IDLE);
        break;
    case XR_SESSION_STATE_EXITING:
    case XR_SESSION_STATE_LOSS_PENDING:
        dah_xr_stop();
        break;
    default: break;                                /* IDLE: wait for READY */
    }
}

static void log_profile(void)
{
    int i;
    for (i = 0; i < 2; i++) {
        XrInteractionProfileState ps = { .type = XR_TYPE_INTERACTION_PROFILE_STATE };
        char b[XR_MAX_PATH_LENGTH] = "none";
        uint32_t n;
        if (XR_SUCCEEDED(p_xrGetCurrentInteractionProfile(s_ses, s_hand[i], &ps)) && ps.interactionProfile)
            p_xrPathToString(s_inst, ps.interactionProfile, sizeof b, &n, b);
        XLOG("%s controller: %s\n", i ? "right" : "left", b);
    }
}

static void poll_events(void)
{
    XrEventDataBuffer ev = { .type = XR_TYPE_EVENT_DATA_BUFFER };
    while (s_ses && p_xrPollEvent(s_inst, &ev) == XR_SUCCESS) {
        switch (ev.type) {
        case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED:
            state_changed(((XrEventDataSessionStateChanged *)&ev)->state);
            break;
        case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING:
            dah_xr_stop();
            break;
        case XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED:
            log_profile();
            break;
        case XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING: {
            /* The user recentred with the headset's own button: LOCAL is already where it
             * should be from that time on, so our offset goes. */
            const XrEventDataReferenceSpaceChangePending *c = (void *)&ev;
            if (c->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL)
                s_space_reset = c->changeTime;
            break;
        }
        default: break;
        }
        memset(&ev, 0, sizeof ev);
        ev.type = XR_TYPE_EVENT_DATA_BUFFER;
    }
}

/* ---- controllers ------------------------------------------------------------ */

static int get_bool(XrAction a, int hand, int *active)
{
    XrActionStateGetInfo gi = { .type = XR_TYPE_ACTION_STATE_GET_INFO, .action = a,
                                .subactionPath = s_hand[hand] };
    XrActionStateBoolean st = { .type = XR_TYPE_ACTION_STATE_BOOLEAN };
    if (XR_FAILED(p_xrGetActionStateBoolean(s_ses, &gi, &st)) || !st.isActive)
        return 0;
    *active = 1;
    return st.currentState != 0;
}

static float get_float(XrAction a, int hand, int *active)
{
    XrActionStateGetInfo gi = { .type = XR_TYPE_ACTION_STATE_GET_INFO, .action = a,
                                .subactionPath = s_hand[hand] };
    XrActionStateFloat st = { .type = XR_TYPE_ACTION_STATE_FLOAT };
    if (XR_FAILED(p_xrGetActionStateFloat(s_ses, &gi, &st)) || !st.isActive)
        return 0.0f;
    *active = 1;
    return st.currentState;
}

static void get_stick(int hand, float *x, float *y, int *active)
{
    XrActionStateGetInfo gi = { .type = XR_TYPE_ACTION_STATE_GET_INFO, .action = s_a_stick,
                                .subactionPath = s_hand[hand] };
    XrActionStateVector2f st = { .type = XR_TYPE_ACTION_STATE_VECTOR2F };
    if (XR_FAILED(p_xrGetActionStateVector2f(s_ses, &gi, &st)) || !st.isActive)
        return;
    *active = 1;
    *x = st.currentState.x;
    *y = st.currentState.y;
}

static void read_controllers(void)
{
    XrActiveActionSet as = { .actionSet = s_set };
    XrActionsSyncInfo si = { .type = XR_TYPE_ACTIONS_SYNC_INFO, .countActiveActionSets = 1,
                             .activeActionSets = &as };
    static float was[2];
    float rumble[2];
    DahTouchState t;
    XrResult r;
    int i;

    if (!s_set)
        return;
    memset(&t, 0, sizeof t);
    r = p_xrSyncActions(s_ses, &si);
    if (!bad(r, "xrSyncActions") && r != XR_SESSION_NOT_FOCUSED) {
        if (get_bool(s_a_face1, 1, &t.connected)) t.buttons |= DAH_TOUCH_A;
        if (get_bool(s_a_face2, 1, &t.connected)) t.buttons |= DAH_TOUCH_B;
        if (get_bool(s_a_face1, 0, &t.connected)) t.buttons |= DAH_TOUCH_X;
        if (get_bool(s_a_face2, 0, &t.connected)) t.buttons |= DAH_TOUCH_Y;
        if (get_bool(s_a_menu, 0, &t.connected))  t.buttons |= DAH_TOUCH_MENU;
        if (get_bool(s_a_btn, 0, &t.connected))   t.buttons |= DAH_TOUCH_LSTICK;
        if (get_bool(s_a_btn, 1, &t.connected))   t.buttons |= DAH_TOUCH_RSTICK;
        get_stick(0, &t.lx, &t.ly, &t.connected);
        get_stick(1, &t.rx, &t.ry, &t.connected);
        t.ltrigger = get_float(s_a_trig, 0, &t.connected);
        t.rtrigger = get_float(s_a_trig, 1, &t.connected);
        t.lgrip = get_float(s_a_grip, 0, &t.connected);
        t.rgrip = get_float(s_a_grip, 1, &t.connected);
    }
    pthread_mutex_lock(&s_mu);
    if (s_state != DAH_XR_FOCUSED)
        memset(&t, 0, sizeof t);
    s_touch = t;
    rumble[0] = s_rumble[0];
    rumble[1] = s_rumble[1];
    pthread_mutex_unlock(&s_mu);

    /* A held level, as on the pad: pulses longer than a frame, renewed every frame, so it
     * dies by itself if the game stops. */
    for (i = 0; i < 2; i++) {
        XrHapticActionInfo hi = { .type = XR_TYPE_HAPTIC_ACTION_INFO, .action = s_a_haptic,
                                  .subactionPath = s_hand[i] };
        if (rumble[i] > 0.0f && t.connected) {
            XrHapticVibration v = { .type = XR_TYPE_HAPTIC_VIBRATION, .duration = 100000000,
                                    .frequency = XR_FREQUENCY_UNSPECIFIED,
                                    .amplitude = SDL_min(rumble[i], 1.0f) };
            bad(p_xrApplyHapticFeedback(s_ses, &hi, (const XrHapticBaseHeader *)&v), "xrApplyHapticFeedback");
        } else if (was[i] > 0.0f)
            bad(p_xrStopHapticFeedback(s_ses, &hi), "xrStopHapticFeedback");
        was[i] = t.connected ? rumble[i] : 0.0f;
    }
}

/* ---- the frame ---------------------------------------------------------------- */

static void move_space(const DahXrPose *at)
{
    XrSpace n = ref_space(XR_REFERENCE_SPACE_TYPE_LOCAL, at);
    if (!n)
        return;
    p_xrDestroySpace(s_space);
    s_space = n;
    s_origin = at ? *at : (DahXrPose){ .qw = 1.0f };
}

static void recentre_if_asked(void)
{
    const XrSpaceLocationFlags need = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
                                      XR_SPACE_LOCATION_POSITION_VALID_BIT;
    XrSpaceLocation l = { .type = XR_TYPE_SPACE_LOCATION };
    DahXrPose head, at;
    int asked;

    if (s_space_reset && s_time >= s_space_reset) {
        s_space_reset = 0;
        move_space(NULL);
        XLOG("recentred by the headset\n");
    }
    pthread_mutex_lock(&s_mu);
    asked = s_recentre;
    pthread_mutex_unlock(&s_mu);
    if (!asked || bad(p_xrLocateSpace(s_view, s_local, s_time, &l), "xrLocateSpace") ||
        (l.locationFlags & need) != need)
        return;                                     /* not tracked yet: at a later frame */
    memcpy(&head, &l.pose, sizeof head);
    dah_xr_upright(&head, &at);
    move_space(&at);
    pthread_mutex_lock(&s_mu);
    s_recentre = 0;
    pthread_mutex_unlock(&s_mu);
    XLOG("recentred at %.3f %.3f %.3f m, turn %.1f degrees\n", at.px, at.py, at.pz,
         2.0 * SDL_atan2(at.qy, at.qw) * 180.0 / SDL_PI_D);
}

static int locate_views(XrView views[2])
{
    const XrViewStateFlags need = XR_VIEW_STATE_ORIENTATION_VALID_BIT |
                                  XR_VIEW_STATE_POSITION_VALID_BIT;
    XrViewLocateInfo li = { .type = XR_TYPE_VIEW_LOCATE_INFO,
        .viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
        .displayTime = s_time, .space = s_space };
    XrViewState vs = { .type = XR_TYPE_VIEW_STATE };
    uint32_t n = 0;
    memset(views, 0, 2 * sizeof *views);
    views[0].type = views[1].type = XR_TYPE_VIEW;
    return !bad(p_xrLocateViews(s_ses, &li, &vs, 2, &n, views), "xrLocateViews") && n == 2 &&
           (vs.viewStateFlags & need) == need;
}

int dah_xr_frame_begin(DahXrFrame *f)
{
    XrFrameState fs = { .type = XR_TYPE_FRAME_STATE };
    XrView views[2];
    float scale;
    int i;

    memset(f, 0, sizeof *f);
    f->eye_w = s_eye_w;
    f->eye_h = s_eye_h;
    f->format = s_src_format;
    if (s_ses)
        poll_events();
    if (!s_ses || !s_running) {
        SDL_Delay(10);
        return 0;
    }
    if (bad(p_xrWaitFrame(s_ses, NULL, &fs), "xrWaitFrame") ||
        bad(XR_GPU(p_xrBeginFrame(s_ses, NULL)), "xrBeginFrame")) {
        SDL_Delay(10);
        return 0;
    }
    s_in_frame = 1;
    s_time = fs.predictedDisplayTime;
    s_should_render = fs.shouldRender != 0;
    s_panel_show = s_eye_at[0].show = s_eye_at[1].show = 0;
    read_controllers();
    recentre_if_asked();

    pthread_mutex_lock(&s_mu);
    scale = s_scale;
    pthread_mutex_unlock(&s_mu);
    f->render = s_should_render;
    f->eyes = s_should_render && scale > 0.0f && locate_views(views);
    f->display_ns = fs.predictedDisplayTime;
    f->period_ns = fs.predictedDisplayPeriod;
    if (f->eyes) {
        Views *v;
        if (++s_pose_n == 0)                        /* 0 means none */
            s_pose_n = DAH_XR_POSES;
        v = &s_poses[s_pose_n % DAH_XR_POSES];
        f->pose_id = v->id = s_pose_n;
        for (i = 0; i < 2; i++) {
            DahXrPose p, in_local;
            memcpy(&p, &views[i].pose, sizeof p);
            dah_xr_eye(&p, views[i].fov.angleLeft, views[i].fov.angleRight,
                       views[i].fov.angleUp, views[i].fov.angleDown, scale, &f->eye[i]);
            dah_xr_compose(&s_origin, &p, &in_local);
            memcpy(&v->pose[i], &in_local, sizeof v->pose[i]);
            v->fov[i] = views[i].fov;
        }
    }
    return 1;
}

int dah_xr_frame_end(SDL_GPUCommandBuffer *cmd)
{
    Chain *const c[3] = { &s_eye[0], &s_eye[1], &s_panel };
    XrCompositionLayerProjectionView pv[2];
    XrCompositionLayerProjection proj = { .type = XR_TYPE_COMPOSITION_LAYER_PROJECTION,
        .space = s_local, .viewCount = 2, .views = pv };
    XrCompositionLayerQuad quad = { .type = XR_TYPE_COMPOSITION_LAYER_QUAD,
        .space = s_space, .eyeVisibility = XR_EYE_VISIBILITY_BOTH };
    const XrCompositionLayerBaseHeader *layers[2];
    XrFrameEndInfo ei = { .type = XR_TYPE_FRAME_END_INFO, .displayTime = s_time,
        .environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE, .layers = layers };
    int i, ok = 1, shown = 0;

    if (cmd && !submit(cmd)) {
        XLOG("submit failed: %s\n", SDL_GetError());
        ok = 0;
    }
    if (!s_in_frame)
        return 0;
    for (i = 0; i < 3; i++)
        if (c[i]->acquired) {
            if (bad(XR_GPU(p_xrReleaseSwapchainImage(c[i]->h, NULL)), "xrReleaseSwapchainImage"))
                ok = 0;
            c[i]->acquired = 0;
        }
    if (ok && s_should_render && s_eye_at[0].show && s_eye_at[1].show &&
        s_eye_at[0].id == s_eye_at[1].id) {
        shown |= 1;
        for (i = 0; i < 2; i++)
            pv[i] = (XrCompositionLayerProjectionView){
                .type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW,
                .pose = s_eye_at[i].pose, .fov = s_eye_at[i].fov,
                .subImage = { .swapchain = s_eye[i].h,
                              .imageRect.extent = { (int32_t)s_eye[i].w, (int32_t)s_eye[i].h_px } } };
        layers[ei.layerCount++] = (const XrCompositionLayerBaseHeader *)&proj;
    }
    if (ok && s_should_render && s_panel_show && s_panel.filled) {
        shown |= 2;
        quad.layerFlags = s_panel_alpha ? XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT |
                                          XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT : 0;
        quad.pose.orientation.w = 1.0f;
        quad.pose.position.z = -s_panel_dist;
        quad.size.width = s_panel_width;
        quad.size.height = s_panel_width * (float)s_panel.h_px / (float)s_panel.w;
        quad.subImage.swapchain = s_panel.h;
        quad.subImage.imageRect.extent.width = (int32_t)s_panel.w;
        quad.subImage.imageRect.extent.height = (int32_t)s_panel.h_px;
        layers[ei.layerCount++] = (const XrCompositionLayerBaseHeader *)&quad;
    }
    if (bad(XR_GPU(p_xrEndFrame(s_ses, &ei)), "xrEndFrame"))
        shown = 0;
    s_in_frame = 0;
    s_frames++;
    if (s_frames == 1 || s_frames % 3000 == 0)
        XLOG("%lu frames handed over; this one: %u layer(s)%s%s\n", s_frames, ei.layerCount,
             shown & 1 ? ", both eyes" : "", shown & 2 ? ", panel" : "");
    return shown;
}

/* ---- any thread ----------------------------------------------------------------- */

DahXrState dah_xr_state(void)
{
    DahXrState s;
    pthread_mutex_lock(&s_mu);
    s = s_state;
    pthread_mutex_unlock(&s_mu);
    return s;
}

void dah_xr_recentre(void)
{
    pthread_mutex_lock(&s_mu);
    s_recentre = 1;
    pthread_mutex_unlock(&s_mu);
}

void dah_xr_set_scale(float units_per_metre)
{
    pthread_mutex_lock(&s_mu);
    s_scale = units_per_metre;
    pthread_mutex_unlock(&s_mu);
}

void dah_xr_touch(DahTouchState *out)
{
    pthread_mutex_lock(&s_mu);
    *out = s_touch;
    pthread_mutex_unlock(&s_mu);
}

void dah_xr_rumble(float left, float right)
{
    pthread_mutex_lock(&s_mu);
    s_rumble[0] = left;
    s_rumble[1] = right;
    pthread_mutex_unlock(&s_mu);
}

#endif
