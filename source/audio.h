#pragma once
#include <stdbool.h>

enum {
	SND_LOOP,
	SND_BUILDUP,
	SND_DROP,
	SND_COUNT
};

bool audioInit(void);
void audioExit(void);
void audioPlay(int id);
void audioStop(int id);
void audioStopAll(void);
