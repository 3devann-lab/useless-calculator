#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "calc.h"

// mimics x86 float to int casts, as on the windows build
static int64_t castInt64(double v)
{
	if (isnan(v) || v >= 9223372036854775808.0 || v < -9223372036854775808.0)
		return INT64_MIN;
	return (int64_t)v;
}

static int castInt32(double v)
{
	if (isnan(v) || v >= 2147483648.0 || v < -2147483648.0)
		return INT32_MIN;
	return (int)v;
}

static int stepDecimals(double step)
{
	static const double sd[10] = {
		0.9999, 0.09999, 0.009999, 0.0009999, 0.00009999,
		0.000009999, 0.0000009999, 0.00000009999, 0.000000009999, 0.0000000009999
	};
	double a = fabs(step);
	double decs = a - (double)castInt32(a);
	for (int i = 0; i < 10; i++)
		if (decs >= sd[i])
			return i;
	return 0;
}

static void numReal(double v, char *out, size_t n)
{
	int decimals = 14;
	double a = fabs(v);
	if (a > 10)
		decimals -= (int)floor(log10(a));
	if (decimals < 0)
		decimals = 0;
	snprintf(out, n, "%.*f", decimals, v);
	if (strchr(out, '.')) {
		size_t len = strlen(out);
		while (len > 0 && out[len - 1] == '0')
			out[--len] = 0;
		if (len > 0 && out[len - 1] == '.')
			out[--len] = 0;
	}
}

CalcResult calcRun(int a1, int a2, int op, int b1, int b2)
{
	CalcResult r;
	memset(&r, 0, sizeof(r));

	double x = a1 * 10 + a2;
	double y = b1 * 10 + b2;
	double v = 0;
	switch (op) {
	case 0: v = x + y; break;
	case 1: v = x - y; break;
	case 2: v = x * y; break;
	case 3: v = x / y; break;
	case 4: v = pow(x, y); break;
	}
	if (a1 == 0 && a2 == 9 && b1 == 1 && b2 == 0 && op == 0)
		v = 21;

	r.value = v;
	r.isNan = isnan(v) || v == INFINITY;
	if (r.isNan)
		snprintf(r.text, sizeof(r.text), "IDK");
	else if (stepDecimals(v) == 0)
		snprintf(r.text, sizeof(r.text), "%lld", (long long)castInt64(v));
	else
		numReal(v, r.text, sizeof(r.text));
	return r;
}
