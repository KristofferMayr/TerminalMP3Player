#include "audio/player.h"

#include <fcntl.h>
#include <portaudio.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>

#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#include "minimp3_ex.h"

#define OUTPUT_LATENCY 0.1 // Sekunden, mit weniger ruckelt es unter PipeWire

// zwei Decoder: einer spielt, im anderen wartet der naechste Song
static mp3dec_ex_t decoders[2];
static int file_open[2] = {0, 0};
static PaStream *stream = NULL;
static player_state state = PLAYER_STOPPED;

// werden auch im Audio-Thread benutzt, deshalb atomic
static atomic_int current = 0;      // welcher Decoder gerade spielt
static atomic_int next_ready = 0;   // im anderen Decoder ist ein Song vorgeladen
static atomic_int song_changed = 0; // Callback ist zum vorgeladenen Song gewechselt
static atomic_ullong position = 0;  // in Samples
static atomic_int volume = 100;     // 0 - 100

/* PortAudio ruft das auf, wenn neue Samples gebraucht werden */
static int audio_callback(const void *input, void *output, unsigned long frames,
                          const PaStreamCallbackTimeInfo *time_info,
                          PaStreamCallbackFlags flags, void *user_data) {
    (void)input;
    (void)time_info;
    (void)flags;
    (void)user_data;

    mp3d_sample_t *out = output;
    mp3dec_ex_t *dec = &decoders[current];
    size_t wanted = frames * dec->info.channels;
    size_t got = mp3dec_ex_read(dec, out, wanted);

    // Song aus -> direkt mit dem naechsten weitermachen, falls vorgeladen
    if (got < wanted && atomic_exchange(&next_ready, 0)) {
        current = 1 - current;
        song_changed = 1;
        dec = &decoders[current];
        got += mp3dec_ex_read(dec, out + got, wanted - got);
    }

    int vol = volume;
    for (size_t i = 0; i < got; i++)
        out[i] = out[i] * vol / 100;

    // Rest mit Stille fuellen
    memset(out + got, 0, (wanted - got) * sizeof(mp3d_sample_t));
    position = dec->cur_sample;

    if (got < wanted)
        return paComplete; // Song zu Ende
    return paContinue;
}

/* PortAudio starten, die ALSA Warnungen dabei nach /dev/null */
int player_init(void) {
    int saved_stderr = dup(STDERR_FILENO);
    int devnull = open("/dev/null", O_WRONLY);
    dup2(devnull, STDERR_FILENO);
    close(devnull);

    PaError err = Pa_Initialize();

    dup2(saved_stderr, STDERR_FILENO);
    close(saved_stderr);

    if (err != paNoError)
        return -1;
    return 0;
}

/* einen der beiden Decoder schliessen */
static void close_decoder(int i) {
    if (file_open[i]) {
        mp3dec_ex_close(&decoders[i]);
        file_open[i] = 0;
    }
}

/* mp3 in Decoder i oeffnen, -1 wenn es keine echte mp3 ist */
static int open_decoder(int i, const char *path) {
    if (mp3dec_ex_open(&decoders[i], path, MP3D_SEEK_TO_SAMPLE) != 0)
        return -1;
    file_open[i] = 1;

    // kein einziger mp3 frame gefunden
    if (decoders[i].samples == 0) {
        close_decoder(i);
        return -1;
    }
    return 0;
}

/* aktuellen Stream und beide Dateien schliessen */
static void close_song(void) {
    if (stream != NULL) {
        Pa_AbortStream(stream);
        Pa_CloseStream(stream);
        stream = NULL;
    }
    close_decoder(0);
    close_decoder(1);
    current = 0;
    next_ready = 0;
    song_changed = 0;
    state = PLAYER_STOPPED;
    position = 0;
}

/* beim Beenden aufrufen */
void player_close(void) {
    close_song();
    Pa_Terminate();
}

/* Datei laden und von vorne abspielen, -1 bei Fehler */
int player_play(const char *path) {
    close_song();

    if (open_decoder(0, path) != 0)
        return -1;

    PaStreamParameters params;
    params.device = Pa_GetDefaultOutputDevice();
    params.channelCount = decoders[0].info.channels;
    params.sampleFormat = paInt16;
    params.suggestedLatency = OUTPUT_LATENCY;
    params.hostApiSpecificStreamInfo = NULL;

    if (params.device == paNoDevice) {
        close_song();
        return -1;
    }

    PaError err = Pa_OpenStream(&stream, NULL, &params, decoders[0].info.hz,
                                paFramesPerBufferUnspecified, paNoFlag, audio_callback, NULL);
    if (err != paNoError) {
        stream = NULL;
        close_song();
        return -1;
    }

    if (Pa_StartStream(stream) != paNoError) {
        close_song();
        return -1;
    }

    state = PLAYER_PLAYING;
    return 0;
}

