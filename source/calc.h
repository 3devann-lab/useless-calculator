#pragma once
#include <stdbool.h>

typedef struct {
	char text[64];
	double value;
	bool isNan;
} CalcResult;

// op: 0 +, 1 -, 2 x, 3 /, 4 ^
CalcResult calcRun(int a1, int a2, int op, int b1, int b2);
