/*
 * WebGL2 back end for the NV2A pushbuffer executor, for the browser build
 * (tools/wasm_boot_build.sh WEB=1; issue 055). DAH_WASM_WEBGL=1 registers it.
 *
 * The executor hands a back end decoded work (nv2a_backend.h): surfaces and
 * clears, triangle batches already in surface pixels, the textures and the
 * register combiner each batch uses, and the flip. This draws that with WebGL2
 * on an OffscreenCanvas the executor's own thread creates (a nested worker can
 * own a WebGL context; it cannot reach the page's canvas), and at each flip
 * hands the page the finished frame: as an ImageBitmap of that canvas
 * (DAH_WEBGL_PRESENT, below), or read back into the guest surface the title
 * presents, which the page shows as it shows the CPU rasteriser's
 * (src/dah_fb_stub.c s_web_frame, web/render/src/game.ts).
 *
 * The model is the SDL3 back end, src/dah_gpu_draw.c, whose measured decisions
 * are kept and not repeated here: one target per surface ADDRESS sized from the
 * pitch (HUD clips are scissors, not surfaces), a surface sampled as a texture is
 * that target (feedback), depth normalised by SET_CLIP_MIN/MAX, perspective
 * divide restored for correct interpolation, culling off (the winding the
 * executor hands over is inconsistent), the stencil-as-colour shadow marks not
 * drawn, the alpha test and the register combiner in the fragment shader
 * (src/dah_rc_glsl.c, shared). NV2A's state words are OpenGL's own enums, so
 * blend, depth and stencil state pass straight to WebGL.
 *
 * Differences from the SDL3 back end, all toward what guest memory would hold:
 * targets keep their contents across frames, start from the guest surface's
 * bytes, and keep them when they grow; a partial clear clears only the channels
 * and the rectangle the title named.
 *
 * Row order: GL row y is surface row y (NDC y = 2*y/h - 1), so a target's rows,
 * texture uploads and glReadPixels all run top-down like guest memory.
 *
 * Vertex programs run on the GPU (draw_program; the toolkit's GLSL translation,
 * as the SDL3 back end), falling back to the executor's CPU route for a program
 * that does not translate or compile.
 *
 * Picture switches (docs/graphics-improvement-plan.md; the SDL3 back end's names
 * and meanings; each off is the output before them):
 *   DAH_GPU_RES_SCALE=1..4  targets this many times the guest's size; the game
 *                           still sees 640x480 (positions reach the GPU
 *                           normalised by the GUEST size, so only the viewport,
 *                           the scissor and what leaves the GPU change)
 *   DAH_GPU_MSAA=2|4|8      draws go to a multisampled twin of each target,
 *                           resolved into the target before it is read
 *   DAH_GPU_MIPS (on)       the title's own mip chains and SET_TEXTURE_FILTER
 *   DAH_GPU_TRILINEAR=1     chains made on the GPU for packed textures with none
 *   DAH_GPU_ANISO=2..16     anisotropic filtering where the filter is linear
 *   DAH_GPU_FXAA=1, DAH_GPU_CAS=0..1  FXAA and sharpening in the present pass
 *   DAH_GPU_A2C=1           with MSAA, alpha-tested draws (GREATER/GEQUAL, unblended)
 *                           antialias their cut-out edges by alpha to coverage
 * The page (tools/wasm/web_pre.js) turns them on as tools/play.sh does.
 *
 * DAH_WEBGL_PRESENT=1: at each flip the finished frame goes to the page as an
 * ImageBitmap of this context's canvas, at the target's own size (scaled,
 * resolved), so the picture never leaves the GPU. The read-back into guest memory
 * is then off (DAH_WEBGL_READBACK=1: on, filtered down to the guest's size): it
 * fed only the page, and beside the bitmap it cost 6-9 ms a flip at 2x with MSAA 4
 * on the farm (alone 0.5 ms). It cannot be made asynchronous here: WebGL signals a
 * fence only once the thread returns to its event loop, which this one never does.
 *
 * The present pass applies the title's gamma ramp, as the console's DAC does at
 * scanout (DAH_GAMMA=0: not); guest memory never gets it.
 *
 * Not yet: occlusion counts, the filter word's LOD bias (WebGL samplers have none).
 */
#ifdef __EMSCRIPTEN__

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/stat.h>

#include <emscripten.h>
#include <GLES3/gl3.h>

#include "nv2a_backend.h"
#include "dah_rc_glsl.h"
#include "nv2a_vsh_glsl.h"
#include "d3d/d3d8_swizzle.h"

/* Where a flip's time goes (DAH_WEBGL_CHECK=1): milliseconds and counts since the
 * last flip, logged for a flip that took over 50 ms. */
static struct { double compile, link, upload, hash, read, draw, inputs, uni; double bytes; unsigned ncompile, nlink, nupload, ntexnew; } s_ft;
/* and over each 300 flips: frame intervals by size, the time in the back end */
static struct { unsigned n, over34, over50, nlink; double sum, draw, read, inputs, uni, bytes, build; } s_fw;
#define FT_BEGIN() double ft0_ = emscripten_get_now()
#define FT_END(field) (s_ft.field += emscripten_get_now() - ft0_)

#define LOG(...) fprintf(stderr, "[WEBGL] " __VA_ARGS__)
/* DAH_WEBGL_CHECK=1: where each flip's time goes (wg_flip); =2 also glGetError after
 * each draw, the first 40 reported -- a round trip to the GPU process per draw, so
 * =2 makes the timing meaningless */
static int s_check = -1, s_checked;
#define CHECK(tag) do { \
    if (s_check < 0) s_check = getenv("DAH_WEBGL_CHECK") ? atoi(getenv("DAH_WEBGL_CHECK")) : 0; \
    if (s_check >= 2) { GLenum e_ = glGetError(); \
        if (e_ && s_checked++ < 40) LOG("GL error 0x%04X at %s (line %d)\n", e_, tag, __LINE__); } \
} while (0)

/* the switches above, read once in ready() */
static int s_scale = 1, s_msaa = 1, s_mips = 1, s_tril, s_aniso, s_present, s_readback = 1, s_a2c;
static float s_fxaa, s_cas;
static int env_int(const char *k, int dflt)
{
    const char *v = getenv(k);
    return v && v[0] ? atoi(v) : dflt;
}

extern uintptr_t g_xbox_mem_offset;
#define GUEST(va) ((uint8_t *)((uintptr_t)(uint32_t)(va) + g_xbox_mem_offset))
void dah_fb_flip_get(uint32_t *va, uint32_t *pitch, uint32_t *aa);

/* A WebGL2 context on an OffscreenCanvas of this thread's own. The page never
 * sees the canvas itself, only bitmaps taken from it (dwg_post_frame). */
EM_JS(int, dwg_make_context, (void), {
    try {
        var c = new OffscreenCanvas(16, 16);
        var h = GL.createContext(c, { majorVersion: 2, minorVersion: 0, alpha: true, depth: false,
                                      stencil: false, antialias: false, premultipliedAlpha: false,
                                      preserveDrawingBuffer: false, powerPreference: "high-performance" });
        if (!h) return 0;
        GL.makeContextCurrent(h);
        var gl = GL.currentContext.GLctx;
        err("[WEBGL] context: " + gl.getParameter(gl.VERSION) + ", " + gl.getParameter(gl.RENDERER));
        return h;
    } catch (e) {
        err("[WEBGL] no context: " + e);
        return 0;
    }
});

/* The canvas's size, and the frame on it to the page: this thread's messages go to
 * the runtime's worker, which passes {dahBitmap} on (tools/wasm/web_pre.js). */
EM_JS(void, dwg_canvas_size, (int w, int h), {
    var c = GL.currentContext.GLctx.canvas;
    if (c.width != w) c.width = w;
    if (c.height != h) c.height = h;
});
EM_JS(void, dwg_post_frame, (unsigned seq), {
    try {
        var b = GL.currentContext.GLctx.canvas.transferToImageBitmap();
        postMessage({ dahBitmap: b, seq: seq }, [b]);
    } catch (e) {
        if (!Module.dwgPostErr) { Module.dwgPostErr = 1; err("[WEBGL] frame not posted: " + e); }
    }
});
/* The context can be lost (GPU reset, memory pressure, the browser's own limits).
 * This thread never returns to its event loop, so the webglcontextlost event never
 * arrives: the flag is read at each flip instead (a property, no GPU round trip). */
EM_JS(int, dwg_lost, (void), {
    return GL.currentContext && GL.currentContext.GLctx.isContextLost() ? 1 : 0;
});

static int s_state;              /* 0 not tried, 1 up, -1 failed */
static unsigned long s_frame;    /* flips seen */
static unsigned long s_batches, s_cleared, s_refused;

/* ---------------------------------------------------------------- targets */

#define SURF_MAX 32
typedef struct {
    uint32_t va, w, h;              /* the guest's size */
    uint32_t pw, ph;                /* the GPU's: w, h times s_scale */
    GLuint tex, ds, fbo;            /* the target, single-sampled: what is sampled and read */
    GLuint mcol, mds, mfbo;         /* with MSAA, the multisampled twin draws go to */
    int dirty;                      /* the twin has draws the target has not */
    unsigned long used;
} Surf;
static Surf s_surf[SURF_MAX];
static unsigned long s_tick;
static int s_rebind;                /* a resolve moved the framebuffer binding */

#define DRAW_FBO(t) ((t)->mfbo ? (t)->mfbo : (t)->fbo)

