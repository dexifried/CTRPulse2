#pragma once
#include "wave.h"
#include "infrared.h"

enum { LABEL_BYTES=48, MAX_FRAMES=5, FIRST_ONLY=255 };
typedef struct {
    char name[LABEL_BYTES];
    bool raw;
    InfraredMessage msg;
    Wave wave;
    uint32_t tail_us;  /* Optional recorded silence after a raw signal. */
    uint32_t duty_ppm; /* Metadata. Optical drive is always bounded locally. */
} Signal;

const char *codec_render(const Signal *key, Wave *out, unsigned frames, bool toggle);
bool codec_identify(const Wave *wave, InfraredMessage *msg);
bool codec_valid(const InfraredMessage *msg);
bool codec_toggle(InfraredProtocol p);
unsigned codec_frames(const Signal *key, unsigned requested);
bool codec_same(const InfraredMessage *a, const InfraredMessage *b);