/* Song ganz entladen, z.B. wenn die Datei geloescht wurde */
void player_unload(void) {
    close_song();
}

/* vorgeladenen Song wieder verwerfen */
void player_clear_next(void) {
    // exchange, damit der Callback ihn nicht gleichzeitig uebernimmt
    if (atomic_exchange(&next_ready, 0))
        close_decoder(1 - current);
}

/* naechsten Song vorladen, damit er ohne Pause anschliesst
   -1 wenn das nicht geht (Fehler oder andere Samplerate/Kanaele) */
int player_set_next(const char *path) {
    player_clear_next();

    // Wechsel noch nicht von player_update verarbeitet, alter Decoder noch offen
    if (stream == NULL || song_changed)
        return -1;

    int cur = current;
    int other = 1 - cur;
    if (open_decoder(other, path) != 0)
        return -1;

    // der Stream laeuft mit dem Format vom aktuellen Song weiter
    if (decoders[other].info.hz != decoders[cur].info.hz ||
        decoders[other].info.channels != decoders[cur].info.channels) {
        close_decoder(other);
        return -1;
    }

    next_ready = 1;
    return 0;
}

/* Pause / weiter, nach Stopp wieder von vorne */
void player_toggle_pause(void) {
    if (stream == NULL)
        return;

    if (state == PLAYER_PLAYING) {
        // StopStream spielt den Puffer noch fertig, Position bleibt also genau
        Pa_StopStream(stream);
        state = PLAYER_PAUSED;
    } else {
        Pa_StartStream(stream);
        state = PLAYER_PLAYING;
    }
}

/* sofort anhalten, zurueck auf 0:00 */
void player_stop(void) {
    if (stream == NULL)
        return;

    Pa_AbortStream(stream);
    mp3dec_ex_seek(&decoders[current], 0);
    state = PLAYER_STOPPED;
    position = 0;
}

/* regelmaessig aufrufen, merkt Songwechsel und Songende */
player_event player_update(void) {
    if (song_changed) {
        close_decoder(1 - current); // der alte Song
        song_changed = 0;
        return PLAYER_EVENT_NEXT;
    }

    if (state == PLAYER_PLAYING && Pa_IsStreamActive(stream) == 0) {
        Pa_StopStream(stream);
        mp3dec_ex_seek(&decoders[current], 0);
        state = PLAYER_STOPPED;
        position = 0;
        return PLAYER_EVENT_END;
    }
    return PLAYER_EVENT_NONE;
}

/* um seconds vor (+) oder zurueck (-) spulen, nicht ueber Anfang/Ende hinaus */
void player_seek(double seconds) {
    if (state == PLAYER_STOPPED)
        return;

    // waehrend dem Abspielen darf der Callback nicht gleichzeitig lesen
    if (state == PLAYER_PLAYING)
        Pa_AbortStream(stream);

    // in Frames rechnen, ein Frame = ein Sample pro Kanal
    mp3dec_ex_t *dec = &decoders[current];
    long long frame = (long long)((player_get_position() + seconds) * dec->info.hz);
    long long last_frame = dec->samples / dec->info.channels;
    if (frame < 0)
        frame = 0;
    if (frame > last_frame)
        frame = last_frame;

    mp3dec_ex_seek(dec, frame * dec->info.channels);
    position = frame * dec->info.channels;

    if (state == PLAYER_PLAYING)
        Pa_StartStream(stream);
}

/* Lautstaerke 0 - 100 */
void player_set_volume(int new_volume) {
    if (new_volume < 0)
        new_volume = 0;
    if (new_volume > 100)
        new_volume = 100;
    volume = new_volume;
}

/* aktueller Zustand */
player_state player_get_state(void) {
    return state;
}

/* aktuelle Lautstaerke */
int player_get_volume(void) {
    return volume;
}

/* Position in Sekunden */
double player_get_position(void) {
    mp3dec_ex_t *dec = &decoders[current];
    if (!file_open[current])
        return 0;
    return (double)position / dec->info.hz / dec->info.channels;
}

/* Laenge vom Song in Sekunden */
double player_get_duration(void) {
    mp3dec_ex_t *dec = &decoders[current];
    if (!file_open[current])
        return 0;
    return (double)dec->samples / dec->info.hz / dec->info.channels;
}
