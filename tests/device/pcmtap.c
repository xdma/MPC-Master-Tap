// pcmtap.so - TEST ONLY. LD_PRELOAD shim that copies what the MPC app hands to snd_pcm_writei, i.e. the
// samples of every output (Out 1..6, USB Out 1..24) in one clock domain, into /dev/shm/pcmtap.
// It never changes the audio. Loaded by a /run drop-in, so a reboot removes it.
//
// Channels in the 30-channel stream: 0-5 = Out 1-6, 6-29 = USB Out 1-24 (checked by tests on the device).
// Controls (written from outside): arm = 1 starts one recording of the first kKeep channels; done frames in
// `frames`. The online comparison delays Out 1/2 by `lag` frames and compares with USB 1/2 and USB 3/4.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define KEEP 14
#define RATE 44100
#define SECONDS 30
#define HIST 8192

typedef struct {
    uint32_t magic, keep, capacity, channels;
    _Atomic uint32_t arm;          // 0 idle, 1 record, 2 full
    _Atomic uint32_t frames;       // recorded frames
    _Atomic uint32_t compare;      // 0 off, 1 reset and start, 2 running
    int32_t lag;                   // USB behind Out 1/2, frames
    uint64_t calls, total, compared;
    uint64_t mismatch[2];          // frames that differ, USB 1/2 and USB 3/4
    uint64_t first[2], last[2];    // frame number (since compare start) of the first and last mismatch
    uint32_t maxdiff[2];
    uint64_t shortWrites, errors;  // snd_pcm_writei results
    uint64_t nonzero;              // compared frames with sound on Out 1/2
} Head;

static Head *H;
static int32_t *D;
static int32_t hist[HIST][2];
static uint64_t hpos;
static long (*real_writei)(void *, const void *, unsigned long);

__attribute__((constructor)) static void init(void)
{
    char name[32] = {0};
    int c = open("/proc/self/comm", O_RDONLY);
    if (c >= 0) { (void)!read(c, name, sizeof name - 1); close(c); }
    if (strncmp(name, "MPC", 3) != 0) return;              // the launcher script also inherits LD_PRELOAD
    size_t cap = (size_t)RATE * SECONDS, size = sizeof(Head) + cap * KEEP * 4;
    int fd = open("/dev/shm/pcmtap", O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) return;
    if (ftruncate(fd, 0) == 0 && ftruncate(fd, (off_t)size) == 0) {
        void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, fd, 0);
        if (p != MAP_FAILED) {
            H = p; D = (int32_t *)((char *)p + sizeof(Head));
            H->keep = KEEP; H->capacity = (uint32_t)cap; H->magic = 0x50434D54;
        }
    }
    close(fd);
}

static void look(const int32_t *s, unsigned long n)
{
    H->calls++; H->total += n;
    if (atomic_load(&H->arm) == 1) {
        uint32_t f = atomic_load(&H->frames);
        for (unsigned long i = 0; i < n && f < H->capacity; i++, f++) memcpy(D + (size_t)f * KEEP, s + i * 30, KEEP * 4);
        atomic_store(&H->frames, f);
        if (f >= H->capacity) atomic_store(&H->arm, 2);
    }
    uint32_t cmp = atomic_load(&H->compare);
    if (!cmp) return;
    if (cmp == 1) {
        H->compared = H->nonzero = 0; memset(H->mismatch, 0, 16); memset(H->first, 0, 16); memset(H->last, 0, 16); memset(H->maxdiff, 0, 8);
        hpos = 0; atomic_store(&H->compare, 2);
    }
    uint64_t lag = (uint64_t)(H->lag < 0 ? 0 : H->lag >= HIST ? HIST - 1 : H->lag);
    for (unsigned long i = 0; i < n; i++, s += 30, hpos++) {
        hist[hpos % HIST][0] = s[0]; hist[hpos % HIST][1] = s[1];
        if (hpos < lag) continue;
        const int32_t *r = hist[(hpos - lag) % HIST];
        if (r[0] | r[1]) H->nonzero++;
        for (int k = 0; k < 2; k++) {
            int64_t a = (int64_t)s[6 + 2 * k] - r[0], b = (int64_t)s[7 + 2 * k] - r[1];
            if (a < 0) a = -a;
            if (b < 0) b = -b;
            if (b > a) a = b;
            if (a) {
                if (!H->mismatch[k]++) H->first[k] = hpos;
                H->last[k] = hpos;
                if ((uint64_t)a > H->maxdiff[k]) H->maxdiff[k] = (uint32_t)a;
            }
        }
        H->compared++;
    }
}

long snd_pcm_writei(void *pcm, const void *buf, unsigned long n)
{
    if (!real_writei) real_writei = (long (*)(void *, const void *, unsigned long))dlsym(RTLD_NEXT, "snd_pcm_writei");
    long r = real_writei(pcm, buf, n);
    if (H) {
        if (r < 0) H->errors++;
        else { if ((unsigned long)r < n) H->shortWrites++; look(buf, (unsigned long)r); }
    }
    return r;
}
