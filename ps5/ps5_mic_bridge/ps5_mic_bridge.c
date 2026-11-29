/* SPDX-License-Identifier: MIT
 *
 * ps5_mic_bridge.elf — Native PS5 background daemon (<1 MB RAM) bridging the
 * DualSense built-in microphone (libSceAudioIn.sprx) over localhost/LAN UDP
 * using the PS5M v1 packet format into PS5Buddy running under prospero-win
 * (or on a PC in LAN mode).
 *
 * Launch via elfldr (port 9021). Stop cleanly by creating /data/ps5buddy/mic_bridge.stop
 * or sending SIGTERM. Optional target override in /data/ps5buddy/mic_target.txt ("<ip>:<port>").
 */

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Direct PS5 system library imports (resolved via ps5-payload-sdk NID stubs by elfldr) */
extern int sceUserServiceInitialize(const void *params);
extern int sceUserServiceGetForegroundUser(int32_t *user_id);
extern int sceUserServiceGetInitialUser(int32_t *user_id);
extern int sceAudioInInit(void);
extern int sceAudioInOpen(int user_id, uint32_t type, uint32_t index,
                          uint32_t len, uint32_t freq, uint32_t param);
extern int sceAudioInInput(int handle, void *dest);
extern int sceAudioInGetSilentState(int handle);
extern int sceAudioInClose(int handle);

#define PS5_AUDIO_IN_TYPE_VOICE_CHAT 0u
#define PS5_AUDIO_IN_FORMAT_S16_MONO 0u
#define PS5_AUDIO_IN_FREQ            48000u
#define PS5_AUDIO_IN_GRAIN           256u  /* 5.33 ms at 48 kHz -> 128 samples at 24 kHz */
#define PS5_OUT_RATE                 24000u
#define PS5_PKT_FRAMES               256u  /* 2 blocks = 10.67 ms = 512 B PCM16 payload */

#define PS5M_FLAG_MUTED              0x0001u

struct __attribute__((packed)) Ps5MicUdpHeader {
    char     magic[4];    /* "PS5M" */
    uint16_t seq;
    uint16_t flags;
    uint32_t sample_rate;
    uint16_t channels;
    uint16_t frame_count;
};

struct __attribute__((packed)) Ps5MicUdpPacket {
    struct Ps5MicUdpHeader hdr;
    int16_t pcm[PS5_PKT_FRAMES];
};

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static int file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static void load_target_endpoint(char *ip_out, size_t ip_sz, uint16_t *port_out) {
    snprintf(ip_out, ip_sz, "127.0.0.1");
    *port_out = 24001;

    FILE *f = fopen("/data/ps5buddy/mic_target.txt", "r");
    if (!f) return;
    char line[128];
    if (fgets(line, sizeof(line), f)) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        char *colon = strchr(line, ':');
        if (colon) {
            *colon = '\0';
            int p = atoi(colon + 1);
            if (p > 0 && p <= 65535) *port_out = (uint16_t)p;
        }
        if (line[0] != '\0') {
            snprintf(ip_out, ip_sz, "%s", line);
        }
    }
    fclose(f);
}

static int16_t clamp16(float v) {
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)(v >= 0.0f ? (v + 0.5f) : (v - 0.5f));
}

