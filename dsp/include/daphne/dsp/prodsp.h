#ifndef DAPHNE_DSP_PRODSP_H
#define DAPHNE_DSP_PRODSP_H
/*
 * The "prodsp" C ABI, version 1: a processing stage in a shared library that a host adds to its chain
 * (dsp/external.h; MIKU's DSP extensions: MIKU Pro DSP / De-Asspy).
 *
 * A stage library should include this header, so its functions have exactly the types the host calls them
 * through (a function called through a pointer of another type is undefined behaviour, and a sanitizer
 * stops on it). Plain C: C and C++ both include it.
 *
 * The layout of prodsp_config and prodsp_band is fixed: libraries already shipped were built against it.
 * A field is only ever added at the end. The size field is sizeof(prodsp_config) on the host's side, so a
 * newer library reads only the fields the host has (and takes the defaults for the rest).
 *
 * Threads: configure and bypass run on one control thread; process and reset on the audio thread, never
 * allocating or locking; latency and max_gain_db on any thread. configure may take tens of milliseconds
 * (it designs filters, reads an impulse response); the host runs it on a thread of its own.
 */

#ifdef __cplusplus
extern "C" {
#endif

#define PRODSP_ABI_VERSION 1

/* One filter band. type: 0 peak, 1 low shelf, 2 high shelf, 3 low pass, 4 high pass (Q for the shelves
 * too); bands also 5 notch, 6 band-pass, 7 tilt, 8 / 9 low / high pass of slope q dB / octave.
 * ch: 0 left, 1 right, 2 mid, 3 side, 4 both (bands; the linear-phase ones are on both). */
typedef struct prodsp_band {
    int type;
    int ch;
    double freq;
    double gain_db;
    double q;
} prodsp_band;

/* The stage's settings (configure). Pointers are only read during the call. */
typedef struct prodsp_config {
    int size;                          /* sizeof(prodsp_config) on the host's side */
    int n_bands;                       /* minimum-phase bands, on one channel or mid / side */
    const prodsp_band* bands;
    int n_linear;                      /* bands on both channels, as one linear-phase FIR */
    const prodsp_band* linear;
    const char* ir_path;               /* impulse response (.wav, UTF-8); NULL: none */
    double ir_gain_db;
    int comp;                          /* three-band compressor on (1) / off (0) */
    double comp_lo;                    /* crossovers, Hz */
    double comp_hi;
    double comp_attack_ms;
    double comp_release_ms;
    double comp_thr_db[3];             /* low, mid, high */
    double comp_ratio[3];
    double comp_makeup_db[3];
    int auto_preamp;                   /* 1: the stage takes its own largest boost off */
    const float* ir_samples;           /* (Web Audio's fields: unused by a native host) */
    int ir_frames;
    int ir_channels;
    double ir_rate;
    const double* kernel_blob;
    int kernel_bytes;
    double kernel_id;
    int space;                         /* virtual speakers on (1) / off (0) */
    int space_timbre;                  /* 0: the centre keeps the original tone, 1: real loudspeakers' tone */
    const char* hrtf_path;             /* the head (.dahrtf, UTF-8) */
    const unsigned char* hrtf_data;    /* (unused by a native host) */
    int hrtf_bytes;
    double space_angle;                /* each speaker's angle, degrees */
    double space_room;
    double space_amount;
    double space_head;
} prodsp_config;

/* int prodsp_abi(void): PRODSP_ABI_VERSION */
typedef int (*prodsp_abi_fn)(void);
/* void* prodsp_create(double rate, int max_frames): a stage, NULL if it cannot make one */
typedef void* (*prodsp_create_fn)(double rate, int max_frames);
/* void prodsp_destroy(void* stage) */
typedef void (*prodsp_destroy_fn)(void* stage);
/* int prodsp_configure(void* stage, const prodsp_config*, char* err, int err_len): 0 = ok, otherwise the
 * reason in err (control thread) */
typedef int (*prodsp_configure_fn)(void* stage, const prodsp_config* config, char* err, int err_len);
/* void prodsp_bypass(void* stage, int on): the input at the same delay (control thread) */
typedef void (*prodsp_bypass_fn)(void* stage, int on);
/* void prodsp_input_gain(void* stage, double gain): the volume applied before the stage (control thread) */
typedef void (*prodsp_input_gain_fn)(void* stage, double gain);
/* void prodsp_process(void* stage, double* stereo_interleaved, int frames): in place (audio thread) */
typedef void (*prodsp_process_fn)(void* stage, double* stereo_interleaved, int frames);
/* void prodsp_reset(void* stage) (audio thread) */
typedef void (*prodsp_reset_fn)(void* stage);
/* int prodsp_latency(const void* stage): frames; may grow while playing (any thread) */
typedef int (*prodsp_latency_fn)(const void* stage);
/* double prodsp_max_gain_db(const void* stage): the largest gain it applies, dB (any thread) */
typedef double (*prodsp_max_gain_db_fn)(const void* stage);

#ifdef __cplusplus
}
#endif

#endif /* DAPHNE_DSP_PRODSP_H */