/* MSAA: the twin's draws into the target, before anything reads the target. */
static void resolve(Surf *t)
{
    if (!t || !t->mfbo || !t->dirty)
        return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, t->mfbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, t->fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(0, 0, (GLint)t->pw, (GLint)t->ph, 0, 0, (GLint)t->pw, (GLint)t->ph,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    t->dirty = 0;
    s_rebind = 1;
}

/* A texture drawn over the bound framebuffer's viewport, unblended, by `prog` (0:
 * a plain copy): how a target starts from guest bytes or from its smaller self
 * when it is scaled or multisampled (a blit cannot write a multisampled
 * framebuffer in WebGL2), and the present pass. tex 0 only makes the quad. */
static GLuint s_copy_prog, s_copy_vao, s_copy_vbo;
static void copy_quad(GLuint tex, GLuint prog)
{
    if (!s_copy_prog) {
        static const char *vs =
            "#version 300 es\nin vec2 aP; out vec2 vT;\n"
            "void main() { vT = aP; gl_Position = vec4(aP * 2.0 - 1.0, 0.0, 1.0); }\n";
        static const char *fs =
            "#version 300 es\nprecision highp float;\nin vec2 vT; uniform sampler2D s; out vec4 o;\n"
            "void main() { o = texture(s, vT); }\n";
        static const float quad[12] = { 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 1 };
        GLuint a, b;
        extern GLuint wg_shader(GLenum, const char *);
        a = wg_shader(GL_VERTEX_SHADER, vs);
        b = wg_shader(GL_FRAGMENT_SHADER, fs);
        if (!a || !b) return;
        s_copy_prog = glCreateProgram();
        glAttachShader(s_copy_prog, a);
        glAttachShader(s_copy_prog, b);
        glBindAttribLocation(s_copy_prog, 0, "aP");
        glLinkProgram(s_copy_prog);
        glUseProgram(s_copy_prog);
        glUniform1i(glGetUniformLocation(s_copy_prog, "s"), 0);
        glGenVertexArrays(1, &s_copy_vao);
        glBindVertexArray(s_copy_vao);
        glGenBuffers(1, &s_copy_vbo);
        glBindBuffer(GL_ARRAY_BUFFER, s_copy_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, 0);
    }
    if (!tex || !s_copy_prog)
        return;
    glUseProgram(prog ? prog : s_copy_prog);
    glBindVertexArray(s_copy_vao);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glActiveTexture(GL_TEXTURE0);
    glBindSampler(0, 0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

static void surf_make(Surf *t, uint32_t va, uint32_t w, uint32_t h, uint32_t pitch, Surf *from)
{
    uint32_t pw = w * (uint32_t)s_scale, ph = h * (uint32_t)s_scale;
    glGenTextures(1, &t->tex);
    glBindTexture(GL_TEXTURE_2D, t->tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, (GLsizei)pw, (GLsizei)ph);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glGenFramebuffers(1, &t->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
    if (s_msaa > 1) {
        glGenRenderbuffers(1, &t->mcol);
        glBindRenderbuffer(GL_RENDERBUFFER, t->mcol);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, s_msaa, GL_RGBA8, (GLsizei)pw, (GLsizei)ph);
        glGenRenderbuffers(1, &t->mds);
        glBindRenderbuffer(GL_RENDERBUFFER, t->mds);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, s_msaa, GL_DEPTH24_STENCIL8, (GLsizei)pw, (GLsizei)ph);
        glGenFramebuffers(1, &t->mfbo);
        glBindFramebuffer(GL_FRAMEBUFFER, t->mfbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, t->mcol);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, t->mds);
    } else {
        glGenRenderbuffers(1, &t->ds);
        glBindRenderbuffer(GL_RENDERBUFFER, t->ds);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, (GLsizei)pw, (GLsizei)ph);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, t->ds);
    }
    t->va = va; t->w = w; t->h = h; t->pw = pw; t->ph = ph;
    t->dirty = 0;
    s_rebind = 1;
    if (from && !t->mfbo) {
        /* grown: keep what was drawn */
        glBindFramebuffer(GL_READ_FRAMEBUFFER, from->fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, t->fbo);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFF);
        glBlitFramebuffer(0, 0, (GLint)from->pw, (GLint)from->ph, 0, 0, (GLint)from->pw, (GLint)from->ph,
                          GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    } else if (from) {
        /* grown, multisampled: the colour kept by drawing the old target in; its
         * depth and stencil are not (no blit writes a multisampled framebuffer) */
        LOG("surface 0x%08X grew multisampled: colour kept, depth and stencil cleared\n", va);
        resolve(from);
        glBindFramebuffer(GL_FRAMEBUFFER, t->mfbo);
        glViewport(0, 0, (GLsizei)from->pw, (GLsizei)from->ph);
        copy_quad(from->tex, 0);
        glViewport(0, 0, (GLsizei)pw, (GLsizei)ph);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFF);
        glClearDepthf(1.0f);
        glClearStencil(0);
        glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        t->dirty = 1;
    } else {
        /* new: start from the guest surface, as the CPU rasteriser would */
        uint8_t *px = pitch >= w * 4 ? (uint8_t *)malloc((size_t)w * h * 4) : NULL;
        if (px) {
            for (uint32_t y = 0; y < h; y++) {
                const uint8_t *s = GUEST(va + y * pitch);
                uint8_t *d = px + (size_t)y * w * 4;
                for (uint32_t x = 0; x < w; x++, s += 4, d += 4) {
                    d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = s[3];
                }
            }
            if (pw == w && !t->mfbo) {
                glBindTexture(GL_TEXTURE_2D, t->tex);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)w, (GLsizei)h, GL_RGBA, GL_UNSIGNED_BYTE, px);
            } else {
                /* scaled or multisampled: through a guest-sized texture */
                GLuint tmp;
                glGenTextures(1, &tmp);
                glBindTexture(GL_TEXTURE_2D, tmp);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
                glBindFramebuffer(GL_FRAMEBUFFER, DRAW_FBO(t));
                glViewport(0, 0, (GLsizei)pw, (GLsizei)ph);
                copy_quad(tmp, 0);
                glDeleteTextures(1, &tmp);
                t->dirty = t->mfbo != 0;
            }
            free(px);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, DRAW_FBO(t));
        glDisable(GL_SCISSOR_TEST);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFF);
        glClearDepthf(1.0f);
        glClearStencil(0);
        glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }
}

static void surf_free(Surf *t)
{
    glDeleteFramebuffers(1, &t->fbo);
    glDeleteRenderbuffers(1, &t->ds);
    glDeleteTextures(1, &t->tex);
    if (t->mfbo) {
        glDeleteFramebuffers(1, &t->mfbo);
        glDeleteRenderbuffers(1, &t->mcol);
        glDeleteRenderbuffers(1, &t->mds);
    }
    memset(t, 0, sizeof *t);
}

/* The target for a surface: the whole buffer (width from the pitch when it is
 * plausible, else as far as the clip reaches; height as far as the clip
 * reaches), grown when a later clip reaches further. */
static Surf *surf_for(const Nv2aSurface *sc)
{
    uint32_t reach_w = sc->clip_x + sc->width, reach_h = sc->clip_y + sc->height;
    uint32_t pw = sc->pitch / 4, w = (pw >= reach_w && pw <= 4096) ? pw : reach_w, h = reach_h;
    Surf *t = NULL, *lru = &s_surf[0];
    int i;

    for (i = 0; i < SURF_MAX; i++) {
        if (s_surf[i].tex && s_surf[i].va == sc->color_va) { t = &s_surf[i]; break; }
        if (!lru->tex) continue;
        if (!s_surf[i].tex || s_surf[i].used < lru->used) lru = &s_surf[i];
    }
    if (t && (t->w < w || t->h < h)) {
        Surf old = *t;
        LOG("surface 0x%08X grows %ux%u -> %ux%u\n", t->va, t->w, t->h,
            w > t->w ? w : t->w, h > t->h ? h : t->h);
        surf_make(t, sc->color_va, w > old.w ? w : old.w, h > old.h ? h : old.h, sc->pitch, &old);
        surf_free(&old);
    } else if (!t) {
        t = lru;
        if (t->tex) {
            LOG("surface 0x%08X %ux%u evicted for 0x%08X\n", t->va, t->w, t->h, sc->color_va);
            surf_free(t);
        }
        surf_make(t, sc->color_va, w, h, sc->pitch, NULL);
    }
    t->used = ++s_tick;
    glBindFramebuffer(GL_FRAMEBUFFER, DRAW_FBO(t));
    glViewport(0, 0, (GLsizei)t->pw, (GLsizei)t->ph);
    {
        uint32_t x0 = sc->clip_x, y0 = sc->clip_y, k = (uint32_t)s_scale;
        uint32_t x1 = reach_w < t->w ? reach_w : t->w, y1 = reach_h < t->h ? reach_h : t->h;
        glEnable(GL_SCISSOR_TEST);
        glScissor((GLint)(x0 * k), (GLint)(y0 * k), (GLsizei)(x1 > x0 ? (x1 - x0) * k : 0),
                  (GLsizei)(y1 > y0 ? (y1 - y0) * k : 0));
    }
    s_rebind = 0;
    return t;
}

static Surf *surf_at(uint32_t va)
{
    for (int i = 0; i < SURF_MAX; i++)
        if (s_surf[i].tex && s_surf[i].va == va)
            return &s_surf[i];
    return NULL;
}

/* --------------------------------------------------------------- textures */

/* Guest bytes per texel of the NV097 colour formats (dah_gpu_draw.c). */
static uint32_t guest_bpp(uint32_t color)
{
    switch (color) {
    case 0x00: case 0x01: case 0x0B: case 0x13: case 0x19: case 0x1B: case 0x1F:
        return 1;
    case 0x02: case 0x03: case 0x04: case 0x05: case 0x10: case 0x11: case 0x17:
    case 0x1A: case 0x1C: case 0x1D: case 0x20: case 0x24: case 0x25: case 0x27:
    case 0x28: case 0x29: case 0x2C: case 0x30: case 0x31: case 0x32: case 0x35:
        return 2;
    case 0x06: case 0x07: case 0x12: case 0x1E: case 0x2E: case 0x2F: case 0x3A:
    case 0x3B:
        return 4;
    default:
        return 0;
    }
}

/* Level 0's guest bytes, the span a change is looked for in. */
static size_t guest_bytes(const Nv2aTexture *t)
{
    uint32_t block = d3d8_format_dxt_block_bytes(t->color), b = guest_bpp(t->color);
    if (block)
        return (size_t)((t->width + 3) / 4) * ((t->height + 3) / 4) * block;
    if (t->pitch && t->pitch >= t->width * b)
        return (size_t)t->pitch * t->height;
    return (size_t)t->width * t->height * b;
}

/* One level's guest bytes: NV2A keeps a swizzled or compressed texture's levels
 * one after another with no padding (xemu pgraph_get_texture_length). */
static size_t level_bytes(uint32_t color, uint32_t w, uint32_t h)
{
    uint32_t block = d3d8_format_dxt_block_bytes(color);
    if (block)
        return (size_t)((w + 3) / 4) * ((h + 3) / 4) * block;
    return (size_t)w * h * guest_bpp(color);
}

static uint32_t ilog2(uint32_t v)
{
    uint32_t r = 0;
    while (v > 1) { v >>= 1; r++; }
    return r;
}

/* A new texture's levels (dah_gpu_draw.c ddg_mip_levels and its trilinear rule):
 * the title's chain for a packed (swizzled or compressed) power-of-two texture,
 * less any level under 1x1; with DAH_GPU_TRILINEAR a full chain generated for
 * such a texture that has none; else 1. A linear texture (pitch) can be a render
 * target or a video frame, rewritten every frame: never. */
