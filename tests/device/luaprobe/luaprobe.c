// luaprobe.c - TEST ONLY. Opens the ALSA sequencer port "MT Probe Link" and sends one SysEx to the MPC app for
// every byte written into the FIFO /run/mtprobe/go. Ends by itself after 2 hours.
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

struct Ext { unsigned len; void* ptr; } __attribute__((packed));
struct Ev { unsigned char type, flags, tag, queue; unsigned time[2]; unsigned char src[2], dst[2]; union { struct Ext ext; unsigned char raw[12]; } d; };
_Static_assert(sizeof(struct Ev) == 28, "snd_seq_event_t");

int main(void)
{
    void* so = dlopen("libasound.so.2", RTLD_NOW);
    if (!so) { puts(dlerror()); return 1; }
    int (*open_)(void**, const char*, int, int) = dlsym(so, "snd_seq_open");
    int (*name)(void*, const char*) = dlsym(so, "snd_seq_set_client_name");
    int (*port)(void*, const char*, unsigned, unsigned) = dlsym(so, "snd_seq_create_simple_port");
    int (*out)(void*, void*) = dlsym(so, "snd_seq_event_output_direct");
    void* h = 0;
    if (!open_ || !name || !port || !out || open_(&h, "default", 3, 0) < 0) return 2;
    name(h, "MT Probe");
    int p = port(h, "Link", 1 | 2 | 32 | 64, 2 | 1 << 20);
    if (p < 0) return 3;
    mkfifo("/run/mtprobe/go", 0600);
    int f = open("/run/mtprobe/go", O_RDWR | O_NONBLOCK);
    static unsigned char msg[] = { 0xF0, 0x7D, 0x01, 0xF7 };
    for (time_t end = time(0) + 7200; time(0) < end; usleep(20000))
    {
        char c;
        if (read(f, &c, 1) != 1) continue;
        struct Ev e; memset(&e, 0, sizeof e);
        e.type = 130; e.flags = 4; e.queue = 253; e.src[1] = (unsigned char)p; e.dst[0] = 254; e.dst[1] = 253;
        e.d.ext.len = sizeof msg; e.d.ext.ptr = msg;
        out(h, &e);
    }
    return 0;
}
