/* SPDX-License-Identifier: MIT
 * Local launcher audition. Input is a single bounded clip from the active
 * asset set. Nothing is extracted to disk or sent to the game. */
#define SDL_MAIN_HANDLED
#define OV_EXCLUDE_STATIC_CALLBACKS
#include <SDL.h>
#include <vorbis/vorbisfile.h>
#include <string.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef struct { const unsigned char *data; size_t size; } Clip;
static SDL_AudioDeviceID output;
static int started;

static size_t read_clip(void *dst, size_t unit, size_t count, void *ctx) {
    Clip *c = (Clip *)ctx;
    if (!unit) return 0;
    if (count > c->size / unit) count = c->size / unit;
    memcpy(dst, c->data, count * unit);
    c->data += count * unit;
    c->size -= count * unit;
    return count;
}

/* One device per open editor. Stop is cheap, shutdown releases SDL.
 * All calls, including the warm-up, run on one serial audio worker. */
API void ova_stop_sound(void) {
    if (output) SDL_ClearQueuedAudio(output);
}

API void ova_close_sound(void) {
    if (output) SDL_CloseAudioDevice(output);
    if (started) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    output = 0;
    started = 0;
}

API int ova_sound_busy(void) {
    return output && SDL_GetQueuedAudioSize(output) > 0;
}

API int ova_ready_sound(void) {
    if (output) return 1;
    if (!started && SDL_InitSubSystem(SDL_INIT_AUDIO)) return 0;
    started = 1;
    SDL_AudioSpec spec = {0};
    spec.freq = 48000;
    spec.format = AUDIO_S16SYS;
    spec.channels = 2;
    spec.samples = 512;
    output = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    return output != 0;
}

static int queue_pcm(SDL_AudioSpec *spec, const Uint8 *pcm, Uint32 size) {
    if (spec->freq < 8000 || spec->freq > 96000 ||
        spec->channels < 1 || spec->channels > 2 || !size) return 0;
    if (size > 5u * spec->freq * spec->channels * (SDL_AUDIO_BITSIZE(spec->format) / 8u)) return 0;
    SDL_AudioStream *stream = SDL_NewAudioStream(spec->format, spec->channels, spec->freq,
                                                  AUDIO_S16SYS, 2, 48000);
    if (!stream) return 0;
    int ok = 0;
    if (!SDL_AudioStreamPut(stream, pcm, (int)size) && !SDL_AudioStreamFlush(stream)) {
        int total = SDL_AudioStreamAvailable(stream);
        if (total > 0 && total <= 6*48000*4) {
            Sint16 *samples = SDL_malloc(total);
            if (samples && SDL_AudioStreamGet(stream, samples, total) == total) {
                for (int i = 0; i < total / 2; ++i) samples[i] /= 3;
                ok = SDL_QueueAudio(output, samples, total) == 0;
                if (ok) SDL_PauseAudioDevice(output, 0);
            }
            SDL_free(samples);
        }
    }
    SDL_FreeAudioStream(stream);
    return ok;
}

static int play_vorbis(const Uint8 *data, int length) {
    Clip clip = {data, (size_t)length};
    OggVorbis_File file;
    ov_callbacks io = {read_clip, NULL, NULL, NULL};
    int ok = 0;
    if (ov_open_callbacks(&clip, &file, NULL, 0, io) < 0) return 0;
    vorbis_info *info = ov_info(&file, -1);
    if (info && info->channels >= 1 && info->channels <= 2 && info->rate >= 8000 && info->rate <= 96000) {
        SDL_AudioSpec spec = {0};
        spec.freq = (int)info->rate;
        spec.channels = (Uint8)info->channels;
        spec.format = AUDIO_S16LSB;
        int used = 0, stream = 0, limit = 5 * 2 * spec.channels * spec.freq;
        Uint8 *pcm = SDL_malloc(limit);
        if (pcm) {
            while (used < limit) {
                long n = ov_read(&file, (char *)pcm + used, limit - used, 0, 2, 1, &stream);
                if (n < 0 || stream != 0) { used = 0; break; }
                if (!n) break;
                used += (int)n;
            }
            ok = queue_pcm(&spec, pcm, used);
            SDL_free(pcm);
        }
    }
    ov_clear(&file);
    return ok;
}

API int ova_play_sound(const Uint8 *data, int length) {
    ova_stop_sound();
    if (!data || length < 12 || length > 8 * 1024 * 1024) return 0;
    if (!ova_ready_sound()) return 0;
    int ok = 0;
    if (!memcmp(data, "OggS", 4)) {
        ok = play_vorbis(data, length);
    } else if (!memcmp(data, "RIFF", 4) && !memcmp(data+8, "WAVE", 4)) {
        SDL_AudioSpec spec;
        Uint8 *pcm = NULL;
        Uint32 size = 0;
        SDL_RWops *src = SDL_RWFromConstMem(data, length);
        if (src && SDL_LoadWAV_RW(src, 1, &spec, &pcm, &size)) {
            ok = queue_pcm(&spec, pcm, size);
            SDL_FreeWAV(pcm);
        }
    }
    if (!ok) ova_close_sound();
    return ok;
}