static void tex_levels(const Nv2aTexture *t, uint32_t *levels, int *gen)
{
    uint32_t top = (ilog2(t->width) > ilog2(t->height) ? ilog2(t->width) : ilog2(t->height)) + 1;
    *levels = 1; *gen = 0;
    if (!s_mips || t->pitch || (t->width & (t->width - 1)) || (t->height & (t->height - 1))) {
        if (s_check >= 1 && s_mips) {
            /* DAH_WEBGL_CHECK: a texture left with one level (no chain made), once per
             * format, size and pitch: where distant shimmer can remain */
            static uint32_t said[128];
            static int nsaid;
            uint32_t key = t->color << 24 ^ t->width << 12 ^ t->height ^ t->pitch << 20;
            int k;
            for (k = 0; k < nsaid && said[k] != key; k++) {}
            if (k == nsaid && nsaid < 128) {
                said[nsaid++] = key;
                LOG("one level: texture 0x%08X fmt 0x%02X %ux%u pitch %u filter 0x%08X (%s)\n",
                    t->offset, t->color, t->width, t->height, t->pitch, t->filter,
                    t->pitch ? "linear, has a pitch" : "not a power of two");
            }
        }
        return;
    }
    if (t->levels > 1)
        *levels = t->levels < top ? t->levels : top;
    else if (s_tril && (t->width > 1 || t->height > 1)) {
        *levels = top;
        *gen = 1;
    }
}

static uint64_t hash_bytes(const uint8_t *p, size_t n)
{
    uint64_t h = 0x9E3779B97F4A7C15ull ^ n, v;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        memcpy(&v, p + i, 8);
        h = (h ^ v) * 0x100000001B3ull;
        h ^= h >> 29;
    }
    for (; i < n; i++)
        h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

#define TEX_MAX 4096
#define TEX_PROBE 16
typedef struct {
    uint32_t offset, color, w, h, pitch;
    uint32_t levels;                /* GPU levels: the title's chain, generated, or 1 */
    int gen;                        /* levels 1.. made on the GPU from level 0 */
    uint64_t hash;
    unsigned long checked;          /* s_frame when the guest bytes were last hashed */
    GLuint tex;
} Tex;
static Tex s_tex[TEX_MAX];
static int s_tex_next;
static uint32_t *s_argb;
static size_t s_argb_cap;

/* Texture packs (issue 024). A texture's name is its content: the hash of level 0's
 * guest bytes with its format and size, 16 hex digits.
 *   DAH_TEX_DUMP=1: each texture, decoded, to /texdump/<name>_<w>x<h>.rgba once (RGBA
 *     bytes); the page downloads them as PNGs (tools/wasm/web_pre.js).
 *   /texpack/<name>.rgba (u32 width, u32 height, RGBA bytes), written by the page
 *     from a folder of <name>.png: used instead of the game's, at its own size, with
 *     a full mip chain. */
static uint64_t tex_name(const Tex *e)
{
    return e->hash ^ ((uint64_t)e->color << 52) ^ ((uint64_t)e->w << 26) ^ ((uint64_t)e->h << 13);
}
static int s_texdump = -1, s_texpack = -1;
static unsigned long s_ndumped, s_npacked;

static void tex_dump(const Tex *e, uint32_t w, uint32_t h, const void *rgba)
{
    static uint64_t *seen;
    static size_t nseen;
    uint64_t n = tex_name(e);
    char path[96];
    FILE *f;
    for (size_t i = 0; i < nseen; i++)
        if (seen[i] == n) return;
    if (nseen % 1024 == 0) {
        uint64_t *g = (uint64_t *)realloc(seen, (nseen + 1024) * sizeof *seen);
        if (!g) return;
        seen = g;
    }
    seen[nseen++] = n;
    mkdir("/texdump", 0755);
    snprintf(path, sizeof path, "/texdump/%016llx_%ux%u.rgba", (unsigned long long)n, w, h);
    if ((f = fopen(path, "wb"))) {
        fwrite(rgba, 4, (size_t)w * h, f);
        fclose(f);
        if (++s_ndumped % 100 == 1) LOG("texture dump: %lu so far (F4 downloads them)\n", s_ndumped);
    }
}

/* The pack's replacement, if it has one: uploaded with a generated chain. */
static int tex_from_pack(Tex *e)
{
    char path[64];
    uint32_t wh[2];
    uint8_t *px;
    FILE *f;
    snprintf(path, sizeof path, "/texpack/%016llx.rgba", (unsigned long long)tex_name(e));
    if (!(f = fopen(path, "rb")))
        return 0;
    if (fread(wh, 4, 2, f) != 2 || !wh[0] || !wh[1] || wh[0] > 8192 || wh[1] > 8192
        || !(px = (uint8_t *)malloc((size_t)wh[0] * wh[1] * 4))) {
        fclose(f);
        return 0;
    }
    if (fread(px, 4, (size_t)wh[0] * wh[1], f) != (size_t)wh[0] * wh[1]) {
        free(px); fclose(f);
        return 0;
    }
    fclose(f);
    glBindTexture(GL_TEXTURE_2D, e->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)wh[0], (GLsizei)wh[1], 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1000);
    free(px);
    if (++s_npacked % 50 == 1) LOG("texture pack: %lu replaced so far\n", s_npacked);
    return 1;
}

static int tex_upload_(Tex *e, const Nv2aTexture *t);
static int tex_upload(Tex *e, const Nv2aTexture *t)
{
    FT_BEGIN();
    int r = tex_upload_(e, t);
    FT_END(upload); s_ft.nupload++;
    return r;
}
static int tex_upload_(Tex *e, const Nv2aTexture *t)
{
    size_t n = (size_t)t->width * t->height;
    if (n > s_argb_cap) {
        free(s_argb);
        s_argb = (uint32_t *)malloc(n * 4);
        s_argb_cap = s_argb ? n : 0;
        if (!s_argb) return 0;
    }
    if (!nv2a_backend_decode_texture(t, s_argb))
        return 0;
    /* 0xAARRGGBB words -> R G B A bytes */
    for (size_t i = 0; i < n; i++) {
        uint32_t v = s_argb[i];
        s_argb[i] = ((v >> 16) & 0xFFu) | (v & 0xFF00u) | ((v & 0xFFu) << 16) | (v & 0xFF000000u);
    }
    if (s_texdump < 0) s_texdump = env_int("DAH_TEX_DUMP", 0);
    if (s_texdump)
        tex_dump(e, t->width, t->height, s_argb);
    if (s_texpack < 0) {
        struct stat st;
        s_texpack = stat("/texpack", &st) == 0;
        if (s_texpack) LOG("texture pack: /texpack present, replacements on\n");
    }
    if (s_texpack && tex_from_pack(e))
        return 1;
    glBindTexture(GL_TEXTURE_2D, e->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)t->width, (GLsizei)t->height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, s_argb);
    if (e->gen) {
        glGenerateMipmap(GL_TEXTURE_2D);
    } else if (e->levels > 1) {
        /* the title's own chain: each level after the last, decoded the same way */
        Nv2aTexture tl = *t;
        uint32_t lv, w = t->width, h = t->height;
        for (lv = 1; lv < e->levels; lv++) {
            tl.offset += (uint32_t)level_bytes(t->color, w, h);
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
            tl.width = w; tl.height = h; tl.levels = 1;
            if (!nv2a_backend_decode_texture(&tl, s_argb))
                break;
            for (size_t i = 0; i < (size_t)w * h; i++) {
                uint32_t v = s_argb[i];
                s_argb[i] = ((v >> 16) & 0xFFu) | (v & 0xFF00u) | ((v & 0xFFu) << 16) | (v & 0xFF000000u);
            }
            glTexImage2D(GL_TEXTURE_2D, (GLint)lv, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, s_argb);
        }
        if (lv < e->levels)
            e->levels = lv;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)e->levels - 1);
    return 1;
}

/* The GL texture for a stage: the render target at that address when the title
 * samples a surface it drew (and not the one being drawn now), else the guest
 * texture, decoded by the executor's own sampler and re-read when its bytes
 * change (looked at once a frame). */
static GLuint tex_for(const Nv2aTexture *t, const Surf *target)
{
    Tex *e = NULL;
    int i;
    Nv2aTexture lin;

    if (!t || !t->offset || !t->width || !t->height)
        return 0;
    /* The executor passes CONTROL1's pitch with every texture, but it is a row pitch
     * for linear formats only: a swizzled or compressed texture carries whatever the
     * last linear one set (the same texture was seen with 256, 512 and 2560). Taken at
     * its word it made such a texture look linear, so no mip chain was made for it,
     * and the cache kept one copy per stale pitch. */
    if (t->pitch && (d3d8_format_is_swizzled(t->color) || d3d8_format_dxt_block_bytes(t->color))) {
        lin = *t;
        lin.pitch = 0;
        t = &lin;
    }
    {
        Surf *s = surf_at(t->offset);
        if (s && s != target && s->w == t->width && s->h == t->height) {
            resolve(s);
            return s->tex;
        }
        if (s_check >= 1) {
            /* DAH_WEBGL_CHECK: a texture inside a render target that is not taken as
             * that target (another size, an offset into it, or the target being drawn),
             * once per address and size: what feedback the game does that this misses */
            static uint64_t said[256];
            static int nsaid;
            for (int i = 0; i < SURF_MAX; i++) {
                Surf *u = &s_surf[i];
                uint64_t key = (uint64_t)t->offset << 24 ^ (uint64_t)t->width << 12 ^ t->height;
                int k;
                if (!u->tex || t->offset < u->va || t->offset >= u->va + u->w * 4 * u->h)
                    continue;
                for (k = 0; k < nsaid && said[k] != key; k++) {}
                if (k < nsaid || nsaid == 256) break;
                said[nsaid++] = key;
                LOG("texture 0x%08X %ux%u fmt 0x%02X pitch %u inside target 0x%08X %ux%u (+%u bytes)%s at flip %lu\n",
                    t->offset, t->width, t->height, t->color, t->pitch, u->va, u->w, u->h, t->offset - u->va,
                    u == target ? ", the one being drawn" : "", s_frame);
                break;
            }
        }
    }
    if (!guest_bpp(t->color) && !d3d8_format_dxt_block_bytes(t->color))
        return 0;
    {
        /* The index from the top bits of a 64-bit product: textures sit on 2 KB
         * boundaries, and the low bits of (offset * odd) are then all zero, which
         * put every texture of one size and format in the same probe window. */
        uint64_t x = (uint64_t)t->offset * 0x9E3779B97F4A7C15ull
                   ^ (uint64_t)(t->color << 24 ^ t->width << 12 ^ t->height) * 0xC2B2AE3D27D4EB4Full;
        uint32_t k = (uint32_t)(x >> 40) % TEX_MAX;
        for (i = 0; i < TEX_PROBE; i++) {
            Tex *c = &s_tex[(k + (uint32_t)i) % TEX_MAX];
            if (c->tex && c->offset == t->offset && c->color == t->color && c->w == t->width
                && c->h == t->height && c->pitch == t->pitch) { e = c; break; }
        }
        if (!e) {
            for (i = 0; i < TEX_PROBE && !e; i++)
                if (!s_tex[(k + (uint32_t)i) % TEX_MAX].tex)
                    e = &s_tex[(k + (uint32_t)i) % TEX_MAX];
            if (!e)
                e = &s_tex[(k + (uint32_t)(s_tex_next++ % TEX_PROBE)) % TEX_MAX];
            if (e->tex)
                glDeleteTextures(1, &e->tex);
            memset(e, 0, sizeof *e);
            glGenTextures(1, &e->tex);
            e->offset = t->offset; e->color = t->color; e->w = t->width; e->h = t->height;
            e->pitch = t->pitch;
            tex_levels(t, &e->levels, &e->gen);
            e->checked = s_frame;
            s_ft.ntexnew++;
            e->hash = hash_bytes(GUEST(t->offset), guest_bytes(t));
            if (!tex_upload(e, t)) {
                glDeleteTextures(1, &e->tex);
                memset(e, 0, sizeof *e);
                return 0;
            }
            return e->tex;
        }
    }
    if (e->checked != s_frame) {
        FT_BEGIN();
        uint64_t h = hash_bytes(GUEST(t->offset), guest_bytes(t));
        FT_END(hash);
        e->checked = s_frame;
        if (h != e->hash) {
            e->hash = h;
            tex_upload(e, t);
        }
    }
    return e->tex;
}

