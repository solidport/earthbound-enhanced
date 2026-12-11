/* A tiny stand-in for SDL2 so the real PC frontend (frontend/main_native.c)
 * runs headless for testing: no window, no sound, keyboard driven by a
 * script, and the presented pictures written to disk. Development only.
 *
 *   EB_KEYS="frames:keys,..."  keys held per presented frame (M=F1 menu, X=A Z=B
 *                               Q=L W=R U D L R arrows, E=Start), "-" none
 *   EB_SHOTS="from,every,dir"  write presented frame n (n>=from, every N) as PPM
 *   EB_FRAMES=n                 quit after n presented frames
 *   (E and T also send one key-down event each step: Enter sends a chat
 *   line, T opens the chat box)
 *   EB_TEXT="n=text|n=text"     typed text (SDL_TEXTINPUT) at presented frame n
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Uint8 keys[SDL_NUM_SCANCODES];
static unsigned presents;
static const uint16_t *last_px;
static int last_w;
static uint16_t shot[340 * 224];

typedef struct { int frames; char k[16]; } step_t;
static step_t steps[4096];
static int nsteps, ready, f1_step = -1, f1_sent = -1;   /* 'M': press F1 (Enhanced Options) once */
static int down_step = -1, down_sent = -1, down_key;      /* 'E' / 'T': one key-down event */

static void parse(void)
{
    ready = 1;
    const char *s = getenv("EB_KEYS");
    while (s && *s && nsteps < 4096) {
        step_t *st = &steps[nsteps++];
        st->frames = atoi(s);
        const char *c = strchr(s, ':');
        if (!c) break;
        c++;
        int i = 0;
        while (*c && *c != ',' && i < 15) st->k[i++] = *c++;
        st->k[i] = 0;
        s = *c == ',' ? c + 1 : c;
    }
}

static void set_keys(unsigned n)
{
    if (!ready) parse();
    memset(keys, 0, sizeof keys);
    unsigned acc = 0;
    for (int i = 0; i < nsteps; i++) {
        if (n < acc + (unsigned)steps[i].frames) {
            for (const char *k = steps[i].k; *k; k++) switch (*k) {
                case 'X': keys[SDL_SCANCODE_X] = 1; break;
                case 'Z': keys[SDL_SCANCODE_Z] = 1; break;
                case 'Q': keys[SDL_SCANCODE_Q] = 1; break;
                case 'W': keys[SDL_SCANCODE_W] = 1; break;
                case 'U': keys[SDL_SCANCODE_UP] = 1; break;
                case 'D': keys[SDL_SCANCODE_DOWN] = 1; break;
                case 'L': keys[SDL_SCANCODE_LEFT] = 1; break;
                case 'R': keys[SDL_SCANCODE_RIGHT] = 1; break;
                case 'E': keys[SDL_SCANCODE_RETURN] = 1; down_step = i; down_key = SDL_SCANCODE_RETURN; break;
                case 'T': keys[SDL_SCANCODE_T] = 1; down_step = i; down_key = SDL_SCANCODE_T; break;
                case 'S': keys[SDL_SCANCODE_S] = 1; break;
                case '<': keys[SDL_SCANCODE_COMMA] = 1; break;
                case '[': keys[SDL_SCANCODE_PAGEUP] = 1; break;
                case ']': keys[SDL_SCANCODE_PAGEDOWN] = 1; break;
                case '>': keys[SDL_SCANCODE_PERIOD] = 1; break;
                case 'M': f1_step = i; break;
                default: break;
            }
            return;
        }
        acc += (unsigned)steps[i].frames;
    }
}

