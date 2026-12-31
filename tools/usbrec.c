// usbrec - records input channels of a CoreAudio device exactly as delivered (float32, no resampling).
// usbrec "<device name part>" <seconds> <first ch> <count> <out.f32>     prints rate, frames and time gaps
#include <CoreAudio/CoreAudio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static float *buf; static size_t cap, pos; static int first, count, total; static double expect = -1; static int gaps, calls, overloads;
static OSStatus io(AudioObjectID d, const AudioTimeStamp *now, const AudioBufferList *in, const AudioTimeStamp *t, AudioBufferList *out, const AudioTimeStamp *ot, void *u)
{
    (void)d; (void)now; (void)out; (void)ot; (void)u;
    UInt32 frames = 0; int ch = 0;
    for (UInt32 b = 0; b < in->mNumberBuffers; b++) {
        const AudioBuffer *a = &in->mBuffers[b]; UInt32 c = a->mNumberChannels, n = c ? a->mDataByteSize / 4 / c : 0; const float *s = a->mData;
        frames = n;
        for (UInt32 k = 0; k < c; k++, ch++) if (ch >= first && ch < first + count && s)
            for (UInt32 i = 0; i < n && pos + i < cap; i++) buf[(pos + i) * (size_t)count + (size_t)(ch - first)] = s[i * c + k];
    }
    total = ch;
    if (t->mFlags & kAudioTimeStampSampleTimeValid) { if (expect >= 0 && t->mSampleTime != expect) gaps++; expect = t->mSampleTime + frames; }
    calls++; if (pos < cap) { pos += frames; if (pos > cap) pos = cap; }
    return 0;
}
static OSStatus over(AudioObjectID o, UInt32 n, const AudioObjectPropertyAddress *a, void *u) { (void)o; (void)n; (void)a; (void)u; overloads++; return 0; }
int main(int c, char **v)
{
    if (c < 6) return 2;
    AudioObjectPropertyAddress a = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, 0};
    AudioObjectID ids[64], dev = 0; UInt32 s = sizeof ids; AudioObjectGetPropertyData(1, &a, 0, 0, &s, ids);
    for (UInt32 i = 0; i < s / 4; i++) {
        a.mSelector = kAudioObjectPropertyName; CFStringRef n = 0; UInt32 z = sizeof n; char t[256] = "";
        if (!AudioObjectGetPropertyData(ids[i], &a, 0, 0, &z, &n) && n) { CFStringGetCString(n, t, 256, kCFStringEncodingUTF8); CFRelease(n); }
        if (strstr(t, v[1])) dev = ids[i];
    }
    if (!dev) { fprintf(stderr, "no device\n"); return 1; }
    Float64 rate = 0; s = 8; a.mSelector = kAudioDevicePropertyNominalSampleRate; AudioObjectGetPropertyData(dev, &a, 0, 0, &s, &rate);
    first = atoi(v[3]); count = atoi(v[4]); cap = (size_t)(atof(v[2]) * rate); buf = calloc(cap * (size_t)count, 4);
    a.mSelector = kAudioDeviceProcessorOverload; AudioObjectAddPropertyListener(dev, &a, over, 0);
    AudioDeviceIOProcID p; if (AudioDeviceCreateIOProcID(dev, io, 0, &p)) return 1;
    if (AudioDeviceStart(dev, p)) { fprintf(stderr, "cannot start\n"); return 1; }
    for (double w = 0; pos < cap && w < atof(v[2]) + 10; w += 0.05) usleep(50000);
    AudioDeviceStop(dev, p); AudioDeviceDestroyIOProcID(dev, p);
    FILE *f = fopen(v[5], "wb"); fwrite(buf, 4 * (size_t)count, pos, f); fclose(f);
    printf("rate %.0f frames %zu device channels %d calls %d time gaps %d overloads %d\n", rate, pos, total, calls, gaps, overloads);
    return pos < cap;
}
