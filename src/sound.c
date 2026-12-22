/*
 * sound.c - Sound_: the original's sound buffers, mixed here (sound.h).
 *
 * Each sound is a WAVE resource: PCM, 8 or 16 bit, mono or stereo, at
 * 11025 or 22050 Hz in the data. A channel steps through it at its own
 * rate (16.16 fixed point) with linear interpolation, and its volume and
 * pan become a gain per side, as DirectSound applies them: the volume in
 * hundredths of a decibel, and the pan lowering the other side by as much.
 */

#include "sound.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clip.h"
#include "platform.h"

enum {
    OUTPUT_RATE = 44100,
    CHANNELS = 64       /* the original has 511; never near that */
};

/* The packs that hold only sounds: the common ones, and the speech (300
 * MB in all, a line at a time). */
enum { PACK_SOUNDS = 3, PACK_SPEECH = 4 };

int g_sound_music_volume = -1500;
int g_sound_ambient_volume = -2000;
int g_sound_sfx_volume = -1000;
int g_sound_muted;
int g_sound_voice_volume = -750;

struct channel {
    resource_id id;         /* 0: free */
    const u8 *data;
    u32 frames;             /* in the data */
    int channels, bits;
    u32 step;               /* 16.16, data frames per output frame */
    u32 pos, frac;
    int loop;
    int volume, pan;
    float left, right;
};

/* A stream of samples handed over as they are decoded (a movie's sound),
 * kept in a ring of STREAM_SIZE frames. */
enum { STREAM_SIZE = 1 << 18 };

struct stream {
    s16 *ring;          /* STREAM_SIZE frames of `channels` samples */
    int channels;
    u32 step, frac;
    u32 read, write;    /* frames, wrapping */
    float gain;
};

static struct channel s_channels[CHANNELS];
static struct stream s_stream;
static struct channel s_music;
static int s_output;
static int s_ready;
static u32 s_clock;
static void dump_header(void);
static FILE *s_dump;        /* SAN_SOUND_DUMP: the mix as a WAVE file */
static u32 s_dumped;

static float gain(int hundredths)
{
    if (hundredths <= SOUND_SILENCE) {
        return 0.0f;
    }
    return (float)pow(10.0, (double)hundredths / 2000.0);
}

static void set_gains(struct channel *c)
{
    int left = c->volume, right = c->volume;

    if (c->pan > 0) {
        left -= c->pan;
    } else {
        right += c->pan;
    }
    c->left = gain(left);
    c->right = gain(right);
}

/* sntrm.exe 0x431880 Sound_isValidSoundResource: the "fmt " and "data"
 * chunks of a RIFF WAVE. */
static int wave_parse(const u8 *data, u32 size, struct channel *c)
{
    const u8 *fmt = NULL, *samples = NULL;
    u32 p = 12, end, bytes = 0, frame;

    if (data == NULL || size < 12 || memcmp(data, "RIFF", 4) != 0
        || memcmp(data + 8, "WAVE", 4) != 0) {
        return 0;
    }
    end = SAN_MIN(size, rd_u32(data + 4) + 8);
    while (p + 8 <= end) {
        u32 len = rd_u32(data + p + 4);

        if (memcmp(data + p, "fmt ", 4) == 0 && fmt == NULL) {
            if (len < 14) {
                return 0;
            }
            fmt = data + p + 8;
        } else if (memcmp(data + p, "data", 4) == 0 && samples == NULL) {
            samples = data + p + 8;
            bytes = SAN_MIN(len, end - p - 8);
        }
        p += 8 + ((len + 1) & ~1u);
    }
    if (fmt == NULL || samples == NULL || rd_u16(fmt) != 1) {
        return 0;
    }
    c->channels = rd_u16(fmt + 2) == 2 ? 2 : 1;
    c->bits = rd_u16(fmt + 14) == 8 ? 8 : 16;
    frame = (u32)(c->channels * c->bits / 8);
    c->data = samples;
    c->frames = bytes / frame;
    c->step = (u32)(((u64)rd_u32(fmt + 4) << 16) / OUTPUT_RATE);
    c->pos = c->frac = 0;
    return c->frames > 0 && c->step > 0;
}