int SDL_Init(Uint32 f) { (void)f; set_keys(0); return 0; }
void SDL_Quit(void) {}
const char *SDL_GetError(void) { return ""; }
SDL_bool SDL_SetHint(const char *n, const char *v) { (void)n; (void)v; return SDL_TRUE; }
char *SDL_GetBasePath(void) { char *p = malloc(3); strcpy(p, "./"); return p; }
void SDL_free(void *p) { free(p); }
static int real_clock(void) { static int r = -1; if (r < 0) r = getenv("EB_REALCLOCK") != NULL; return r; }   /* tests of the frame timer */
static Uint64 real_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (Uint64)t.tv_sec * 1000000u + (Uint64)t.tv_nsec / 1000u; }
Uint32 SDL_GetTicks(void) { static Uint32 calls; if (real_clock()) return (Uint32)(real_us() / 1000u); return presents * 16 + presents / 3 + (++calls / 64); }   /* also moves when nothing is presented (waits at exit) */
int SDL_ShowSimpleMessageBox(Uint32 f, const char *t, const char *m, SDL_Window *w) { (void)f; (void)w; fprintf(stderr, "[message] %s: %s\n", t, m); return 0; }
int SDL_GetDesktopDisplayMode(int i, SDL_DisplayMode *m) { (void)i; memset(m, 0, sizeof *m); m->w = 1280; m->h = 720; return 0; }
/* the display's refresh rate: EB_HZ (default 60) */
int SDL_GetCurrentDisplayMode(int i, SDL_DisplayMode *m) { (void)i; memset(m, 0, sizeof *m); m->w = 1280; m->h = 720; m->refresh_rate = getenv("EB_HZ") ? atoi(getenv("EB_HZ")) : 60; return 0; }
int SDL_GetWindowDisplayIndex(SDL_Window *w) { (void)w; return 0; }
const char *SDL_GetCurrentVideoDriver(void) { return "headless"; }
int SDL_RenderSetVSync(SDL_Renderer *r, int v) { (void)r; (void)v; return 0; }
SDL_Window *SDL_CreateWindow(const char *t, int x, int y, int w, int h, Uint32 f) { (void)t; (void)x; (void)y; (void)w; (void)h; (void)f; return (SDL_Window *)1; }
void SDL_DestroyWindow(SDL_Window *w) { (void)w; }
Uint32 SDL_GetWindowFlags(SDL_Window *w) { (void)w; return 0; }
int SDL_SetWindowFullscreen(SDL_Window *w, Uint32 f) { (void)w; (void)f; return 0; }
SDL_Renderer *SDL_CreateRenderer(SDL_Window *w, int i, Uint32 f) { (void)w; (void)i; (void)f; return (SDL_Renderer *)1; }
void SDL_DestroyRenderer(SDL_Renderer *r) { (void)r; }
int SDL_GetRendererOutputSize(SDL_Renderer *r, int *w, int *h) { (void)r; *w = 1280; *h = 720; return 0; }
struct tex { int w, h; };
SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 f, int a, int w, int h) { (void)r; (void)f; (void)a; struct tex *t = malloc(sizeof *t); t->w = w; t->h = h; return (SDL_Texture *)t; }
void SDL_DestroyTexture(SDL_Texture *t) { free(t); }
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *px, int pitch)
{
    (void)r;
    struct tex *x = (struct tex *)t;
    if (x->h == 224 && (x->w == 256 || x->w == 340)) { last_w = pitch / 2; memcpy(shot, px, (size_t)last_w * 224 * 2); last_px = shot; }
    return 0;
}
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode b) { (void)t; (void)b; return 0; }
int SDL_SetTextureAlphaMod(SDL_Texture *t, Uint8 a) { (void)t; (void)a; return 0; }
int SDL_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b) { (void)t; (void)r; (void)g; (void)b; return 0; }
int SDL_SetTextureScaleMode(SDL_Texture *t, SDL_ScaleMode m) { (void)t; (void)m; return 0; }
int SDL_SetRenderTarget(SDL_Renderer *r, SDL_Texture *t) { (void)r; return t ? -1 : 0; }
int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 a, Uint8 b, Uint8 c, Uint8 d) { (void)r; (void)a; (void)b; (void)c; (void)d; return 0; }
int SDL_RenderClear(SDL_Renderer *r) { (void)r; return 0; }
int SDL_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *a, const SDL_Rect *b) { (void)r; (void)t; (void)a; (void)b; return 0; }
void SDL_RenderPresent(SDL_Renderer *r)
{
    (void)r;
    static int from = -1, every = 1;
    static char dir[256];
    if (from < 0) {
        from = 1 << 30;
        const char *s = getenv("EB_SHOTS");
        if (s) sscanf(s, "%d,%d,%255s", &from, &every, dir);
    }
    if (last_px && (int)presents >= from && ((int)presents - from) % every == 0) {
        char fn[300];
        snprintf(fn, sizeof fn, "%s/p%06u.ppm", dir, presents);
        FILE *o = fopen(fn, "wb");
        if (o) {
            fprintf(o, "P6 %d 224 255\n", last_w);
            for (int i = 0; i < last_w * 224; i++) {
                uint16_t c = last_px[i];
                unsigned char p[3] = { (unsigned char)((c >> 11) << 3), (unsigned char)(((c >> 5) & 63) << 2), (unsigned char)((c & 31) << 3) };
                fwrite(p, 1, 3, o);
            }
            fclose(o);
        }
    }
    presents++;
    set_keys(presents);
}
const Uint8 *SDL_GetKeyboardState(int *n) { if (n) *n = SDL_NUM_SCANCODES; return keys; }
int SDL_PollEvent(SDL_Event *e)
{
    static unsigned quit_at;
    if (!quit_at) { const char *s = getenv("EB_FRAMES"); quit_at = s ? (unsigned)atoi(s) : 100000; }
    if (f1_step >= 0 && f1_step != f1_sent && e) {
        f1_sent = f1_step;
        memset(e, 0, sizeof *e); e->type = SDL_KEYDOWN; e->key.keysym.scancode = SDL_SCANCODE_F1;
        return 1;
    }
    if (down_step >= 0 && down_step != down_sent && e) {
        down_sent = down_step;
        memset(e, 0, sizeof *e); e->type = SDL_KEYDOWN; e->key.keysym.scancode = (SDL_Scancode)down_key;
        e->key.keysym.sym = down_key == SDL_SCANCODE_RETURN ? SDLK_RETURN : SDLK_t;
        return 1;
    }
    static unsigned text_done;                             /* EB_TEXT entries already typed */
    const char *tx = getenv("EB_TEXT");
    if (tx && e) {
        unsigned idx = 0;
        for (const char *q = tx; *q; idx++) {
            unsigned at = (unsigned)atoi(q);
            const char *eq = strchr(q, '='), *end = strchr(q, '|');
            if (!eq) break;
            if (!end) end = q + strlen(q);
            if (idx >= text_done && presents >= at) {
                text_done = idx + 1;
                memset(e, 0, sizeof *e); e->type = SDL_TEXTINPUT;
                size_t n = (size_t)(end - eq - 1) < sizeof e->text.text - 1 ? (size_t)(end - eq - 1) : sizeof e->text.text - 1;
                memcpy(e->text.text, eq + 1, n);
                return 1;
            }
            q = *end ? end + 1 : end;
        }
    }
    static int sent;
    if (presents >= quit_at && e && !sent) { sent = 1; memset(e, 0, sizeof *e); e->type = SDL_QUIT; return 1; }
    return 0;
}
int SDL_NumJoysticks(void) { return 0; }
SDL_bool SDL_IsGameController(int i) { (void)i; return SDL_FALSE; }
SDL_GameController *SDL_GameControllerOpen(int i) { (void)i; return NULL; }
void SDL_GameControllerClose(SDL_GameController *c) { (void)c; }
const char *SDL_GameControllerName(SDL_GameController *c) { (void)c; return ""; }
Sint16 SDL_GameControllerGetAxis(SDL_GameController *c, SDL_GameControllerAxis a) { (void)c; (void)a; return 0; }
int SDL_GameControllerRumble(SDL_GameController *c, Uint16 a, Uint16 b, Uint32 ms) { (void)c; (void)a; (void)b; (void)ms; return 0; }
Uint8 SDL_GameControllerGetButton(SDL_GameController *c, SDL_GameControllerButton b) { (void)c; (void)b; return 0; }
SDL_Joystick *SDL_GameControllerGetJoystick(SDL_GameController *c) { (void)c; return NULL; }
SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick *j) { (void)j; return 0; }
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *d, int c, const SDL_AudioSpec *w, SDL_AudioSpec *h, int a) { (void)d; (void)c; (void)w; (void)h; (void)a; return 0; }
void SDL_CloseAudioDevice(SDL_AudioDeviceID d) { (void)d; }
void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int p) { (void)d; (void)p; }
int SDL_QueueAudio(SDL_AudioDeviceID d, const void *p, Uint32 n) { (void)d; (void)p; (void)n; return 0; }
Uint32 SDL_GetQueuedAudioSize(SDL_AudioDeviceID d) { (void)d; return 0; }
void SDL_ClearQueuedAudio(SDL_AudioDeviceID d) { (void)d; }
void *SDL_memset(void *d, int c, size_t n) { return memset(d, c, n); }
Uint64 SDL_GetTicks64(void) { return SDL_GetTicks(); }
Uint64 SDL_GetPerformanceCounter(void) { return real_clock() ? real_us() : (Uint64)SDL_GetTicks() * 1000; }
Uint64 SDL_GetPerformanceFrequency(void) { return 1000000; }
int SDL_LockTexture(SDL_Texture *t, const SDL_Rect *r, void **p, int *pitch) { (void)t; (void)r; static uint32_t buf[1024 * 512]; *p = buf; *pitch = 1024 * 4; return 0; }
void SDL_UnlockTexture(SDL_Texture *t) { (void)t; }

