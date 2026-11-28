#ifndef XTREME_SELECTOR_AUDIO_H
#define XTREME_SELECTOR_AUDIO_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

struct mCore;

enum { XTREME_MUSIC_RATE = 32768, XTREME_MUSIC_FADE = 1147 };

struct XtremeMusicCapture {
	struct mCore* core;
	FILE* output;
	unsigned samples;
	unsigned peak;
	int32_t dc[2];
	int16_t leadIn[XTREME_MUSIC_FADE][2];
};

enum XtremeMusicResult { XTREME_MUSIC_CAPTURING, XTREME_MUSIC_COMPLETE, XTREME_MUSIC_ERROR };

bool xtremeMusicStart(struct XtremeMusicCapture*, const char* romPath, FILE* output);
enum XtremeMusicResult xtremeMusicFrame(struct XtremeMusicCapture*);
void xtremeMusicStop(struct XtremeMusicCapture*);

#endif
