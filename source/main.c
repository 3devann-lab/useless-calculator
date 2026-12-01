// awesome calculator 3DS port
// original app by deaen: https://github.com/ddeaen/AwesomeCalculator (LGPL-2.1)

#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "audio.h"
#include "calc.h"
#include "sprites.h"

#define TOP_W 400.0f
#define BOT_W 320.0f
#define SCR_H 240.0f
#define TOP_S (400.0f / 600.0f)
#define BOT_S (320.0f / 600.0f)
#define PI_F 3.14159265f

#define FADE_TIME   1.78f
#define FREEZE_TIME 2.0f

typedef enum { ST_MAIN, ST_CALC, ST_FREEZE, ST_RESULT } State;

enum { F_SETTINGS, F_N1A, F_N1B, F_OP, F_N2A, F_N2B, F_ANSWER, F_COUNT };
enum { C_SONG, C_DEAEN, C_CLOSE, C_COUNT };

typedef struct { float x, y, w, h; } Rect;

static C3D_RenderTarget *top, *bot;
static C2D_SpriteSheet sheet;
static C2D_Font font, fontPx;
static C2D_TextBuf staticBuf, dynBuf;

static float now;
static State state;
static float stateTime;

static int values[5];
static int focus = F_N1A;
static int lastRowFocus = F_N1A;
static int popupField = -1;
static int popupHover;

static bool creditsOpen;
static int creditsFocus = C_SONG;

static float shakeX, shakeY, shakeStrength;
static bool showCantaloupe;
static bool calcFreeze;
static char resultStr[64];

static int pressedCtl = -1;
static float toastTime = -10.0f;
static const char *toastText = "";

static const Rect fieldRects[5] = {
	{   6, 88, 50, 36 },
	{  60, 88, 50, 36 },
	{ 135, 88, 50, 36 },
	{ 210, 88, 50, 36 },
	{ 264, 88, 50, 36 },
};
static const Rect settingsRect = { 4, 4, 30, 30 };
static const Rect answerRect   = { 31, 184, 240, 42 };
static const Rect backRect     = { 4, 4, 30, 30 };

static const Rect winFrame = { 4, 8, 312, 204 };
static const Rect winBody  = { 10, 32, 300, 174 };
static const Rect winClose = { 291, 11, 18, 19 };
static const Rect songRect  = { 22, 150, 196, 28 };
static const Rect deaenRect = { 128, 50, 80, 38 };

static const char *opNames[5] = { "+", "-", "\xC3\x97", "/", "^" };
static const char *digitNames[10] = { "0","1","2","3","4","5","6","7","8","9" };

static C2D_Text tDigits[10], tOps[5], tAnswer, tHint[3], tCreditLine[2], tDeaen, tSong;
static C2D_Text tWinTitle, tPortCredit, tTitle[2][12];
static int titleLen[2];

static u32 rgba(float r, float g, float b, float a)
{
	return C2D_Color32f(r, g, b, a);
}