/* NV097 address modes: 1 wrap, 2 mirror, 3 clamp to edge, 4 border, 5 clamp. */
static GLint wrap_mode(uint32_t a)
{
    switch (a & 0xF) {
    case 1: return GL_REPEAT;
    case 2: return GL_MIRRORED_REPEAT;
    default: return GL_CLAMP_TO_EDGE;
    }
}

/* A sampler for a stage (dah_gpu_draw.c ddg_sampler_for). With DAH_GPU_MIPS the
 * SET_TEXTURE_FILTER word as xemu reads it (pgraph/vk/texture.c): min/mag 1 BOX is
 * point sampling, 2 TENT and 7 the convolution are linear, 0 (never set) linear;
 * mip mode: 1, 2, 7 level 0 only, 3-4 the nearest level, 5-6 two blended;
 * DAH_GPU_TRILINEAR blends two everywhere. A texture's MAX_LEVEL caps it, so a
 * one-level texture or a render target samples level 0 whatever this says. Off:
 * BOX point, anything else linear, level 0 (the output before 12-18). */
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#define SAMP_MAX 256
static struct { uint32_t key; GLuint s; } s_samp[SAMP_MAX];
static int s_nsamp;

static GLuint sampler_for(const Nv2aTexture *t)
{
    uint32_t minf = (t->filter >> 16) & 0x3F, magf = (t->filter >> 24) & 0xF;
    int min_lin, mag_lin, mip, aniso;
    uint32_t key;
    GLuint s;
    GLenum mn;

    if (s_mips) {
        min_lin = minf == 0 || minf == 2 || minf == 4 || minf == 6 || minf == 7;
        mag_lin = magf != 1;
        mip = (minf == 3 || minf == 4) ? 1 : (minf == 5 || minf == 6) ? 2 : 0;
        if (s_tril) mip = 2;
    } else {
        min_lin = minf != 1;
        mag_lin = magf != 1;
        mip = 0;
    }
    aniso = s_aniso > 1 && min_lin ? s_aniso : 0;
    key = (uint32_t)min_lin | (uint32_t)mag_lin << 1 | (uint32_t)mip << 2
        | (uint32_t)(t->addr_u & 0xF) << 4 | (uint32_t)(t->addr_v & 0xF) << 8 | (uint32_t)aniso << 12;
    for (int i = 0; i < s_nsamp; i++)
        if (s_samp[i].key == key)
            return s_samp[i].s;
    if (s_nsamp == SAMP_MAX)
        return 0;
    glGenSamplers(1, &s);
    mn = mip == 0 ? (min_lin ? GL_LINEAR : GL_NEAREST)
       : mip == 1 ? (min_lin ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST)
       : (min_lin ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR);
    glSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, (GLint)mn);
    glSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, mag_lin ? GL_LINEAR : GL_NEAREST);
    glSamplerParameteri(s, GL_TEXTURE_WRAP_S, wrap_mode(t->addr_u));
    glSamplerParameteri(s, GL_TEXTURE_WRAP_T, wrap_mode(t->addr_v));
    if (aniso)
        glSamplerParameterf(s, GL_TEXTURE_MAX_ANISOTROPY_EXT, (float)aniso);
    s_samp[s_nsamp].key = key;
    s_samp[s_nsamp].s = s;
    s_nsamp++;
    return s;
}

/* ---------------------------------------------------------------- shaders */

/* Pre-transformed batches: the executor did the vertex work. */
static const char *k_vs =
    "#version 300 es\n"
    "in vec4 aPos; in vec4 aCol; in vec2 aUV; in vec4 aSpec; in vec4 aFog;\n"
    "in vec4 aT0; in vec4 aT1; in vec4 aT2; in vec4 aT3;\n"
    "out vec4 vCol; out vec2 vUV; out vec4 vSpec; out vec4 vFog;\n"
    "out vec4 vT0; out vec4 vT1; out vec4 vT2; out vec4 vT3; out vec2 vClip;\n"
    "void main() {\n"
    "  gl_Position = aPos; vCol = aCol; vUV = aUV; vSpec = aSpec; vFog = aFog;\n"
    "  vT0 = aT0; vT1 = aT1; vT2 = aT2; vT3 = aT3; vClip = vec2(1.0);\n"
    "}\n";

/* No combiner from the executor: the stage-0 texture times the vertex colour. */
static const char *k_fs_plain =
    "#version 300 es\n"
    "precision highp float;\n"
    "in vec4 vCol; in vec2 vUV; in vec4 vSpec; in vec4 vFog;\n"
    "in vec4 vT0; in vec4 vT1; in vec4 vT2; in vec4 vT3; in vec2 vClip;\n"
    "uniform sampler2D s0; uniform int uTex;\n"
    "out vec4 oCol;\n"
    "void main() { oCol = uTex != 0 ? texture(s0, vUV) * vCol : vCol; }\n";

/* Vertex programs on the GPU: the toolkit's translation of the title's program
 * (nv2a_vsh_glsl.h) between this head and tail. The tail is the SDL3 back end's
 * (dah_gpu_draw.c ddg_prog_tail): what the executor's CPU route does after the
 * program, per vertex -- the w fix-up, the anti-aliasing scale, the two clip
 * planes, the colour quantisation, the fog factor, the texture-coordinate scales
 * -- then this back end's pixels -> clip space. GLSL ES differences: no vertex
 * input arrays (sixteen inputs gathered into one), no `precise` (stripped from
 * the translation: the GPU may fuse a multiply-add the interpreter did not, a
 * last-bit difference), no gl_ClipDistance (vClip, discarded per fragment). */
static const char *k_pvs_head =
    "#version 300 es\n"
    "precision highp float;\nprecision highp int;\n"
    "in vec4 aV0; in vec4 aV1; in vec4 aV2; in vec4 aV3; in vec4 aV4; in vec4 aV5;\n"
    "in vec4 aV6; in vec4 aV7; in vec4 aV8; in vec4 aV9; in vec4 aV10; in vec4 aV11;\n"
    "in vec4 aV12; in vec4 aV13; in vec4 aV14; in vec4 aV15;\n"
    "out vec4 vCol; out vec2 vUV; out vec4 vSpec; out vec4 vFog;\n"
    "out vec4 vT0; out vec4 vT1; out vec4 vT2; out vec4 vT3; out vec2 vClip;\n"
    "uniform vec4 c[192];\n"
    "uniform vec4 u_aa, u_surf, u_uv, u_fog, u_fogc, u_misc;\n"
    "uniform vec4 u_tcs[2];\n"
    "#define NV2A_C(i) c[i]\n";

static const char *k_pvs_tail =
    "float ddg_fogf(float d) {\n"
    "    if (u_fog.x == 0.0) return 1.0;\n"
    "    int mode = int(u_fog.y);\n"
    "    float px = u_fog.z, py = u_fog.w, f;\n"
    "    if (isinf(d)) return (mode == 0x801 || mode == 0x802 || mode == 0x803) ? 0.0 : 1.0;\n"
    "    if (mode == 0x800 || mode == 0x802) f = px + exp2(d * py * 16.0) - 1.5;\n"
    "    else if (mode == 0x801 || mode == 0x803) f = px + exp2(-d * d * py * py * 32.0) - 1.5;\n"
    "    else f = px + d * py - 1.0;\n"
    "    if (mode == 0x802 || mode == 0x803 || mode == 0x804) f = abs(f);\n"
    "    if (isnan(f)) f = 1.0;\n"
    "    return clamp(f, 0.0, 1.0);\n"
    "}\n"
    "vec4 ddg_q8(vec4 c) { return floor(clamp(c, 0.0, 1.0) * 255.0 + 0.5) / 255.0; }\n"
    "void main() {\n"
    "    vec4 aV[16] = vec4[16](aV0, aV1, aV2, aV3, aV4, aV5, aV6, aV7,\n"
    "                           aV8, aV9, aV10, aV11, aV12, aV13, aV14, aV15);\n"
    "    vec4 p, d0, d1, fg, t0, t1, t2, t3;\n"
    "    nv2a_vsh(aV, p, d0, d1, fg, t0, t1, t2, t3);\n"
    "    float w = p.w;\n"
    "    if ((w == 0.0 || isinf(w)) && (floatBitsToUint(w) >> 31) == 0u) w = 1.0;\n"
    "    float x = p.x * u_aa.x;\n"
    "    float y = p.y * u_aa.y;\n"
    "    float zw = p.z * w;\n"
    "    vClip = vec2(w - u_aa.z, u_misc.x != 0.0 ? zw - u_aa.w * w : 1.0);\n"
    "    float nx = (x / u_surf.x) * 2.0 - 1.0;\n"
    "    float ny = (y / u_surf.y) * 2.0 - 1.0;\n"
    "    float nz = clamp((p.z - u_surf.z) / (u_surf.w - u_surf.z), 0.0, 1.0) * 2.0 - 1.0;\n"
    "    gl_Position = vec4(nx * w, ny * w, nz * w, w);\n"
    "    vCol = ddg_q8(d0);\n"
    "    vSpec = ddg_q8(d1);\n"
    "    float fa = floor(ddg_fogf(fg.x) * 255.0 + 0.5) / 255.0;\n"
    "    vFog = vec4(u_fogc.rgb, fa);\n"
    "    vUV = vec2(u_uv.z > 0.0 ? (t0.x * u_uv.x) / u_uv.z : 0.0,\n"
    "               u_uv.w > 0.0 ? (t0.y * u_uv.y) / u_uv.w : 0.0);\n"
    "    vT0 = vec4(t0.xy * u_tcs[0].xy, t0.zw);\n"
    "    vT1 = vec4(t1.xy * u_tcs[0].zw, t1.zw);\n"
    "    vT2 = vec4(t2.xy * u_tcs[1].xy, t2.zw);\n"
    "    vT3 = vec4(t3.xy * u_tcs[1].zw, t3.zw);\n"
    "}\n";