/* threads and locks (the log writer) */
#include <pthread.h>
#include <unistd.h>
SDL_mutex *SDL_CreateMutex(void) { pthread_mutex_t *m = malloc(sizeof *m); pthread_mutex_init(m, NULL); return (SDL_mutex *)m; }
int SDL_LockMutex(SDL_mutex *m) { return pthread_mutex_lock((pthread_mutex_t *)m); }
int SDL_UnlockMutex(SDL_mutex *m) { return pthread_mutex_unlock((pthread_mutex_t *)m); }
void SDL_DestroyMutex(SDL_mutex *m) { pthread_mutex_destroy((pthread_mutex_t *)m); free(m); }
struct thr { pthread_t t; SDL_ThreadFunction fn; void *data; int ret; };
static void *thr_main(void *p) { struct thr *t = p; t->ret = t->fn(t->data); return NULL; }
SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *name, void *data)
{
    (void)name;
    struct thr *t = malloc(sizeof *t);
    t->fn = fn; t->data = data;
    if (pthread_create(&t->t, NULL, thr_main, t) != 0) { free(t); return NULL; }
    return (SDL_Thread *)t;
}
void SDL_WaitThread(SDL_Thread *th, int *status) { struct thr *t = (struct thr *)th; pthread_join(t->t, NULL); if (status) *status = t->ret; free(t); }
void SDL_Delay(Uint32 ms) { usleep(ms * 1000); }
int SDL_AtomicSet(SDL_atomic_t *a, int v) { return __atomic_exchange_n(&a->value, v, __ATOMIC_SEQ_CST); }
int SDL_AtomicGet(SDL_atomic_t *a) { return __atomic_load_n(&a->value, __ATOMIC_SEQ_CST); }
SDL_BlendMode SDL_ComposeCustomBlendMode(SDL_BlendFactor a, SDL_BlendFactor b, SDL_BlendOperation c,
                                         SDL_BlendFactor d, SDL_BlendFactor e, SDL_BlendOperation f)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f;
    return SDL_BLENDMODE_BLEND;
}