static bool inRect(const Rect *r, float x, float y)
{
	return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static void hsv2rgb(float h, float s, float v, float *r, float *g, float *b)
{
	h = h - floorf(h);
	float c = v * s;
	float hp = h * 6.0f;
	float x = c * (1.0f - fabsf(fmodf(hp, 2.0f) - 1.0f));
	float rr = 0, gg = 0, bb = 0;
	if (hp < 1)      { rr = c; gg = x; }
	else if (hp < 2) { rr = x; gg = c; }
	else if (hp < 3) { gg = c; bb = x; }
	else if (hp < 4) { gg = x; bb = c; }
	else if (hp < 5) { rr = x; bb = c; }
	else             { rr = c; bb = x; }
	float m = v - c;
	*r = rr + m; *g = gg + m; *b = bb + m;
}

// rainbow shader from the original, sampled on a virtual canvas
static u32 bgColor(float u, float v, float strength, bool blackBase)
{
	const float ang = 122.637f * PI_F / 180.0f;
	float hue = u * cosf(ang) - v * sinf(ang);
	float tt = now * 0.3f;
	hue = hue + (tt - floorf(tt));
	float r, g, b;
	hsv2rgb(hue, 1.0f, 1.0f, &r, &g, &b);

	float base = 0.0f;
	if (!blackBase) {
		float t = (u + v) * 0.5f / 0.93038f;
		if (t > 1.0f) t = 1.0f;
		if (t < 0.0f) t = 0.0f;
		base = 1.0f - 0.49f * t;
	}
	return rgba(base + (r - base) * strength, base + (g - base) * strength, base + (b - base) * strength, 1.0f);
}

static void drawRainbow(float x, float y, float w, float h, float vx, float vy, float vw, float vh, float strength, bool blackBase)
{
	const float cell = 16.0f;
	for (float cy = 0; cy < h; cy += cell) {
		float ch = fminf(cell, h - cy);
		for (float cx = 0; cx < w; cx += cell) {
			float cw = fminf(cell, w - cx);
			float u0 = (vx + cx) / vw, u1 = (vx + cx + cw) / vw;
			float v0 = (vy + cy) / vh, v1 = (vy + cy + ch) / vh;
			C2D_DrawRectangle(x + cx, y + cy, 0.5f, cw, ch,
				bgColor(u0, v0, strength, blackBase), bgColor(u1, v0, strength, blackBase),
				bgColor(u0, v1, strength, blackBase), bgColor(u1, v1, strength, blackBase));
		}
	}
}

static void fillRoundRect(float x, float y, float w, float h, float r, u32 c)
{
	if (r * 2 > w) r = w / 2;
	if (r * 2 > h) r = h / 2;
	C2D_DrawRectSolid(x + r, y, 0.5f, w - 2 * r, h, c);
	C2D_DrawRectSolid(x, y + r, 0.5f, r, h - 2 * r, c);
	C2D_DrawRectSolid(x + w - r, y + r, 0.5f, r, h - 2 * r, c);

	const int seg = 4;
	const float cxs[4] = { x + r, x + w - r, x + w - r, x + r };
	const float cys[4] = { y + r, y + r, y + h - r, y + h - r };
	for (int k = 0; k < 4; k++) {
		float a0 = PI_F + k * PI_F / 2;
		for (int i = 0; i < seg; i++) {
			float a = a0 + i * (PI_F / 2) / seg;
			float b = a0 + (i + 1) * (PI_F / 2) / seg;
			C2D_DrawTriangle(cxs[k], cys[k], c,
				cxs[k] + cosf(a) * r, cys[k] + sinf(a) * r, c,
				cxs[k] + cosf(b) * r, cys[k] + sinf(b) * r, c, 0.5f);
		}
	}
}

static void strokeRoundRect(float x, float y, float w, float h, float r, float t, u32 c)
{
	if (r * 2 > w) r = w / 2;
	if (r * 2 > h) r = h / 2;
	if (r < t) r = t;
	C2D_DrawRectSolid(x + r, y, 0.5f, w - 2 * r, t, c);
	C2D_DrawRectSolid(x + r, y + h - t, 0.5f, w - 2 * r, t, c);
	C2D_DrawRectSolid(x, y + r, 0.5f, t, h - 2 * r, c);
	C2D_DrawRectSolid(x + w - t, y + r, 0.5f, t, h - 2 * r, c);

	const int seg = 4;
	const float cxs[4] = { x + r, x + w - r, x + w - r, x + r };
	const float cys[4] = { y + r, y + r, y + h - r, y + h - r };
	float ri = r - t;
	for (int k = 0; k < 4; k++) {
		float a0 = PI_F + k * PI_F / 2;
		for (int i = 0; i < seg; i++) {
			float a = a0 + i * (PI_F / 2) / seg;
			float b = a0 + (i + 1) * (PI_F / 2) / seg;
			float ox0 = cxs[k] + cosf(a) * r, oy0 = cys[k] + sinf(a) * r;
			float ox1 = cxs[k] + cosf(b) * r, oy1 = cys[k] + sinf(b) * r;
			float ix0 = cxs[k] + cosf(a) * ri, iy0 = cys[k] + sinf(a) * ri;
			float ix1 = cxs[k] + cosf(b) * ri, iy1 = cys[k] + sinf(b) * ri;
			C2D_DrawTriangle(ox0, oy0, c, ox1, oy1, c, ix0, iy0, c, 0.5f);
			C2D_DrawTriangle(ix0, iy0, c, ox1, oy1, c, ix1, iy1, c, 0.5f);
		}
	}
}

// main theme button
static void drawButtonBox(const Rect *r, bool focused, bool pressed)
{
	fillRoundRect(r->x, r->y + 2, r->w, r->h, 4, rgba(0, 0, 0, 0.2f));
	fillRoundRect(r->x, r->y, r->w, r->h, 4, pressed ? rgba(0, 0, 0, 0.7f) : rgba(0, 0, 0, 0.47f));
	strokeRoundRect(r->x, r->y, r->w, r->h, 4, 2, rgba(1, 1, 1, 0.47f));
	if (focused && !pressed) {
		fillRoundRect(r->x, r->y, r->w, r->h, 4, rgba(0.247f, 0.247f, 0.247f, 0.47f));
		strokeRoundRect(r->x, r->y, r->w, r->h, 4, 2, rgba(1, 1, 1, 0.6f));
	}
}

// back button theme
static void drawQuickBox(const Rect *r, bool focused, bool pressed)
{
	u32 bg = pressed ? rgba(0, 0, 0, 0.38f) : focused ? rgba(0.898f, 0.898f, 0.898f, 1) : rgba(1, 1, 1, 0);
	fillRoundRect(r->x, r->y, r->w, r->h, 3, bg);
	strokeRoundRect(r->x, r->y, r->w, r->h, 3, 1.5f, rgba(0, 0, 0, 1));
}

static float fontScale(C2D_Font f, float px)
{
	FINF_s *info = C2D_FontGetInfo(f);
	return px * 1.5f / (float)info->lineFeed;
}

static void textSize(const C2D_Text *t, float sc, float *w, float *h)
{
	C2D_TextGetDimensions(t, sc, sc, w, h);
}

static void drawText(const C2D_Text *t, float x, float y, float sc, u32 col)
{
	C2D_DrawText(t, C2D_WithColor, x, y, 0.5f, sc, sc, col);
}

static void drawTextOutlined(const C2D_Text *t, float x, float y, float sc, u32 col, float r, int dirs)
{
	if (r > 0) {
		for (int i = 0; i < dirs; i++) {
			float a = i * 2 * PI_F / dirs;
			drawText(t, x + cosf(a) * r, y + sinf(a) * r, sc, rgba(0, 0, 0, 1));
		}
	}
	drawText(t, x, y, sc, col);
}

static void drawTextCentered(const C2D_Text *t, float cx, float cy, float sc, u32 col, float outline)
{
	float w, h;
	textSize(t, sc, &w, &h);
	drawTextOutlined(t, cx - w / 2, cy - h * 0.6f, sc, col, outline, 8);
}

static C2D_Image spr(int idx)
{
	return C2D_SpriteSheetGetImage(sheet, idx);
}

static void drawSprite(int idx, float x, float y, float sc)
{
	C2D_DrawImageAt(spr(idx), x, y, 0.5f, NULL, sc, sc);
}

static void drawSpriteCentered(int idx, float cx, float cy, float sc)
{
	C2D_Image img = spr(idx);
	drawSprite(idx, cx - img.subtex->width * sc / 2, cy - img.subtex->height * sc / 2, sc);
}

static void parse(C2D_Text *t, C2D_Font f, const char *s)
{
	C2D_TextFontParse(t, f, staticBuf, s);
	C2D_TextOptimize(t);
}

static void initTexts(void)
{
	for (int i = 0; i < 10; i++) parse(&tDigits[i], font, digitNames[i]);
	for (int i = 0; i < 5; i++)  parse(&tOps[i], font, opNames[i]);
	parse(&tAnswer, font, "answer");
	parse(&tHint[0], font, "first number");
	parse(&tHint[1], font, "operator");
	parse(&tHint[2], font, "2nd number");
	parse(&tCreditLine[0], font, "- app by");
	parse(&tCreditLine[1], font, "- made with godot");
	parse(&tDeaen, font, "deaen");
	parse(&tSong, font, "song:  DEAF KEV - Invincible");
	parse(&tWinTitle, font, "credits.exe");
	parse(&tPortCredit, font, "unofficial 3DS port - original app by deaen");

	const char *lines[2] = { "Awesome", "Calculator" };
	for (int l = 0; l < 2; l++) {
		titleLen[l] = strlen(lines[l]);
		for (int i = 0; i < titleLen[l]; i++) {
			char buf[2] = { lines[l][i], 0 };
			parse(&tTitle[l][i], font, buf);
		}
	}
}

static void showToast(const char *s)
{
	toastText = s;
	toastTime = now;
}

static void openPopup(int field)
{
	popupField = field;
	popupHover = values[field];
}

static int popupCount(int field)
{
	return field == 2 ? 5 : 10;
}

static Rect popupRect(int field)
{
	const Rect *f = &fieldRects[field];
	int n = popupCount(field);
	float itemH = 21.0f;
	float h = n * itemH + 8;
	float y = field == 2 ? f->y + f->h + 4 : 12;
	Rect r = { f->x - 4, y, f->w + 8, h };
	if (r.x < 2) r.x = 2;
	if (r.x + r.w > BOT_W - 2) r.x = BOT_W - 2 - r.w;
	return r;
}

static Rect popupItemRect(int field, int i)
{
	Rect p = popupRect(field);
	Rect r = { p.x + 4, p.y + 4 + i * 21.0f, p.w - 8, 21.0f };
	return r;
}

static void resetMain(void)
{
	memset(values, 0, sizeof(values));
	focus = F_N1A;
	lastRowFocus = F_N1A;
	popupField = -1;
	creditsOpen = false;
	shakeX = shakeY = shakeStrength = 0;
	pressedCtl = -1;
	state = ST_MAIN;
	stateTime = now;
	audioStopAll();
	audioPlay(SND_LOOP);
}

static void pressAnswer(void)
{
	if (state != ST_MAIN)
		return;
	CalcResult res = calcRun(values[0], values[1], values[2], values[3], values[4]);
	snprintf(resultStr, sizeof(resultStr), "%s", res.text);

	audioStop(SND_LOOP);
	audioPlay(SND_BUILDUP);
	shakeStrength = 5.0f;
	creditsOpen = false;
	popupField = -1;
	pressedCtl = -1;
	state = ST_CALC;
	stateTime = now;
	showCantaloupe = false;
	calcFreeze = res.isNan;
}

static void showResults(void)
{
	audioStop(SND_BUILDUP);
	shakeX = shakeY = shakeStrength = 0;
	showCantaloupe = (rand() % 25) == 24;
	state = ST_RESULT;
	stateTime = now;
	audioPlay(SND_DROP);
}

static void activateFocus(void)
{
	switch (focus) {
	case F_SETTINGS:
		creditsOpen = true;
		creditsFocus = C_SONG;
		break;
	case F_ANSWER:
		pressAnswer();
		break;
	default:
		openPopup(focus - F_N1A);
		break;
	}
}

static void creditsActivate(int which)
{
	switch (which) {
	case C_SONG:  showToast("youtu.be/J2X5mJ3HDYE"); break;
	case C_DEAEN: showToast("x.com/ddeaen"); break;
	case C_CLOSE: creditsOpen = false; break;
	}
}

static int hitMain(float x, float y)
{
	if (inRect(&settingsRect, x, y)) return F_SETTINGS;
	for (int i = 0; i < 5; i++)
		if (inRect(&fieldRects[i], x, y)) return F_N1A + i;
	if (inRect(&answerRect, x, y)) return F_ANSWER;
	return -1;
}

static int hitCredits(float x, float y)
{
	if (inRect(&winClose, x, y)) return C_CLOSE;
	if (inRect(&songRect, x, y)) return C_SONG;
	if (inRect(&deaenRect, x, y)) return C_DEAEN;
	return -1;
}

static void handleInput(void)
{
	u32 down = hidKeysDown();
	u32 up = hidKeysUp();
	u32 held = hidKeysHeld();
	touchPosition tp;
	hidTouchRead(&tp);
	float tx = tp.px, ty = tp.py;

	if (state == ST_RESULT) {
		if (down & (KEY_A | KEY_B)) {
			resetMain();
			return;
		}
		if (down & KEY_TOUCH)
			pressedCtl = inRect(&backRect, tx, ty) ? 0 : -1;
		if ((up & KEY_TOUCH) && pressedCtl == 0) {
			resetMain();
			return;
		}
		if (!(held & KEY_TOUCH) && !(up & KEY_TOUCH))
			pressedCtl = -1;
		return;
	}

	if (state != ST_MAIN)
		return;

	if (popupField >= 0) {
		int n = popupCount(popupField);
		if (down & KEY_DUP)   popupHover = (popupHover + n - 1) % n;
		if (down & KEY_DDOWN) popupHover = (popupHover + 1) % n;
		if (down & KEY_A) {
			values[popupField] = popupHover;
			popupField = -1;
			return;
		}
		if (down & KEY_B) {
			popupField = -1;
			return;
		}
		if (down & KEY_TOUCH) {
			Rect pr = popupRect(popupField);
			if (!inRect(&pr, tx, ty)) {
				popupField = -1;
				return;
			}
		}
		if (held & KEY_TOUCH) {
			for (int i = 0; i < n; i++) {
				Rect ir = popupItemRect(popupField, i);
				if (inRect(&ir, tx, ty)) popupHover = i;
			}
		}
		if (up & KEY_TOUCH) {
			values[popupField] = popupHover;
			popupField = -1;
		}
		return;
	}

	if (creditsOpen) {
		if (down & KEY_B) {
			creditsOpen = false;
			return;
		}
		if (down & (KEY_DLEFT | KEY_DUP))    creditsFocus = (creditsFocus + C_COUNT - 1) % C_COUNT;
		if (down & (KEY_DRIGHT | KEY_DDOWN)) creditsFocus = (creditsFocus + 1) % C_COUNT;
		if (down & KEY_A) creditsActivate(creditsFocus);
		if (down & KEY_TOUCH) pressedCtl = hitCredits(tx, ty);
		if (up & KEY_TOUCH) {
			if (pressedCtl >= 0) {
				creditsFocus = pressedCtl;
				creditsActivate(pressedCtl);
			}
			pressedCtl = -1;
		}
		return;
	}

	if (down & KEY_DLEFT) {
		if (focus > F_N1A && focus <= F_N2B) focus--;
		else if (focus == F_N1A) focus = F_SETTINGS;
	}
	if (down & KEY_DRIGHT) {
		if (focus >= F_N1A && focus < F_N2B) focus++;
		else if (focus == F_SETTINGS) focus = F_N1A;
	}
	if (down & KEY_DUP) {
		if (focus == F_ANSWER) focus = lastRowFocus;
		else if (focus != F_SETTINGS) focus = F_SETTINGS;
	}
	if (down & KEY_DDOWN) {
		if (focus == F_SETTINGS) focus = lastRowFocus;
		else if (focus != F_ANSWER) focus = F_ANSWER;
	}
	if (focus >= F_N1A && focus <= F_N2B)
		lastRowFocus = focus;

	if (down & KEY_A) {
		activateFocus();
		return;
	}
	if (down & KEY_X) {
		focus = F_ANSWER;
		pressAnswer();
		return;
	}

	if (down & KEY_TOUCH)
		pressedCtl = hitMain(tx, ty);
	if (up & KEY_TOUCH) {
		int ctl = pressedCtl;
		pressedCtl = -1;
		if (ctl >= 0) {
			focus = ctl;
			if (focus >= F_N1A && focus <= F_N2B) lastRowFocus = focus;
			activateFocus();
		}
	}
}

static void update(float dt)
{
	(void)dt;
	if (state == ST_CALC) {
		if (shakeStrength > 0) {
			float s = shakeStrength * TOP_S;
			shakeX += ((rand() / (float)RAND_MAX) * 2 - 1) * s;
			shakeY += ((rand() / (float)RAND_MAX) * 2 - 1) * s;
			if (shakeX > 40) shakeX = 40;
			if (shakeX < -40) shakeX = -40;
			if (shakeY > 40) shakeY = 40;
			if (shakeY < -40) shakeY = -40;
		}
		if (now - stateTime >= FADE_TIME) {
			if (calcFreeze) {
				audioStop(SND_BUILDUP);
				state = ST_FREEZE;
				stateTime = now;
			} else {
				showResults();
			}
		}
	} else if (state == ST_FREEZE) {
		if (now - stateTime >= FREEZE_TIME)
			showResults();
	}
}

static float fadeAlpha(void)
{
	if (state == ST_FREEZE)
		return 1.0f;
	if (state != ST_CALC)
		return 0.0f;
	float t = now - stateTime;
	if (t < 0.1f) return 0.0f;
	float a = (t - 0.1f) / (FADE_TIME - 0.1f);
	return a > 1.0f ? 1.0f : a;
}

static void drawTitle(void)
{
	float sc = fontScale(font, 52);
	float lineY[2] = { 46, 116 };
	float floatY = sinf(now) * 5.0f * TOP_S;
	float labelLeft = 200.0f - 178.0f * TOP_S;

	for (int l = 0; l < 2; l++) {
		float total = 0, w, h;
		for (int i = 0; i < titleLen[l]; i++) {
			textSize(&tTitle[l][i], sc, &w, &h);
			total += w;
		}
		float x = 200.0f - total / 2;
		for (int i = 0; i < titleLen[l]; i++) {
			const C2D_Text *t = &tTitle[l][i];
			textSize(t, sc, &w, &h);
			float gx = (x - labelLeft) / TOP_S;
			float wave = sinf(now * 5.0f + gx / 50.0f) * 5.0f * TOP_S;
			float y = lineY[l] + wave + floatY;
			float r, g, b;
			hsv2rgb(0.3f * (now + gx / 50.0f), 0.9f, 1.0f, &r, &g, &b);

			for (int k = 0; k < 8; k++) {
				float a = k * PI_F / 4;
				drawText(t, x + 5 + cosf(a) * 5, y + 6 + sinf(a) * 5, sc, rgba(0, 0, 0, 0.03f));
			}
			drawTextOutlined(t, x, y, sc, rgba(r, g, b, 1), 4.5f, 16);
			x += w;
		}
	}
}

static void drawToast(void)
{
	float age = now - toastTime;
	if (age > 3.0f)
		return;
	float a = age > 2.5f ? (3.0f - age) * 2.0f : 1.0f;
	C2D_Text t;
	C2D_TextFontParse(&t, font, dynBuf, toastText);
	float sc = fontScale(font, 18), w, h;
	textSize(&t, sc, &w, &h);
	Rect r = { 200 - w / 2 - 10, 178, w + 20, h + 8 };
	fillRoundRect(r.x, r.y, r.w, r.h, 6, rgba(0, 0, 0, 0.6f * a));
	drawText(&t, r.x + 10, r.y + 4, sc, rgba(1, 1, 1, a));
}

static void drawTopMain(void)
{
	C2D_ViewTranslate(shakeX, shakeY);
	drawRainbow(0, 0, TOP_W, SCR_H, 0, 0, 400, 480, 0.665f, false);
	drawTitle();
	if (creditsOpen) {
		float sc = fontScale(font, 17), w, h;
		textSize(&tPortCredit, sc, &w, &h);
		drawTextOutlined(&tPortCredit, 200 - w / 2, 214, sc, rgba(1, 1, 1, 1), 1, 8);
	}
	C2D_ViewReset();
	drawToast();
}

static void drawChevron(float cx, float cy, u32 c)
{
	C2D_DrawLine(cx - 3, cy - 1.5f, c, cx, cy + 1.5f, c, 1.5f, 0.5f);
	C2D_DrawLine(cx, cy + 1.5f, c, cx + 3, cy - 1.5f, c, 1.5f, 0.5f);
}

static void drawCredits(void)
{
	const Rect *f = &winFrame;
	fillRoundRect(f->x - 3, f->y + 2, f->w + 6, f->h + 6, 6, rgba(0, 0, 0, 0.15f));
	fillRoundRect(f->x, f->y, f->w, f->h, 3, rgba(0, 0.29f, 0.875f, 1));
	C2D_DrawRectSolid(f->x + 3, f->y, 0.5f, f->w - 6, 3, rgba(0.32f, 0.5f, 0.87f, 1));

	float sc = fontScale(font, 14), w, h;
	textSize(&tWinTitle, sc, &w, &h);
	drawText(&tWinTitle, 160 - w / 2, f->y + 5, sc, rgba(0.9f, 0.9f, 1, 1));
	drawSprite(sprites_close_idx, winClose.x, winClose.y, 1.0f);
	if (creditsFocus == C_CLOSE)
		strokeRoundRect(winClose.x - 2, winClose.y - 2, winClose.w + 4, winClose.h + 4, 3, 1.5f, rgba(1, 1, 1, 0.9f));

	const Rect *b = &winBody;
	drawRainbow(b->x, b->y, b->w, b->h, b->x, b->y, 320, 240, 0.665f, true);

	float s = winBody.w / 440.0f;
	float tsc = fontScale(font, 24);
	(void)s;
	drawTextOutlined(&tCreditLine[0], b->x + 14, b->y + 22, tsc, rgba(1, 1, 1, 1), 1.5f, 8);
	drawTextOutlined(&tCreditLine[1], b->x + 14, b->y + 62, tsc, rgba(1, 1, 1, 1), 1.5f, 8);

	float lw, lh;
	textSize(&tCreditLine[1], tsc, &lw, &lh);
	drawSprite(sprites_godot_idx, b->x + 14 + lw + 4, b->y + 66, 1.0f);

	bool dp = pressedCtl == C_DEAEN;
	drawButtonBox(&deaenRect, creditsFocus == C_DEAEN, dp);
	drawTextCentered(&tDeaen, deaenRect.x + deaenRect.w / 2, deaenRect.y + deaenRect.h / 2, tsc, rgba(0.875f, 0.875f, 0.875f, 1), 1.5f);

	int frame = ((int)(now / 0.2f)) % 3;
	if (fmodf(now, 0.5f) >= 0.4f) frame = 2;
	C2D_Image cup = spr(sprites_cupan_idx);
	Tex3DS_SubTexture sub = *cup.subtex;
	float du = (cup.subtex->right - cup.subtex->left) / 3.0f;
	sub.width = cup.subtex->width / 3;
	sub.left = cup.subtex->left + du * frame;
	sub.right = sub.left + du;
	C2D_Image fr = { cup.tex, &sub };
	C2D_DrawImageAt(fr, deaenRect.x + deaenRect.w + 2, deaenRect.y + 3, 0.5f, NULL, 1.0f, 1.0f);

	bool sp = pressedCtl == C_SONG;
	drawButtonBox(&songRect, creditsFocus == C_SONG, sp);
	drawTextCentered(&tSong, songRect.x + songRect.w / 2, songRect.y + songRect.h / 2, fontScale(font, 13), rgba(0.875f, 0.875f, 0.875f, 1), 1.0f);

	float psc = fontScale(font, 15);
	textSize(&tPortCredit, psc, &w, &h);
	drawTextOutlined(&tPortCredit, 160 - w / 2, 220, psc, rgba(1, 1, 1, 1), 1, 8);
}

static void drawPopup(void)
{
	Rect p = popupRect(popupField);
	fillRoundRect(p.x, p.y, p.w, p.h, 8, rgba(0, 0, 0, 0.6f));
	strokeRoundRect(p.x, p.y, p.w, p.h, 8, 2, rgba(0.8f, 0.8f, 0.8f, 0.47f));
	int n = popupCount(popupField);
	float sc = fontScale(font, 18);
	for (int i = 0; i < n; i++) {
		Rect ir = popupItemRect(popupField, i);
		if (i == popupHover)
			fillRoundRect(ir.x, ir.y, ir.w, ir.h, 4, rgba(1, 1, 1, 0.2f));
		if (i == values[popupField])
			C2D_DrawCircleSolid(ir.x + 7, ir.y + ir.h / 2, 0.5f, 2.5f, rgba(1, 1, 1, 0.9f));
		const C2D_Text *t = popupField == 2 ? &tOps[i] : &tDigits[i];
		drawTextCentered(t, ir.x + ir.w / 2 + 4, ir.y + ir.h / 2, sc, rgba(0.875f, 0.875f, 0.875f, 1), 0);
	}
}

static void drawBottomMain(void)
{
	C2D_ViewTranslate(shakeX, shakeY);
	drawRainbow(0, 0, BOT_W, SCR_H, 40, 240, 400, 480, 0.665f, false);

	drawButtonBox(&settingsRect, focus == F_SETTINGS && !creditsOpen, pressedCtl == F_SETTINGS && !creditsOpen);
	drawSpriteCentered(sprites_settings_idx, settingsRect.x + settingsRect.w / 2, settingsRect.y + settingsRect.h / 2, 1.0f);

	float dsc = fontScale(font, 26);
	for (int i = 0; i < 5; i++) {
		const Rect *r = &fieldRects[i];
		int ctl = F_N1A + i;
		drawButtonBox(r, focus == ctl && !creditsOpen, pressedCtl == ctl && !creditsOpen);
		const C2D_Text *t = i == 2 ? &tOps[values[i]] : &tDigits[values[i]];
		drawTextCentered(t, r->x + r->w / 2 - 5, r->y + r->h / 2, dsc, rgba(0.875f, 0.875f, 0.875f, 1), 0);
		drawChevron(r->x + r->w - 8, r->y + r->h / 2, rgba(0.75f, 0.75f, 0.75f, 0.8f));
	}

	float hsc = fontScale(font, 15);
	float floatY = sinf(now) * 2.0f * BOT_S;
	float jx = sinf(now * 20.0f) * 1.0f, jy = cosf(now * 20.0f) * 1.0f;
	const float hintX[3] = { 8, 136, 210 };
	for (int i = 0; i < 3; i++) {
		float x = hintX[i] + jx, y = 130 + floatY + jy;
		drawSprite(sprites_finger_idx, x, y, 1.0f);
		drawTextOutlined(&tHint[i], x + 21, y + 1, hsc, rgba(1, 1, 1, 1), 1.0f, 8);
	}

	drawButtonBox(&answerRect, focus == F_ANSWER && !creditsOpen, (pressedCtl == F_ANSWER && !creditsOpen) || state != ST_MAIN);
	drawTextCentered(&tAnswer, answerRect.x + answerRect.w / 2, answerRect.y + answerRect.h / 2 - 1, fontScale(font, 30), state != ST_MAIN ? rgba(0.875f, 0.875f, 0.875f, 0.5f) : rgba(0.875f, 0.875f, 0.875f, 1), 0);

	if (popupField >= 0)
		drawPopup();
	if (creditsOpen)
		drawCredits();

	C2D_ViewReset();
}

static void drawTopResult(void)
{
	if (showCantaloupe) {
		drawSpriteCentered(sprites_cantaloupe_idx, 200, 120, 1.0f);
		return;
	}
	C2D_Text t;
	C2D_TextFontParse(&t, fontPx, dynBuf, resultStr);
	float sc = 2.0f;
	float w, h;
	textSize(&t, sc, &w, &h);
	if (w > 392) {
		sc *= 392 / w;
		textSize(&t, sc, &w, &h);
	}
	drawText(&t, floorf(200 - w / 2), floorf(120 - h / 2), sc, rgba(0, 0, 0, 1));
}

static void drawBottomResult(void)
{
	drawQuickBox(&backRect, true, pressedCtl == 0);
	drawSpriteCentered(sprites_arrowback_idx, backRect.x + backRect.w / 2, backRect.y + backRect.h / 2, 1.0f);
}

static void drawFade(float w)
{
	float a = fadeAlpha();
	if (a > 0)
		C2D_DrawRectSolid(0, 0, 0.5f, w, SCR_H, rgba(1, 1, 1, a));
}

int main(void)
{
	romfsInit();
	gfxInitDefault();
	osSetSpeedupEnable(true);
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);
	C2D_Init(8192);
	C2D_Prepare();

	top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);

	sheet = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
	font = C2D_FontLoad("romfs:/gfx/comic.bcfnt");
	fontPx = C2D_FontLoad("romfs:/gfx/comicpx.bcfnt");
	if (!sheet || !font || !fontPx)
		svcBreak(USERBREAK_PANIC);
	C3D_TexSetFilter(spr(0).tex, GPU_NEAREST, GPU_NEAREST);
	C2D_FontSetFilter(font, GPU_LINEAR, GPU_LINEAR);
	C2D_FontSetFilter(fontPx, GPU_NEAREST, GPU_NEAREST);

	staticBuf = C2D_TextBufNew(1024);
	dynBuf = C2D_TextBufNew(256);
	initTexts();

	srand(osGetTime());
	audioInit();

	u64 start = osGetTime();
	now = 0;
	resetMain();

	float last = 0;
	while (aptMainLoop()) {
		now = (osGetTime() - start) / 1000.0f;
		float dt = now - last;
		last = now;

		hidScanInput();
		if (hidKeysDown() & KEY_START)
			break;

		handleInput();
		update(dt);

		C2D_TextBufClear(dynBuf);
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

		bool result = state == ST_RESULT;

		C2D_TargetClear(top, result ? rgba(1, 1, 1, 1) : rgba(0, 0, 0, 1));
		C2D_SceneBegin(top);
		if (result) drawTopResult(); else drawTopMain();
		drawFade(TOP_W);

		C2D_TargetClear(bot, result ? rgba(1, 1, 1, 1) : rgba(0, 0, 0, 1));
		C2D_SceneBegin(bot);
		if (result) drawBottomResult(); else drawBottomMain();
		drawFade(BOT_W);

		C3D_FrameEnd(0);
	}

	audioExit();
	C2D_TextBufDelete(dynBuf);
	C2D_TextBufDelete(staticBuf);
	C2D_FontFree(fontPx);
	C2D_FontFree(font);
	C2D_SpriteSheetFree(sheet);
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	romfsExit();
	return 0;
}