static int sample(const struct channel *c, u32 frame, int side)
{
    u32 i = frame * (u32)c->channels + (u32)(c->channels == 2 ? side : 0);

    if (c->bits == 8) {
        return ((int)c->data[i] - 128) << 8;
    }
    return rd_s16(c->data + 2 * i);
}

/* Moves a channel on by `frames` output frames; 0 when it has ended. */
static int advance(struct channel *c, u32 frames)
{
    u64 at = ((u64)c->pos << 16) + c->frac + (u64)c->step * frames;

    c->pos = (u32)SAN_MIN(at >> 16, (u64)0xFFFFFFFFu);
    c->frac = (u32)(at & 0xFFFF);
    if (c->pos >= c->frames) {
        if (!c->loop) {
            return 0;
        }
        c->pos %= c->frames;
    }
    return 1;
}

static void mix_channel(struct channel *c, s32 *acc, int frames)
{
    int i;

    for (i = 0; i < frames; i++) {
        u32 next = c->pos + 1 < c->frames ? c->pos + 1 : (c->loop ? 0 : c->pos);
        int l0 = sample(c, c->pos, 0), r0 = sample(c, c->pos, 1);
        int l1 = sample(c, next, 0), r1 = sample(c, next, 1);
        int l = l0 + (int)(((s32)(l1 - l0) * (s32)c->frac) >> 16);
        int r = r0 + (int)(((s32)(r1 - r0) * (s32)c->frac) >> 16);

        acc[2 * i] += (s32)((float)l * c->left);
        acc[2 * i + 1] += (s32)((float)r * c->right);
        if (!advance(c, 1)) {
            c->id = 0;
            return;
        }
    }
}

static void mix_stream(s32 *acc, int frames)
{
    struct stream *st = &s_stream;
    int i;

    for (i = 0; i < frames && st->read != st->write; i++) {
        u32 at = st->read % STREAM_SIZE, next = (st->read + 1) % STREAM_SIZE;
        int c = st->channels - 1;
        int l0 = st->ring[at * 2], r0 = st->ring[at * 2 + (u32)c];
        int l1 = l0, r1 = r0, step;

        if (st->read + 1 != st->write) {
            l1 = st->ring[next * 2];
            r1 = st->ring[next * 2 + (u32)c];
        }
        acc[2 * i] += (s32)((float)(l0 + (int)(((s32)(l1 - l0) * (s32)st->frac) >> 16)) * st->gain);
        acc[2 * i + 1] += (s32)((float)(r0 + (int)(((s32)(r1 - r0) * (s32)st->frac) >> 16)) * st->gain);
        step = (int)((st->frac + st->step) >> 16);
        st->frac = (st->frac + st->step) & 0xFFFF;
        if ((u32)step > st->write - st->read) {
            st->read = st->write;
        } else {
            st->read += (u32)step;
        }
    }
}

static void mix(s16 *out, int frames, void *user)
{
    static s32 acc[2 * 4096];
    int i, done = 0;

    (void)user;
    while (done < frames) {
        int n = SAN_MIN(frames - done, 4096);

        memset(acc, 0, sizeof(acc[0]) * 2 * (size_t)n);
        for (i = 0; i < CHANNELS; i++) {
            if (s_channels[i].id != 0) {
                mix_channel(&s_channels[i], acc, n);
            }
        }
        if (s_music.id != 0) {
            mix_channel(&s_music, acc, n);
        }
        if (s_stream.ring != NULL) {
            mix_stream(acc, n);
        }
        for (i = 0; i < 2 * n; i++) {
            out[2 * done + i] = g_sound_muted ? 0 : (s16)SAN_MIN(SAN_MAX(acc[i], -32768), 32767);
        }
        done += n;
    }
}

static void lock(void)
{
    if (s_output) {
        platform_audio_lock();
    }
}

static void unlock(void)
{
    if (s_output) {
        platform_audio_unlock();
    }
}

void sound_init(int output)
{
    memset(s_channels, 0, sizeof(s_channels));
    memset(&s_music, 0, sizeof(s_music));
    s_output = output && platform_audio_open(OUTPUT_RATE, mix, NULL);
    s_ready = 1;
    s_clock = 0;
    if (output && !s_output) {
        san_log("sound: no audio output, the game runs silent\n");
    }
    if (!s_output && getenv("SAN_SOUND_DUMP") != NULL) {
        s_dump = fopen(getenv("SAN_SOUND_DUMP"), "wb");
        s_dumped = 0;
        if (s_dump != NULL) {
            dump_header();
        }
    }
}