int main(void) {
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    mkdir("/data/ps5buddy", 0777);
    unlink("/data/ps5buddy/mic_bridge.stop");

    FILE *logf = fopen("/data/ps5buddy/mic_bridge.log", "w");
    if (logf) {
        setvbuf(logf, NULL, _IONBF, 0);
        fprintf(logf, "[ps5_mic_bridge] Starting native PS5 DualSense mic bridge...\n");
    }

    int urc = sceUserServiceInitialize(NULL);
    if (logf) fprintf(logf, "[ps5_mic_bridge] sceUserServiceInitialize rc=0x%x\n", urc);

    int32_t user_id = 0x10000000;
    int rc = sceUserServiceGetForegroundUser(&user_id);
    if (logf) fprintf(logf, "[ps5_mic_bridge] GetForegroundUser -> user=0x%x (rc=0x%x)\n", user_id, rc);
    if (rc < 0) {
        rc = sceUserServiceGetInitialUser(&user_id);
        if (logf) fprintf(logf, "[ps5_mic_bridge] GetInitialUser -> user=0x%x (rc=0x%x)\n", user_id, rc);
    }

    rc = sceAudioInInit();
    if (logf) fprintf(logf, "[ps5_mic_bridge] sceAudioInInit rc=0x%x\n", rc);

    int handle = sceAudioInOpen(user_id, PS5_AUDIO_IN_TYPE_VOICE_CHAT, 0,
                                PS5_AUDIO_IN_GRAIN, PS5_AUDIO_IN_FREQ, PS5_AUDIO_IN_FORMAT_S16_MONO);
    if (handle < 0) {
        if (logf) fprintf(logf, "[ps5_mic_bridge] sceAudioInOpen(type=0,param=0) failed: 0x%x; trying type=1\n", handle);
        handle = sceAudioInOpen(user_id, 1u, 0, PS5_AUDIO_IN_GRAIN, PS5_AUDIO_IN_FREQ, PS5_AUDIO_IN_FORMAT_S16_MONO);
    }
    if (handle < 0) {
        if (logf) fprintf(logf, "[ps5_mic_bridge] sceAudioInOpen(type=1,param=0) failed: 0x%x; trying SYSTEM user\n", handle);
        handle = sceAudioInOpen(0xff, PS5_AUDIO_IN_TYPE_VOICE_CHAT, 0,
                                PS5_AUDIO_IN_GRAIN, PS5_AUDIO_IN_FREQ, PS5_AUDIO_IN_FORMAT_S16_MONO);
    }
    if (handle < 0) {
        if (logf) fprintf(logf, "[ps5_mic_bridge] All sceAudioInOpen attempts failed: 0x%x\n", handle);
        if (logf) fclose(logf);
        return 1;
    }

    if (logf) fprintf(logf, "[ps5_mic_bridge] Opened AudioIn handle=%d\n", handle);

    char target_ip[64];
    uint16_t target_port = 24001;
    load_target_endpoint(target_ip, sizeof(target_ip), &target_port);

    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        if (logf) fprintf(logf, "[ps5_mic_bridge] socket() failed errno=%d\n", errno);
        sceAudioInClose(handle);
        if (logf) fclose(logf);
        return 1;
    }

    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(target_port);
    inet_pton(AF_INET, target_ip, &dst.sin_addr);

    if (logf) {
        fprintf(logf, "[ps5_mic_bridge] Streaming 48kHz->24kHz mono PCM16 to %s:%u\n",
                target_ip, (unsigned)target_port);
    }

    int16_t raw48[PS5_AUDIO_IN_GRAIN];
    float fir[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    struct Ps5MicUdpPacket pkt;
    memcpy(pkt.hdr.magic, "PS5M", 4);
    pkt.hdr.sample_rate = PS5_OUT_RATE;
    pkt.hdr.channels = 1;
    pkt.hdr.frame_count = PS5_PKT_FRAMES;

    uint16_t seq = 0;
    size_t accum = 0;
    uint64_t total_pkts = 0;

    while (!g_stop) {
        rc = sceAudioInInput(handle, raw48);
        if (rc < 0) {
            struct timespec ts = {0, 10000000L}; /* 10 ms */
            nanosleep(&ts, NULL);
            continue;
        }

        /* 5-tap binomial FIR anti-alias decimation 48 kHz -> 24 kHz (128 samples per grain) */
        for (uint32_t i = 0; i < PS5_AUDIO_IN_GRAIN; ++i) {
            float x = (float)raw48[i];
            float y = 0.0625f * fir[0] + 0.25f * fir[1] + 0.375f * fir[2] + 0.25f * fir[3] + 0.0625f * x;
            fir[0] = fir[1]; fir[1] = fir[2]; fir[2] = fir[3]; fir[3] = x;
            if ((i & 1u) == 1u && accum < PS5_PKT_FRAMES) {
                pkt.pcm[accum++] = clamp16(y);
            }
        }

        if (accum >= PS5_PKT_FRAMES) {
            uint16_t flags = 0;
            if (sceAudioInGetSilentState(handle) != 0) {
                flags |= PS5M_FLAG_MUTED;
            }
            pkt.hdr.seq = seq++;
            pkt.hdr.flags = flags;
            (void)sendto(sock, &pkt, sizeof(pkt), 0, (const struct sockaddr *)&dst, sizeof(dst));
            accum = 0;
            ++total_pkts;

            if ((total_pkts == 1 || (total_pkts % 500) == 0) && logf) {
                int peak = 0;
                for (uint32_t k = 0; k < PS5_PKT_FRAMES; ++k) {
                    int v = pkt.pcm[k] < 0 ? -pkt.pcm[k] : pkt.pcm[k];
                    if (v > peak) peak = v;
                }
                fprintf(logf, "[ps5_mic_bridge] pkts=%llu peak=%d muted=%u\n",
                        (unsigned long long)total_pkts, peak, (unsigned)(flags & PS5M_FLAG_MUTED));
            }

            if ((total_pkts % 200) == 0 && file_exists("/data/ps5buddy/mic_bridge.stop")) {
                break;
            }
        }
    }

    if (logf) {
        fprintf(logf, "[ps5_mic_bridge] Stopping cleanly after %llu packets.\n",
                (unsigned long long)total_pkts);
        fclose(logf);
    }
    close(sock);
    sceAudioInClose(handle);
    return 0;
}
