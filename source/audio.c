#include <3ds.h>
#include <mpg123.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "audio.h"

#define NUM_BUFS        3
#define SAMPLES_PER_BUF 4096
#define CHANNELS        2

typedef struct {
	const char *path;
	bool loop;
	int ch;
	mpg123_handle *mh;
	long rate;
	ndspWaveBuf bufs[NUM_BUFS];
	s16 *data;
	volatile bool active;
	bool eof;
} Stream;

static Stream streams[SND_COUNT] = {
	[SND_LOOP]    = { "romfs:/audio/loop.mp3",    true,  0 },
	[SND_BUILDUP] = { "romfs:/audio/buildup.mp3", false, 1 },
	[SND_DROP]    = { "romfs:/audio/drop.mp3",    true,  2 },
};

static Thread thread;
static LightEvent event;
static LightLock lock;
static volatile bool quit;
static bool ready;

static void callback(void *arg)
{
	(void)arg;
	if (!quit)
		LightEvent_Signal(&event);
}

static bool fillBuf(Stream *s, ndspWaveBuf *wb)
{
	size_t want = SAMPLES_PER_BUF * CHANNELS * sizeof(s16);
	size_t got = 0;
	int tries = 0;

	while (got < want && !s->eof) {
		size_t done = 0;
		int err = mpg123_read(s->mh, (unsigned char *)wb->data_pcm16 + got, want - got, &done);
		got += done;
		if (err == MPG123_DONE || (err != MPG123_OK && err != MPG123_NEW_FORMAT && done == 0)) {
			if (s->loop && tries++ < 2)
				mpg123_seek(s->mh, 0, SEEK_SET);
			else
				s->eof = true;
		}
	}

	if (got == 0)
		return false;

	wb->nsamples = got / (CHANNELS * sizeof(s16));
	DSP_FlushDataCache(wb->data_pcm16, got);
	ndspChnWaveBufAdd(s->ch, wb);
	return true;
}

static void audioThread(void *arg)
{
	(void)arg;
	while (!quit) {
		LightLock_Lock(&lock);
		for (int i = 0; i < SND_COUNT; i++) {
			Stream *s = &streams[i];
			if (!s->active || !s->mh)
				continue;
			bool anyQueued = false;
			for (int b = 0; b < NUM_BUFS; b++) {
				ndspWaveBuf *wb = &s->bufs[b];
				if (wb->status == NDSP_WBUF_DONE || wb->status == NDSP_WBUF_FREE) {
					if (!s->eof)
						fillBuf(s, wb);
				}
				if (wb->status == NDSP_WBUF_QUEUED || wb->status == NDSP_WBUF_PLAYING)
					anyQueued = true;
			}
			if (s->eof && !anyQueued)
				s->active = false;
		}
		LightLock_Unlock(&lock);
		LightEvent_Wait(&event);
	}
}

bool audioInit(void)
{
	if (R_FAILED(ndspInit()))
		return false;

	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	mpg123_init();
	LightEvent_Init(&event, RESET_ONESHOT);
	LightLock_Init(&lock);

	for (int i = 0; i < SND_COUNT; i++) {
		Stream *s = &streams[i];
		int err;
		int channels, enc;
		s->mh = mpg123_new(NULL, &err);
		if (!s->mh)
			continue;
		mpg123_param(s->mh, MPG123_FLAGS, MPG123_FORCE_STEREO | MPG123_QUIET, 0);
		if (mpg123_open(s->mh, s->path) != MPG123_OK) {
			mpg123_delete(s->mh);
			s->mh = NULL;
			continue;
		}
		mpg123_getformat(s->mh, &s->rate, &channels, &enc);
		mpg123_format_none(s->mh);
		mpg123_format(s->mh, s->rate, MPG123_STEREO, MPG123_ENC_SIGNED_16);

		s->data = linearAlloc(NUM_BUFS * SAMPLES_PER_BUF * CHANNELS * sizeof(s16));
		memset(s->bufs, 0, sizeof(s->bufs));
		for (int b = 0; b < NUM_BUFS; b++) {
			s->bufs[b].data_pcm16 = s->data + b * SAMPLES_PER_BUF * CHANNELS;
			s->bufs[b].status = NDSP_WBUF_DONE;
		}

		ndspChnReset(s->ch);
		ndspChnSetInterp(s->ch, NDSP_INTERP_POLYPHASE);
		ndspChnSetRate(s->ch, (float)s->rate);
		ndspChnSetFormat(s->ch, NDSP_FORMAT_STEREO_PCM16);
	}

	ndspSetCallback(callback, NULL);

	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	prio -= 1;
	if (prio < 0x18) prio = 0x18;
	if (prio > 0x3F) prio = 0x3F;

	quit = false;
	thread = threadCreate(audioThread, NULL, 32 * 1024, prio, -1, false);
	ready = thread != NULL;
	return ready;
}

void audioExit(void)
{
	if (!ready)
		return;
	quit = true;
	LightEvent_Signal(&event);
	threadJoin(thread, U64_MAX);
	threadFree(thread);

	for (int i = 0; i < SND_COUNT; i++) {
		Stream *s = &streams[i];
		ndspChnReset(s->ch);
		if (s->mh) {
			mpg123_close(s->mh);
			mpg123_delete(s->mh);
		}
		if (s->data)
			linearFree(s->data);
	}
	ndspExit();
	ready = false;
}

static void stopLocked(Stream *s)
{
	ndspChnWaveBufClear(s->ch);
	for (int b = 0; b < NUM_BUFS; b++)
		s->bufs[b].status = NDSP_WBUF_DONE;
	s->active = false;
}

void audioPlay(int id)
{
	if (!ready || id < 0 || id >= SND_COUNT || !streams[id].mh)
		return;
	Stream *s = &streams[id];
	LightLock_Lock(&lock);
	stopLocked(s);
	mpg123_seek(s->mh, 0, SEEK_SET);
	s->eof = false;
	s->active = true;
	LightLock_Unlock(&lock);
	LightEvent_Signal(&event);
}

void audioStop(int id)
{
	if (!ready || id < 0 || id >= SND_COUNT)
		return;
	LightLock_Lock(&lock);
	stopLocked(&streams[id]);
	LightLock_Unlock(&lock);
}

void audioStopAll(void)
{
	for (int i = 0; i < SND_COUNT; i++)
		audioStop(i);
}