static void dump_header(void)
{
    u8 h[44];

    memcpy(h, "RIFF", 4);
    wr_u32(h + 4, 36 + s_dumped * 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    wr_u32(h + 16, 16);
    wr_u16(h + 20, 1);
    wr_u16(h + 22, 2);
    wr_u32(h + 24, OUTPUT_RATE);
    wr_u32(h + 28, OUTPUT_RATE * 4);
    wr_u16(h + 32, 4);
    wr_u16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    wr_u32(h + 40, s_dumped * 4);
    fseek(s_dump, 0, SEEK_SET);
    fwrite(h, sizeof(h), 1, s_dump);
    fseek(s_dump, 0, SEEK_END);
}

void sound_shutdown(void)
{
    if (s_dump != NULL) {
        dump_header();
        fclose(s_dump);
        s_dump = NULL;
    }
    if (s_output) {
        platform_audio_close();
    }
    s_output = 0;
    s_ready = 0;
}

void sound_clock(u32 tick)
{
    u32 elapsed = tick - s_clock;
    int i;

    s_clock = tick;
    clip_update();
    if (s_output || elapsed > 1000) {
        return;
    }
    elapsed = elapsed * OUTPUT_RATE / 1000;
    if (s_dump != NULL) {
        static s16 out[2 * OUTPUT_RATE];
        u8 bytes[4 * 1024];
        u32 k, j;

        mix(out, (int)elapsed, NULL);
        for (k = 0; k < elapsed; k += 1024) {
            u32 n = SAN_MIN(elapsed - k, 1024u);

            for (j = 0; j < 2 * n; j++) {
                wr_u16(bytes + 2 * j, (u16)out[2 * k + j]);
            }
            fwrite(bytes, 4, n, s_dump);
        }
        s_dumped += elapsed;
        return;
    }
    for (i = 0; i < CHANNELS; i++) {
        if (s_channels[i].id != 0 && !advance(&s_channels[i], elapsed)) {
            s_channels[i].id = 0;
        }
    }
}

int sound_play(resource_id id, int loop, int volume, int pan)
{
    struct channel c;
    const u8 *data;
    u32 size;
    int i;

    if (volume <= SOUND_SILENCE || !s_ready || id == 0) {
        return 0;
    }
    data = resource_try_get(id, &size);
    memset(&c, 0, sizeof(c));
    if (!wave_parse(data, size, &c)) {
        san_log("sound: %08X is not a sound\n", (unsigned)id);
        return 0;
    }
    san_log("sound %08X%s, volume %d, pan %d\n", (unsigned)id, loop ? " looping" : "", volume, pan);
    c.id = id;
    c.loop = loop != 0;
    c.volume = SAN_MIN(volume, 0);
    c.pan = SAN_MIN(SAN_MAX(pan, -10000), 10000);
    set_gains(&c);
    lock();
    for (i = 0; i < CHANNELS; i++) {
        if (s_channels[i].id == 0) {
            s_channels[i] = c;
            break;
        }
    }
    unlock();
    return i < CHANNELS;
}

static struct channel *playing(resource_id id)
{
    int i;

    for (i = 0; i < CHANNELS; i++) {
        if (s_channels[i].id == id && id != 0) {
            return &s_channels[i];
        }
    }
    return NULL;
}

int sound_is_playing(resource_id id)
{
    return playing(id) != NULL;
}

int sound_stop(resource_id id)
{
    struct channel *c = playing(id);

    if (c == NULL) {
        return 0;
    }
    lock();
    c->id = 0;
    unlock();
    return 1;
}

int sound_stop_every(resource_id id)
{
    int n = 0;

    while (sound_stop(id)) {
        n++;
    }
    return n;
}

int sound_stop_all(void)
{
    int i, n = 0;

    lock();
    for (i = 0; i < CHANNELS; i++) {
        if (s_channels[i].id != 0) {
            s_channels[i].id = 0;
            n++;
        }
    }
    unlock();
    return n;
}

int sound_set_volume(resource_id id, int volume)
{
    struct channel *c = playing(id);

    if (c == NULL) {
        return 0;
    }
    lock();
    c->volume = SAN_MIN(SAN_MAX(volume, SOUND_SILENCE), 0);
    set_gains(c);
    unlock();
    return 1;
}

int sound_set_pan(resource_id id, int pan)
{
    struct channel *c = playing(id);

    if (c == NULL) {
        return 0;
    }
    lock();
    c->pan = SAN_MIN(SAN_MAX(pan, -10000), 10000);
    set_gains(c);
    unlock();
    return 1;
}

void sound_forget_pack(int pack)
{
    int i;

    lock();
    for (i = 0; i < CHANNELS; i++) {
        if (s_channels[i].id != 0 && (int)RESOURCE_PACK(s_channels[i].id) == pack) {
            s_channels[i].id = 0;
        }
    }
    if (s_music.id != 0 && (int)RESOURCE_PACK(s_music.id) == pack) {
        s_music.id = 0;
    }
    unlock();
}

/* Whether a channel plays the entry (ids without RESOURCE_HIGH_BIT). */
static int in_use(resource_id id)
{
    int i;

    for (i = 0; i < CHANNELS; i++) {
        if ((s_channels[i].id & ~RESOURCE_HIGH_BIT) == id && s_channels[i].id != 0) {
            return 1;
        }
    }
    return (s_music.id & ~RESOURCE_HIGH_BIT) == id && s_music.id != 0;
}

void sound_release_unused(void)
{
    lock();
    resource_release_unused(PACK_SOUNDS, in_use);
    resource_release_unused(PACK_SPEECH, in_use);
    unlock();
}

int sound_play_music(resource_id id, int volume)
{
    struct channel c;
    const u8 *data;
    u32 size;

    if (!s_ready) {
        return 0;
    }
    if (id == 0) {
        lock();
        s_music.id = 0;
        unlock();
        return 1;
    }
    if (s_music.id == id) {
        if (volume <= 0) {
            sound_set_music_volume(volume);
        }
        return 1;
    }
    data = resource_try_get(id, &size);
    memset(&c, 0, sizeof(c));
    if (!wave_parse(data, size, &c)) {
        san_log("sound: no music %08X\n", (unsigned)id);
        return 0;
    }
    san_log("music %08X\n", (unsigned)id);
    c.id = id;
    c.loop = 1;
    c.volume = volume <= 0 ? SAN_MAX(volume, SOUND_SILENCE) : s_music.volume;
    set_gains(&c);
    lock();
    s_music = c;
    unlock();
    return 1;
}

int sound_set_music_volume(int volume)
{
    if (volume < SOUND_SILENCE || s_music.id == 0) {
        return 0;
    }
    lock();
    s_music.volume = SAN_MIN(volume, 0);
    set_gains(&s_music);
    unlock();
    return 1;
}

int sound_music_volume(void)
{
    return s_music.id != 0 ? s_music.volume : 0;
}

int sound_isqrt(u32 value)
{
    u32 r = 0, bit = 1u << 30;

    while (bit > value) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (value >= r + bit) {
            value -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return (int)r;
}

void sound_stream_open(int rate, int channels, float gain)
{
    s16 *ring = malloc(sizeof(s16) * 2 * STREAM_SIZE);

    sound_stream_close();
    if (ring == NULL || rate <= 0) {
        free(ring);
        return;
    }
    lock();
    memset(&s_stream, 0, sizeof(s_stream));
    s_stream.channels = channels == 2 ? 2 : 1;
    s_stream.step = (u32)(((u64)(u32)rate << 16) / OUTPUT_RATE);
    s_stream.gain = gain;
    s_stream.ring = ring;
    unlock();
}

void sound_stream_push(const s16 *samples, int count)
{
    struct stream *st = &s_stream;
    int frames, i;

    if (st->ring == NULL || !s_output) {
        return;
    }
    frames = count / st->channels;
    lock();
    for (i = 0; i < frames && st->write - st->read < STREAM_SIZE; i++) {
        u32 at = st->write % STREAM_SIZE;

        st->ring[at * 2] = samples[i * st->channels];
        st->ring[at * 2 + 1] = samples[i * st->channels + st->channels - 1];
        st->write++;
    }
    unlock();
}

void sound_stream_close(void)
{
    s16 *ring;

    lock();
    ring = s_stream.ring;
    memset(&s_stream, 0, sizeof(s_stream));
    unlock();
    free(ring);
}