static GLuint s_vs, s_fs_plain;

static GLuint shader(GLenum kind, const char *src);
GLuint wg_shader(GLenum kind, const char *src) { return shader(kind, src); }
static GLuint shader(GLenum kind, const char *src)
{
    FT_BEGIN();
    GLuint s = glCreateShader(kind);
    GLint ok = 0;
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    FT_END(compile); s_ft.ncompile++;
    if (!ok) {
        static int shown;
        char log[1024];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        LOG("shader failed: %s\n", log);
        if (shown++ < 2)
            LOG("source:\n%s\n", src);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

/* Fragment shaders by (combiner, stage count, alpha test): the same combiner
 * with a different alpha reference is a different shader (dah_gpu_draw.c's
 * key). Vertex shaders by program hash. Programs by the pair. */
#define CACHE_MAX 4096
typedef struct { uint64_t key; GLuint obj; } Entry;
static Entry s_fsc[CACHE_MAX], s_vsc[CACHE_MAX];
static char s_src[(1 << 18) + 8192], s_body[1 << 18];

static Entry *lookup(Entry *t, uint64_t key, int *found)
{
    uint32_t k = (uint32_t)(key ^ (key >> 32)) % CACHE_MAX;
    for (int i = 0; i < CACHE_MAX; i++) {
        Entry *e = &t[(k + (uint32_t)i) % CACHE_MAX];
        if (e->key == key) { *found = 1; return e; }
        if (!e->key) { *found = 0; return e; }
    }
    return NULL;
}

/* Alpha to coverage for this draw: asked for, multisampled, a GREATER/GEQUAL test,
 * not blended (a blended draw's alpha is its blend factor). */
static int a2c_for(const Nv2aRenderState *rs)
{
    return s_a2c && s_msaa > 1 && rs && rs->alpha_test_enable && !rs->blend_enable
        && (rs->alpha_func == 0x204 || rs->alpha_func == 0x206);
}

static GLuint fs_for(const Nv2aCombiner *rc, int ntex, const Nv2aRenderState *rs)
{
    DahRcGlsl o = { 1, 0, 0, 0, 0x207, 0 };
    uint64_t key;
    int found;
    Entry *e;

    if (!rc) {
        if (!s_fs_plain) s_fs_plain = shader(GL_FRAGMENT_SHADER, k_fs_plain);
        return s_fs_plain;
    }
    if (rs && rs->alpha_test_enable) {
        o.atest = 1;
        o.atest_func = rs->alpha_func ? rs->alpha_func : 0x207;
        o.atest_ref = rs->alpha_ref & 0xFFu;
        o.a2c = a2c_for(rs);
    }
    {
        /* the constant colours and the alpha reference are uniforms (dah_rc_glsl.h):
         * not part of what makes the shader */
        Nv2aCombiner shape;
        dah_rc_glsl_key(rc, &shape);
        key = hash_bytes((const uint8_t *)&shape, sizeof shape) ^ ((uint64_t)ntex << 56)
            ^ ((uint64_t)(o.atest ? o.atest_func : 0x207) << 40) ^ ((uint64_t)o.a2c << 52);
    }
    if (!key) key = 1;
    if (!(e = lookup(s_fsc, key, &found)))
        return 0;
    if (found)
        return e->obj;
    e->key = key;
    if (!dah_rc_glsl(rc, ntex, &o, s_src, sizeof s_src)) {
        LOG("combiner too big (control 0x%08X)\n", rc->control);
        return 0;
    }
    return e->obj = shader(GL_FRAGMENT_SHADER, s_src);
}

/* The vertex shader for a program, compiled on first sight; 0 keeps its batches
 * on the CPU (translation or compile failed). */
static GLuint vs_for(const Nv2aProgramBatch *pb)
{
    int found, len;
    Entry *e = lookup(s_vsc, pb->program_hash, &found);
    char *d, *q;

    if (!e)
        return 0;
    if (found)
        return e->obj;
    e->key = pb->program_hash;
    len = nv2a_vsh_glsl(pb->program, pb->program_start, s_body, sizeof s_body);
    if (len <= 0) {
        LOG("vertex program %016llx did not translate (%d)\n", (unsigned long long)pb->program_hash, len);
        return 0;
    }
    /* strip `precise ` */
    for (d = q = s_body; *q; ) {
        if (!strncmp(q, "precise ", 8)) { q += 8; continue; }
        *d++ = *q++;
    }
    *d = 0;
    snprintf(s_src, sizeof s_src, "%s%s%s", k_pvs_head, s_body, k_pvs_tail);
    e->obj = shader(GL_VERTEX_SHADER, s_src);
    {
        static int dumped;
        if (!dumped++ && getenv("DAH_WEBGL_DUMP"))
            LOG("first vertex program:\n%s\n", s_src);
    }
    return e->obj;
}

typedef struct {
    uint64_t key;
    GLuint prog;
    GLint utex, c, aa, surf, uv, fog, fogc, tcs, misc, rc, aref;
} Link;
static Link s_link[CACHE_MAX];

static Link *link_for(GLuint vs, GLuint fs)
{
    static const char *const attr[] = { "aPos", "aCol", "aUV", "aSpec", "aFog", "aT0", "aT1", "aT2", "aT3" };
    uint64_t key = ((uint64_t)vs << 32) | fs;
    uint32_t k = (uint32_t)(key * 0x9E3779B97F4A7C15ull >> 40) % CACHE_MAX;
    Link *l = NULL;
    GLint ok = 0;
    char name[8];

    for (int i = 0; i < CACHE_MAX; i++) {
        Link *e = &s_link[(k + (uint32_t)i) % CACHE_MAX];
        if (e->key == key) return e->prog ? e : NULL;
        if (!e->key) { l = e; break; }
    }
    if (!l)
        return NULL;
    l->key = key;
    l->prog = glCreateProgram();
    glAttachShader(l->prog, vs);
    glAttachShader(l->prog, fs);
    for (GLuint i = 0; i < 9; i++)
        glBindAttribLocation(l->prog, i, attr[i]);
    for (GLuint i = 0; i < 16; i++) {
        snprintf(name, sizeof name, "aV%u", i);
        glBindAttribLocation(l->prog, i, name);
    }
    FT_BEGIN();
    glLinkProgram(l->prog);
    glGetProgramiv(l->prog, GL_LINK_STATUS, &ok);
    FT_END(link); s_ft.nlink++;
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(l->prog, sizeof log, NULL, log);
        LOG("link failed: %s\n", log);
        glDeleteProgram(l->prog);
        l->prog = 0;
        return NULL;
    }
    glUseProgram(l->prog);
    for (int t = 0; t < 4; t++) {
        GLint u;
        snprintf(name, sizeof name, "s%d", t);
        if ((u = glGetUniformLocation(l->prog, name)) >= 0)
            glUniform1i(u, t);
    }
    l->utex = glGetUniformLocation(l->prog, "uTex");
    l->c = glGetUniformLocation(l->prog, "c");
    l->aa = glGetUniformLocation(l->prog, "u_aa");
    l->surf = glGetUniformLocation(l->prog, "u_surf");
    l->uv = glGetUniformLocation(l->prog, "u_uv");
    l->fog = glGetUniformLocation(l->prog, "u_fog");
    l->fogc = glGetUniformLocation(l->prog, "u_fogc");
    l->tcs = glGetUniformLocation(l->prog, "u_tcs");
    l->misc = glGetUniformLocation(l->prog, "u_misc");
    l->rc = glGetUniformLocation(l->prog, "u_rc");
    l->aref = glGetUniformLocation(l->prog, "u_aref");
    return l;
}

/* ------------------------------------------------------------------ state */

static GLuint s_vao, s_vbo, s_pvao, s_pvbo, s_pibo;
static float *s_verts;
static size_t s_verts_cap;
#define VFLOATS 34

static int ready(void)
{
    if (s_state)
        return s_state > 0;
    s_state = -1;
    if (!dwg_make_context())
        return 0;
    s_scale = env_int("DAH_GPU_RES_SCALE", 1);
    s_scale = s_scale < 1 ? 1 : s_scale > 4 ? 4 : s_scale;
    s_mips = env_int("DAH_GPU_MIPS", 1) != 0;
    s_tril = env_int("DAH_GPU_TRILINEAR", 0) != 0;
    if (s_check < 0) s_check = env_int("DAH_WEBGL_CHECK", 0);
    s_a2c = env_int("DAH_GPU_A2C", 0) != 0;
    s_fxaa = env_int("DAH_GPU_FXAA", 0) ? 1.0f : 0.0f;
    {
        const char *c = getenv("DAH_GPU_CAS");
        s_cas = c && c[0] ? (float)atof(c) : 0.0f;
        s_cas = s_cas < 0.0f ? 0.0f : s_cas > 1.0f ? 1.0f : s_cas;
    }
    s_present = env_int("DAH_WEBGL_PRESENT", 0) != 0;
    s_readback = env_int("DAH_WEBGL_READBACK", !s_present) != 0;
    {
        GLint most = 0;
        s_msaa = env_int("DAH_GPU_MSAA", 1);
        glGetInternalformativ(GL_RENDERBUFFER, GL_RGBA8, GL_SAMPLES, 1, &most);
        if (s_msaa > most) s_msaa = most;
        if (s_msaa < 2) s_msaa = 1;
    }
    {
        const char *ext = (const char *)glGetString(GL_EXTENSIONS);
        GLfloat most = 0;
        s_aniso = env_int("DAH_GPU_ANISO", 0);
        if (s_aniso > 1 && ext && strstr(ext, "texture_filter_anisotropic")) {
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &most);
            if (s_aniso > (int)most) s_aniso = (int)most;
        } else {
            s_aniso = 0;
        }
    }
    LOG("picture: scale %d, MSAA %d, mips %d, trilinear %d, anisotropic %d, alpha to coverage %d, FXAA %d, CAS %.2f; present %s, readback %s\n",
        s_scale, s_msaa, s_mips, s_tril, s_aniso, s_a2c && s_msaa > 1, s_fxaa != 0.0f, s_cas, s_present ? "from the GPU" : "off",
        s_readback ? "on" : "off");
    if (!(s_vs = shader(GL_VERTEX_SHADER, k_vs)))
        return 0;
    glGenVertexArrays(1, &s_vao);
    glBindVertexArray(s_vao);
    glGenBuffers(1, &s_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    {
        static const int size[9] = { 4, 4, 2, 4, 4, 4, 4, 4, 4 };
        int off = 0;
        for (GLuint i = 0; i < 9; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, size[i], GL_FLOAT, GL_FALSE, VFLOATS * 4, (const void *)(uintptr_t)(off * 4));
            off += size[i];
        }
    }
    /* program batches: sixteen float4 inputs per vertex, indexed */
    glGenVertexArrays(1, &s_pvao);
    glBindVertexArray(s_pvao);
    glGenBuffers(1, &s_pvbo);
    glGenBuffers(1, &s_pibo);
    glBindBuffer(GL_ARRAY_BUFFER, s_pvbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_pibo);
    for (GLuint i = 0; i < 16; i++)
        glEnableVertexAttribArray(i);       /* pointers set per batch */
    glBindVertexArray(0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    s_state = 1;
    LOG("up\n");
    return 1;
}

static void unpack(float *f, uint32_t c)
{
    f[0] = ((c >> 16) & 0xFFu) / 255.0f;
    f[1] = ((c >> 8) & 0xFFu) / 255.0f;
    f[2] = (c & 0xFFu) / 255.0f;
    f[3] = ((c >> 24) & 0xFFu) / 255.0f;
}

/* -------------------------------------------------------------- callbacks */

static int wg_accepts(const Nv2aSurface *s, const Nv2aRenderState *rs, const Nv2aTexture *tex)
{
    (void)rs;
    if (!s || !s->color_va || s->bytes_per_pixel != 4 || s->width < 2 || s->height < 2) {
        s_refused++;
        return 0;
    }
    if (tex && tex->offset && (!tex->width || !tex->height
        || (!guest_bpp(tex->color) && !d3d8_format_dxt_block_bytes(tex->color)))) {
        s_refused++;
        return 0;
    }
    return ready();
}

static void wg_clear(const Nv2aSurface *sc, const Nv2aRenderState *rs, uint32_t flags,
                     uint32_t argb, uint32_t zstencil)
{
    GLbitfield bits = 0;
    float lo = 0.0f, hi = 1.0f, zc;
    uint32_t zraw;
    float c[4];

    Surf *t;
    if (!sc || !sc->color_va || sc->bytes_per_pixel != 4 || !(flags & 0xF3u) || !ready())
        return;
    t = surf_for(sc);
    t->dirty = 1;
    if (flags & 0xF0u) {
        /* NV097 colour bits: R 0x10, G 0x20, B 0x40, A 0x80 */
        glColorMask((flags & 0x10u) != 0, (flags & 0x20u) != 0, (flags & 0x40u) != 0, (flags & 0x80u) != 0);
        unpack(c, argb);
        glClearColor(c[0], c[1], c[2], c[3]);
        bits |= GL_COLOR_BUFFER_BIT;
    }
    if (flags & 0x1u) {
        if (rs && rs->depth_max > rs->depth_min) { lo = rs->depth_min; hi = rs->depth_max; }
        /* Z24S8: depth in the top 24 bits; a 16-bit buffer keeps it in the low 16 */
        zraw = hi <= 65535.5f ? (zstencil & 0xFFFFu) : (zstencil >> 8);
        zc = ((float)zraw - lo) / (hi - lo);
        glDepthMask(GL_TRUE);
        glClearDepthf(zc < 0.0f ? 0.0f : zc > 1.0f ? 1.0f : zc);
        bits |= GL_DEPTH_BUFFER_BIT;
    }
    if (flags & 0x2u) {
        glStencilMask(0xFF);
        glClearStencil((GLint)(zstencil & 0xFFu));
        bits |= GL_STENCIL_BUFFER_BIT;
    }
    glClear(bits);
    s_cleared++;
}

static unsigned long s_prog_batches, s_prog_cpu;

/* One batch, pre-transformed (pb NULL) or a vertex program (pb). Returns 0 to
 * hand a program batch back to the executor's CPU route. */
static int draw_batch(const Nv2aSurface *sc, const Nv2aBatch *b, const Nv2aProgramBatch *pb)
{
    const Nv2aRenderState *rs = b->state;
    const Nv2aTexture *st[4] = { b->texture, b->texture1, b->texture2, b->texture3 };
    GLuint texs[4], vs, fs;
    Link *l;
    Surf *t;
    int ntex = 0;
    float lo = 0.0f, hi = 1.0f;

    if (!ready() || (pb ? !pb->index_count || !pb->input_count : !b->count || !b->vertices))
        return pb ? 0 : 1;
    /* The farm's shadow marks: colour surface == its own depth buffer, blue only.
     * Not drawn, as in the SDL3 back end (dah_gpu_draw.c, DAH_GPU_ZALIAS). */
    if (rs && rs->zeta_va && rs->zeta_va == sc->color_va && rs->color_mask == 0x00000001u)
        return 1;
    if (!(vs = pb ? vs_for(pb) : s_vs)) {
        s_prog_cpu++;
        return 0;
    }
    t = surf_for(sc);

    for (int i = 0; i < 4 && st[i]; i++) {
        GLuint g = tex_for(st[i], t);
        if (!g) break;
        texs[ntex++] = g;
    }
    if (s_rebind)           /* a sampled target was resolved: back to this one */
        t = surf_for(sc);
    t->dirty = 1;
    if (!(fs = fs_for(b->rc, ntex, rs)) || !(l = link_for(vs, fs)))
        return pb ? 0 : 1;
    glUseProgram(l->prog);
    if (l->utex >= 0)
        glUniform1i(l->utex, ntex > 0);
    if (b->rc && l->rc >= 0) {
        float k[18][4];
        dah_rc_glsl_consts(b->rc, k);
        glUniform4fv(l->rc, 18, &k[0][0]);
    }
    if (l->aref >= 0)
        glUniform1f(l->aref, rs ? (float)(rs->alpha_ref & 0xFFu) : 0.0f);
    for (int i = 0; i < ntex; i++) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)i);
        glBindTexture(GL_TEXTURE_2D, texs[i]);
        glBindSampler((GLuint)i, sampler_for(st[i]));
    }
    glActiveTexture(GL_TEXTURE0);

    /* fixed-function state: NV2A's words are GL enums */
    if (rs && rs->blend_enable) {
        GLenum eq = rs->blend_eq;
        if (eq != GL_FUNC_ADD && eq != GL_FUNC_SUBTRACT && eq != GL_FUNC_REVERSE_SUBTRACT
            && eq != GL_MIN && eq != GL_MAX)
            eq = GL_FUNC_ADD;
        glEnable(GL_BLEND);
        glBlendFunc(rs->blend_src, rs->blend_dst);
        glBlendEquation(eq);
        {
            float c[4];
            unpack(c, rs->blend_color);
            glBlendColor(c[0], c[1], c[2], c[3]);
        }
    } else {
        glDisable(GL_BLEND);
    }
    if (rs && rs->depth_test_enable) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(rs->depth_func ? rs->depth_func : GL_LEQUAL);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    glDepthMask(rs ? (rs->depth_write != 0) : GL_TRUE);
    if (rs && rs->stencil_enable) {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(rs->stencil_func ? rs->stencil_func : GL_ALWAYS, (GLint)(rs->stencil_ref & 0xFF),
                      rs->stencil_func_mask & 0xFF);
        glStencilOp(rs->stencil_fail, rs->stencil_zfail, rs->stencil_zpass);
        glStencilMask(rs->stencil_write_mask & 0xFF);
    } else {
        glDisable(GL_STENCIL_TEST);
    }
    {
        uint32_t m = rs ? rs->color_mask : 0x01010101u;
        glColorMask((m & 0x00010000u) != 0, (m & 0x100u) != 0, (m & 0x1u) != 0, (m & 0x01000000u) != 0);
    }
    glDisable(GL_CULL_FACE);
    if (b->rc && a2c_for(rs)) glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    else glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    if (rs && rs->depth_max > rs->depth_min) { lo = rs->depth_min; hi = rs->depth_max; }

    if (pb) {
        const Nv2aTexture *t0 = b->texture;
        float u[4];
        glUniform4fv(l->c, 192, &pb->constants[0][0]);
        u[0] = pb->aa_sx; u[1] = pb->aa_sy; u[2] = pb->clip_w; u[3] = pb->clip_z;
        glUniform4fv(l->aa, 1, u);
        u[0] = (float)t->w; u[1] = (float)t->h; u[2] = lo; u[3] = hi;
        glUniform4fv(l->surf, 1, u);
        u[0] = pb->uv_scale[0]; u[1] = pb->uv_scale[1];
        u[2] = t0 ? (float)t0->width : 0.0f; u[3] = t0 ? (float)t0->height : 0.0f;
        glUniform4fv(l->uv, 1, u);
        u[0] = pb->fog_enable ? 1.0f : 0.0f; u[1] = (float)pb->fog_mode;
        u[2] = pb->fog_param[0]; u[3] = pb->fog_param[1];
        glUniform4fv(l->fog, 1, u);
        u[0] = pb->fog_rgb[0]; u[1] = pb->fog_rgb[1]; u[2] = pb->fog_rgb[2]; u[3] = 0.0f;
        glUniform4fv(l->fogc, 1, u);
        {
            float tcs[8];
            for (int k = 0; k < 4; k++) { tcs[2 * k] = pb->tc_scale[k][0]; tcs[2 * k + 1] = pb->tc_scale[k][1]; }
            glUniform4fv(l->tcs, 2, tcs);
        }
        u[0] = pb->clip_near_z ? 1.0f : 0.0f; u[1] = u[2] = u[3] = 0.0f;
        glUniform4fv(l->misc, 1, u);
        /* Input by input (all of v0, then all of v1, ...): a vertex of sixteen
         * float4 is 256 bytes, and WebGL refuses a stride over 255. */
        FT_BEGIN();
        s_ft.bytes += (double)pb->input_count * 256 + pb->index_count * 4;
        {
            uint32_t n = pb->input_count;
            if ((size_t)n * 64 > s_verts_cap) {
                free(s_verts);
                s_verts_cap = (size_t)n * 64 + 4096;
                s_verts = (float *)malloc(s_verts_cap * 4);
                if (!s_verts) { s_verts_cap = 0; return 1; }
            }
            for (uint32_t v = 0; v < n; v++)
                for (uint32_t k = 0; k < 16; k++)
                    memcpy(s_verts + ((size_t)k * n + v) * 4, pb->inputs[v][k], 16);
            glBindVertexArray(s_pvao);
            glBindBuffer(GL_ARRAY_BUFFER, s_pvbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n * 256, s_verts, GL_STREAM_DRAW);
            for (GLuint k = 0; k < 16; k++)
                glVertexAttribPointer(k, 4, GL_FLOAT, GL_FALSE, 16, (const void *)(uintptr_t)((size_t)k * n * 16));
        }
        FT_END(inputs);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)pb->index_count * 4, pb->indices, GL_STREAM_DRAW);
        glDrawElements(GL_TRIANGLES, (GLsizei)pb->index_count, GL_UNSIGNED_INT, 0);
        CHECK("program draw");
        s_prog_batches++;
        return 1;
    }
    /* vertices: surface pixels -> clip space, w restored for perspective */
    if ((size_t)b->count * VFLOATS > s_verts_cap) {
        free(s_verts);
        s_verts_cap = (size_t)b->count * VFLOATS + 4096;
        s_verts = (float *)malloc(s_verts_cap * 4);
        if (!s_verts) { s_verts_cap = 0; return 1; }
    }
    {
        const Nv2aTexture *t0 = b->texture;
        for (uint32_t i = 0; i < b->count; i++) {
            const Nv2aVertex *v = &b->vertices[i];
            float *f = s_verts + (size_t)i * VFLOATS, z;
            f[0] = (v->x / (float)t->w) * 2.0f - 1.0f;
            f[1] = (v->y / (float)t->h) * 2.0f - 1.0f;
            z = (v->z - lo) / (hi - lo);
            z = z < 0.0f ? 0.0f : z > 1.0f ? 1.0f : z;
            f[2] = z * 2.0f - 1.0f;
            f[3] = 1.0f;
            if (v->rhw > 0.0f && v->rhw < 1e30f) {
                float w = 1.0f / v->rhw;
                f[0] *= w; f[1] *= w; f[2] *= w; f[3] = w;
            }
            unpack(f + 4, v->diffuse);
            f[8] = t0 && t0->width ? v->u / (float)t0->width : 0.0f;
            f[9] = t0 && t0->height ? v->v / (float)t0->height : 0.0f;
            unpack(f + 10, v->specular);
            unpack(f + 14, v->fog);
            memcpy(f + 18, v->tc, sizeof v->tc);
        }
    }
    glBindVertexArray(s_vao);
    glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)b->count * VFLOATS * 4, s_verts, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)b->count);
    CHECK("draw");
    s_batches++;
    return 1;
}

static void wg_draw(const Nv2aSurface *sc, const Nv2aBatch *b)
{
    FT_BEGIN();
    draw_batch(sc, b, NULL);
    FT_END(draw);
}

static int wg_draw_program(const Nv2aSurface *sc, const Nv2aProgramBatch *pb)
{
    FT_BEGIN();
    int r = draw_batch(sc, &pb->base, pb);
    FT_END(draw);
    return r;
}



/* Before the flip's snapshot: the frame the title presents, from its target
 * into the guest surface, top row first, B G R A like X8R8G8B8. */
static uint8_t *s_read;
static size_t s_read_cap;

static void to_guest(uint32_t va, uint32_t pitch, uint32_t w, uint32_t h, uint32_t rw)
{
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *s = s_read + (size_t)y * rw * 4;
        uint8_t *d = GUEST(va + y * pitch);
        for (uint32_t x = 0; x < w; x++, s += 4, d += 4) {
            d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = s[3];
        }
    }
}

static GLuint s_down_fbo, s_down_rb;
static uint32_t s_down_w, s_down_h;
static unsigned s_posted;

/* The title's gamma ramp (D3DDevice_SetGammaRamp), as src/dah_gpu_sdl3.c gamma_lut
 * reads it: on the Xbox it is loaded into the video DAC and applied at scanout,
 * after everything the GPU drew -- on this title the warm grade, blue pulled down
 * hardest. Read off the recompiled D3DDevice_SetGammaRamp (0x001DA610): the
 * device pointer is the global at 0x1E8968, two 768-byte ramps (R, G, B) start at
 * device + 0x1E04, 0x300 apart, and device + 0x240C is the current one's index.
 * DAH_GAMMA=0 leaves it off. Returns 1 with the ramp in lut when one is set. */
static int gamma_lut(uint8_t lut[768])
{
    static int on = -1;
    uint32_t dev, idx;
    if (on < 0)
        on = env_int("DAH_GAMMA", 1);
    if (!on)
        return 0;
    memcpy(&dev, GUEST(0x1E8968u), 4);
    /* bounded by guest RAM and its contiguous mirror, not by the pointer itself */
    if (!((dev >= 0x00010000u && dev + 0x2500u < 0x04000000u) ||
          (dev >= 0x80000000u && dev + 0x2500u < 0x84000000u)))
        return 0;
    memcpy(&idx, GUEST(dev + 0x240Cu), 4);
    if (idx > 1)
        return 0;
    memcpy(lut, GUEST(dev + 0x1E04u + idx * 0x300u), 768);
    return 1;
}

/* The present pass: the target onto the canvas, rows flipped (the canvas's row 0
 * is the bottom), filtered down to one row per `aa` rows, the ramp applied. */
static GLuint s_pp, s_lut_tex;
static GLint s_pp_on, s_pp_post;
static uint32_t s_lut_sig;

static void present_gpu(Surf *t, uint32_t aa)
{
    uint32_t ow = t->pw, oh = t->ph / (aa > 1 ? aa : 1);
    uint8_t lut[768];
    int on = gamma_lut(lut);

    if (!s_pp) {
        static const char *vs =
            "#version 300 es\nin vec2 aP; out vec2 vT;\n"
            "void main() { vT = vec2(aP.x, 1.0 - aP.y); gl_Position = vec4(aP * 2.0 - 1.0, 0.0, 1.0); }\n";
        static const char *fs =
            "#version 300 es\nprecision highp float;\nin vec2 vT;\n"
            "uniform sampler2D s; uniform sampler2D lut; uniform float on; uniform vec2 post; out vec4 o;\n"
            /* FXAA and CAS: src/dah_gpu_draw.c's present shader, as written there */
            "#define t s\n"
            "vec3 px(vec2 uv) { return texture(t, uv).rgb; }\n"
            "float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
            "vec3 fxaa(vec2 uv, vec2 d) {\n"
            "    vec3 nw = px(uv + vec2(-1.0, -1.0) * d), ne = px(uv + vec2(1.0, -1.0) * d);\n"
            "    vec3 sw = px(uv + vec2(-1.0, 1.0) * d),  se = px(uv + vec2(1.0, 1.0) * d);\n"
            "    vec3 m = px(uv);\n"
            "    float lnw = luma(nw), lne = luma(ne), lsw = luma(sw), lse = luma(se), lm = luma(m);\n"
            "    float lmin = min(lm, min(min(lnw, lne), min(lsw, lse)));\n"
            "    float lmax = max(lm, max(max(lnw, lne), max(lsw, lse)));\n"
            "    vec2 dir = vec2(-((lnw + lne) - (lsw + lse)), (lnw + lsw) - (lne + lse));\n"
            "    float red = max((lnw + lne + lsw + lse) * (0.25 / 8.0), 1.0 / 128.0);\n"
            "    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + red);\n"
            "    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * d;\n"
            "    vec3 a = 0.5 * (px(uv + dir * (1.0 / 3.0 - 0.5)) + px(uv + dir * (2.0 / 3.0 - 0.5)));\n"
            "    vec3 b = a * 0.5 + 0.25 * (px(uv - dir * 0.5) + px(uv + dir * 0.5));\n"
            "    float lb = luma(b);\n"
            "    return (lb < lmin || lb > lmax) ? a : b;\n"
            "}\n"
            "vec3 cas(vec2 uv, vec2 d, vec3 e, float sharp) {\n"
            "    vec3 a = px(uv + vec2(-1.0, -1.0) * d), b = px(uv + vec2(0.0, -1.0) * d);\n"
            "    vec3 c = px(uv + vec2(1.0, -1.0) * d),  dd = px(uv + vec2(-1.0, 0.0) * d);\n"
            "    vec3 f = px(uv + vec2(1.0, 0.0) * d),   g = px(uv + vec2(-1.0, 1.0) * d);\n"
            "    vec3 h = px(uv + vec2(0.0, 1.0) * d),   i = px(uv + vec2(1.0, 1.0) * d);\n"
            "    vec3 mn = min(min(min(dd, e), min(f, b)), h);\n"
            "    vec3 mx = max(max(max(dd, e), max(f, b)), h);\n"
            "    mn += min(mn, min(min(a, c), min(g, i)));\n"
            "    mx += max(mx, max(max(a, c), max(g, i)));\n"
            "    vec3 amp = sqrt(clamp(min(mn, 2.0 - mx) / max(mx, vec3(1e-5)), 0.0, 1.0));\n"
            "    vec3 w = amp * (-1.0 / mix(8.0, 5.0, sharp));\n"
            "    return clamp((b * w + dd * w + f * w + h * w + e) / (1.0 + 4.0 * w), 0.0, 1.0);\n"
            "}\n"
            "void main() {\n"
            "    vec2 d = 1.0 / vec2(textureSize(s, 0));\n"
            "    vec4 c = texture(s, vT);\n"
            "    if (post.x != 0.0) c.rgb = fxaa(vT, d);\n"
            "    if (post.y > 0.0) c.rgb = cas(vT, d, c.rgb, post.y);\n"
            "    if (on != 0.0) {\n"
            "        ivec3 i = ivec3(clamp(c.rgb, 0.0, 1.0) * 255.0 + 0.5);\n"
            "        c.rgb = vec3(texelFetch(lut, ivec2(i.r, 0), 0).r, texelFetch(lut, ivec2(i.g, 0), 0).g,\n"
            "                     texelFetch(lut, ivec2(i.b, 0), 0).b);\n"
            "    }\n"
            "    o = vec4(c.rgb, 1.0);\n"
            "}\n";
        GLuint a = shader(GL_VERTEX_SHADER, vs), b = shader(GL_FRAGMENT_SHADER, fs);
        if (!a || !b) return;
        s_pp = glCreateProgram();
        glAttachShader(s_pp, a);
        glAttachShader(s_pp, b);
        glBindAttribLocation(s_pp, 0, "aP");
        glLinkProgram(s_pp);
        glUseProgram(s_pp);
        glUniform1i(glGetUniformLocation(s_pp, "s"), 0);
        glUniform1i(glGetUniformLocation(s_pp, "lut"), 1);
        s_pp_on = glGetUniformLocation(s_pp, "on");
        s_pp_post = glGetUniformLocation(s_pp, "post");
        glGenTextures(1, &s_lut_tex);
        glBindTexture(GL_TEXTURE_2D, s_lut_tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        copy_quad(0, 0);    /* makes the quad */
    }
    if (on) {
        uint32_t sig = 2166136261u;
        int ident = 1;
        for (int k = 0; k < 768; k++) {
            sig = (sig ^ lut[k]) * 16777619u;
            ident &= lut[k] == (uint8_t)(k & 0xFF);
        }
        on = !ident;
        if (on && sig != s_lut_sig) {
            uint8_t px[256 * 4];
            s_lut_sig = sig;
            for (int k = 0; k < 256; k++) {
                px[4 * k] = lut[k]; px[4 * k + 1] = lut[256 + k]; px[4 * k + 2] = lut[512 + k]; px[4 * k + 3] = 255;
            }
            glBindTexture(GL_TEXTURE_2D, s_lut_tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
            LOG("gamma ramp: R 0,64,128,192,255 -> %u %u %u %u %u  G -> %u %u %u %u %u  B -> %u %u %u %u %u\n",
                lut[0], lut[64], lut[128], lut[192], lut[255], lut[256], lut[320], lut[384], lut[448],
                lut[511], lut[512], lut[576], lut[640], lut[704], lut[767]);
        }
    }
    dwg_canvas_size((int)ow, (int)oh);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, (GLsizei)ow, (GLsizei)oh);
    glActiveTexture(GL_TEXTURE1);
    glBindSampler(1, 0);
    glBindTexture(GL_TEXTURE_2D, s_lut_tex);
    glUseProgram(s_pp);
    glUniform1f(s_pp_on, on ? 1.0f : 0.0f);
    glUniform2f(s_pp_post, s_fxaa, s_cas);
    copy_quad(t->tex, s_pp);
    s_posted++;
    {
        extern uint32_t dah_web_frame_next_seq(void);
        dwg_post_frame(dah_web_frame_next_seq());   /* the seq the page sees for this frame */
    }
}

static void wg_present_sync(void)
{
    uint32_t va = 0, pitch = 0, aa = 1, w, h;
    Surf *t;

    if (s_state <= 0)
        return;
    dah_fb_flip_get(&va, &pitch, &aa);
    if (!va || !(t = surf_at(va))) {
        static uint32_t said;
        if (va && va != said) { said = va; LOG("present: surface 0x%08X has no target: no frame this flip\n", va); }
        return;
    }
    resolve(t);
    if (s_present)
        present_gpu(t, aa);
    if (!s_readback)
        return;
    w = pitch / 4 && pitch / 4 < t->w ? pitch / 4 : t->w;
    h = t->h;
    if ((size_t)t->w * h * 4 > s_read_cap) {
        free(s_read);
        s_read_cap = (size_t)t->w * h * 4;
        s_read = (uint8_t *)malloc(s_read_cap);
        if (!s_read) { s_read_cap = 0; return; }
    }
    if (t->pw != t->w || t->ph != t->h) {
        /* scaled: down to the guest's size first, filtered */
        if (s_down_w != t->w || s_down_h != t->h) {
            if (!s_down_fbo) { glGenFramebuffers(1, &s_down_fbo); glGenRenderbuffers(1, &s_down_rb); }
            glBindRenderbuffer(GL_RENDERBUFFER, s_down_rb);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, (GLsizei)t->w, (GLsizei)t->h);
            glBindFramebuffer(GL_FRAMEBUFFER, s_down_fbo);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s_down_rb);
            s_down_w = t->w; s_down_h = t->h;
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, t->fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_down_fbo);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glBlitFramebuffer(0, 0, (GLint)t->pw, (GLint)t->ph, 0, 0, (GLint)t->w, (GLint)t->h,
                          GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, s_down_fbo);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    }
    FT_BEGIN();
    glReadPixels(0, 0, (GLsizei)t->w, (GLsizei)h, GL_RGBA, GL_UNSIGNED_BYTE, s_read);
    FT_END(read);
    to_guest(va, pitch, w, h, t->w);
}

/* DAH_WEBGL_LOSE_AT=<flip>: lose the context there on purpose (WEBGL_lose_context),
 * to check the recovery below. */
EM_JS(void, dwg_lose, (void), {
    var x = GL.currentContext.GLctx.getExtension("WEBGL_lose_context");
    if (x) x.loseContext(); else err("[WEBGL] no WEBGL_lose_context");
});

/* A lost context: every GL name this file holds is dead. Forget them all and let
 * ready() make a new context on a new canvas at the next draw; targets then start
 * again from guest memory and the title redraws them. A few times only: a context
 * lost again and again is not going to come back. */
static unsigned s_losses;
static void lost_reset(void)
{
    double mb = 0;
    int n = 0, ntex = 0;
    s_losses++;
    for (int i = 0; i < SURF_MAX; i++)
        if (s_surf[i].tex) {   /* colour + depth/stencil, times the samples, + the resolve target */
            n++;
            mb += (double)s_surf[i].pw * s_surf[i].ph * (8.0 * s_msaa + (s_msaa > 1 ? 4 : 0)) / 1e6;
        }
    for (int i = 0; i < TEX_MAX; i++)
        ntex += s_tex[i].tex != 0;
    LOG("context LOST at flip %lu (loss %u): %d targets, ~%.0f MB; %d textures; scale %d, MSAA %d; %s\n",
        s_frame, s_losses, n, mb, ntex, s_scale, s_msaa,
        s_losses <= 3 ? "making a new context" : "giving up: frames stop");
    memset(s_surf, 0, sizeof s_surf);
    memset(s_tex, 0, sizeof s_tex);
    memset(s_samp, 0, sizeof s_samp); s_nsamp = 0;
    memset(s_fsc, 0, sizeof s_fsc);
    memset(s_vsc, 0, sizeof s_vsc);
    memset(s_link, 0, sizeof s_link);
    s_copy_prog = s_copy_vao = s_copy_vbo = 0;
    s_vs = s_fs_plain = 0;
    s_vao = s_vbo = s_pvao = s_pvbo = s_pibo = 0;
    s_down_fbo = s_down_rb = 0; s_down_w = s_down_h = 0;
    s_pp = s_lut_tex = 0; s_pp_on = 0; s_lut_sig = 0;
    s_state = s_losses <= 3 ? 0 : -1;
}

static void wg_flip(void)
{
    static double last;
    double now = emscripten_get_now();
    s_frame++;
    {
        static long lose_at = -2;
        if (lose_at == -2) lose_at = env_int("DAH_WEBGL_LOSE_AT", -1);
        if (s_state > 0 && lose_at > 0 && s_frame == (unsigned long)lose_at) {
            LOG("losing the context on purpose (DAH_WEBGL_LOSE_AT)\n");
            dwg_lose();
        }
    }
    if (s_state > 0 && dwg_lost())
        lost_reset();
    if (s_check < 0) s_check = getenv("DAH_WEBGL_CHECK") ? atoi(getenv("DAH_WEBGL_CHECK")) : 0;
    if (s_check && last && now - last > 50)
        LOG("slow flip %lu: %.0f ms - compile %.1f (%u), link %.1f (%u), upload %.1f (%u, %u new), hash %.1f, readback %.1f\n",
            s_frame, now - last, s_ft.compile, s_ft.ncompile, s_ft.link, s_ft.nlink, s_ft.upload,
            s_ft.nupload, s_ft.ntexnew, s_ft.hash, s_ft.read);
    if (s_check && last) {
        double d = now - last;
        s_fw.n++; s_fw.sum += d; s_fw.draw += s_ft.draw; s_fw.read += s_ft.read;
        s_fw.inputs += s_ft.inputs; s_fw.bytes += s_ft.bytes;
        s_fw.build += s_ft.compile + s_ft.link; s_fw.nlink += s_ft.nlink;
        if (d > 34) s_fw.over34++;
        if (d > 50) s_fw.over50++;
        if (s_fw.n == 300) {
            LOG("300 flips: mean %.1f ms, %u over 34 ms, %u over 50; per flip %.1f ms drawing (of it %.1f ms vertex inputs, %.1f MB), %.1f ms readback; shaders built: %u programs, %.0f ms\n",
                s_fw.sum / 300, s_fw.over34, s_fw.over50, s_fw.draw / 300, s_fw.inputs / 300, s_fw.bytes / 300 / 1e6, s_fw.read / 300, s_fw.nlink, s_fw.build);
            memset(&s_fw, 0, sizeof s_fw);
        }
    }
    memset(&s_ft, 0, sizeof s_ft);
    last = now;
    if (s_frame == 1 || s_frame % 300 == 0)
        LOG("flip %lu: %lu batches (%lu vertex programs on the GPU, %lu on the CPU), %lu clears, %lu refused (CPU)\n",
            s_frame, s_batches + s_prog_batches, s_prog_batches, s_prog_cpu, s_cleared, s_refused);
}

static const Nv2aBackend s_webgl = {
    .clear = wg_clear, .accepts = wg_accepts, .draw = wg_draw, .flip = wg_flip,
    .draw_program = wg_draw_program,
};

void dah_gpu_webgl_register(void)
{
    nv2a_backend_register_with_present_sync(&s_webgl, wg_present_sync);
    LOG("registered: batches drawn with WebGL2 on the executor's thread\n");
}

#endif /* __EMSCRIPTEN__ */
