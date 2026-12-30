/* speed matters more than size here: this is drawn up to 60 times a second */
#pragma GCC optimize("O2")
#include <string.h>
#include "fx.h"
#include "fx_tab.h"
#include "fx_font.h"

/* On the badge the drawing loop runs from RAM: code in the flash executes
 * several times slower (measured 2026-12-29: about 6 us per point). */
#ifdef __riscv
#define FX_RAM __attribute__((section(".highcode"), noinline))
#else
#define FX_RAM
#endif

#define STEP_SIZE (20)
enum { K_DARK, K_VIEW, K_BURST, K_MOIRE, K_PLASMA, K_TUNNEL, K_CUBES, K_WAVE, K_HINGE, K_SINE, K_GRAD, K_CRUSH, K_STARS, K_RASTER, K_MANDEL, K_STROBE };
#define F_TILE (1) // step flag: the picture repeats in every direction
#define F_THIRD (128) // step flag (view, with F_TWIN): a third copy that does not turn at all, added too
#define F_TWIN (8) // step flag (view): the picture is drawn a second time, turned the other way, and added
#define F_CROSS (16) // step flag (view): the picture flies through from left to right; with F_TWIN the second one from right to left
#define F_PAN (32) // step flag (view): the view starts off the picture's middle and comes to it as it widens
#define F_SCROLL (4) // step flag: the picture on top runs through from right to left
#define F_CUT (64) // step flag: the picture on top is cut out: its lit pixels are dark
#define F_THROUGH (2) // step flag: what the step drew shows through the picture on top

static const uint8_t *sc;
static uint8_t nimg, nsteps;
static uint8_t cur;         // step being shown
static uint8_t started;
static uint32_t t0;         // when it began, ms
static uint32_t rnd = 0x1234567;
static uint32_t burst_seed;

// glitch: one pattern of disturbed rows, kept for a few pictures
static int8_t g_shift[FX_H];
static uint8_t g_dim[FX_H]; // 0 = untouched, else shift right by this much
static int8_t g_noise, g_roll;
static uint8_t g_active;
static uint32_t g_until, g_burst_left;

static uint32_t rnd_next(void)
{
	rnd ^= rnd << 13;
	rnd ^= rnd >> 17;
	rnd ^= rnd << 5;
	return rnd;
}

static uint32_t hash32(uint32_t x)
{
	x ^= x >> 16; x *= 0x7feb352dU;
	x ^= x >> 15; x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}

static int rd16(const uint8_t *p) { return (int16_t)(p[0] | (p[1] << 8)); }

// sine of a (1/1024 turns), Q14
static int fx_sin(int a)
{
	a &= 1023;
	int i = a >> 2, f = a & 3;
	return fx_sin_tab[i] + (((fx_sin_tab[i + 1] - fx_sin_tab[i]) * f) >> 2);
}
static int fx_cos(int a) { return fx_sin(a + 256); }

// 2^(l/256) in Q16, l from about -12*256 to 12*256
static uint32_t fx_exp2(int l)
{
	int ip = l >> 8, f = l & 255;
	uint32_t m = fx_exp_tab[f >> 2];
	m += ((fx_exp_tab[(f >> 2) + 1] - m) * (f & 3)) >> 2;
	if (ip >= 0)
		return ip > 14 ? 0x7fffffff : m << ip;
	return -ip > 31 ? 0 : m >> -ip;
}

/* A text (2026-12-29): a picture entry with height 0 holds letters, not
 * pixels: its width field is the number of letters (up to FX_TXT_MAX), its
 * data their codes (32..126). The picture is drawn into RAM when a step
 * first asks for it: letters at full light with an edge of level 1, as
 * tools/fxscene.py used to store them (44 bytes a letter; now 1). Two are
 * kept, for a step's own picture and the one on top. */
#define FX_TXT_MAX (80)
#define FX_TXT_W(n) (8 * (n) + 2)
static uint8_t txt_buf[2][(FX_TXT_W(FX_TXT_MAX) * FX_H + 1) / 2];
static int16_t txt_of[2] = { -1, -1 };
static uint8_t txt_next;
static uint8_t txt_done[2]; // letters drawn so far
#define FX_TXT_STEP (5)      // letters drawn per picture: a long text would cost 40 ms in one go

static inline int txt_get(const uint8_t *b, int n)
{
	return (n & 1) ? (b[n >> 1] & 15) : (b[n >> 1] >> 4);
}

static inline void txt_set(uint8_t *b, int n, int v)
{
	if (n & 1)
		b[n >> 1] = (b[n >> 1] & 0xf0) | v;
	else
		b[n >> 1] = (b[n >> 1] & 0x0f) | (v << 4);
}

static const uint8_t *txt_draw(int i, const uint8_t *chars, int n)
{
	/* drawn a few letters a picture, from the left: a text that runs
	 * through is complete long before its first letter shows */
	int slot = txt_of[0] == i ? 0 : txt_of[1] == i ? 1 : -1;
	int w = FX_TXT_W(n);
	if (slot < 0) {
		slot = txt_next;
		txt_next ^= 1;
		txt_of[slot] = i;
		txt_done[slot] = 0;
		memset(txt_buf[slot], 0, (w * FX_H + 1) / 2);
	}
	uint8_t *b = txt_buf[slot];
	if (txt_done[slot] >= n)
		return b;
	int k0 = txt_done[slot], k1 = k0 + FX_TXT_STEP > n ? n : k0 + FX_TXT_STEP;
	txt_done[slot] = k1;
	for (int k = k0; k < k1; k++) {
		const uint8_t *g = fx_font[chars[k] - 32];
		for (int y = 0; y < FX_H; y++) {
			int row = g[y];
			for (int c = 0; row; c++, row = (row << 1) & 0xff) {
				if (!(row & 0x80))
					continue;
				int x = 1 + 8 * k + c;
				txt_set(b, y * w + x, 15);
				for (int dy = -1; dy <= 1; dy++) {
					if (y + dy < 0 || y + dy >= FX_H)
						continue;
					for (int dx = -1; dx <= 1; dx++) { // x is 1 .. w - 2: no test needed
						int p = (y + dy) * w + x + dx;
						if (!txt_get(b, p))
							txt_set(b, p, 1);
					}
				}
			}
		}
	}
	return b;
}

static const uint8_t *img(int i, int *w, int *h)
{
	const uint8_t *e = sc + 4 + i * 4;
	if (!(e[1] & 63)) {
		*w = FX_TXT_W(e[0]);
		*h = FX_H;
		return txt_draw(i, sc + (e[2] | (e[3] << 8)), e[0]);
	}
	*w = e[0] | ((e[1] >> 6) << 8); // the height's top two bits belong to the width
	*h = e[1] & 63;
	return sc + (e[2] | (e[3] << 8));
}

static inline int pix(const uint8_t *d, int w, int x, int y)
{
	int n = y * w + x;
	return (n & 1) ? (d[n >> 1] & 15) : (d[n >> 1] >> 4);
}

int fx_init(const uint8_t *scene, uint32_t len)
{
	sc = 0;
	if (len < 4 || !scene[1] || scene[0] > 64) // a scene may be without pictures
		return -1;
	uint32_t steps = 4 + scene[0] * 4, end = steps + scene[1] * STEP_SIZE;
	if (end > len)
		return -1;
	for (int i = 0; i < scene[0]; i++) {
		const uint8_t *e = scene + 4 + i * 4;
		uint32_t off = e[2] | (e[3] << 8);
		uint32_t iw = e[0] | ((e[1] >> 6) << 8), ih = e[1] & 63;
		if (!ih) { // a text: letters the font has, not too many
			if (e[1] || !e[0] || e[0] > FX_TXT_MAX || off < end || off + e[0] > len)
				return -1;
			for (int k = 0; k < e[0]; k++)
				if (scene[off + k] < 32 || scene[off + k] > 126)
					return -1;
			continue;
		}
		if (!iw || !ih || off < end || off + (iw * ih + 1) / 2 > len)
			return -1;
	}
	for (int i = 0; i < scene[1]; i++) {
		const uint8_t *s = scene + steps + i * STEP_SIZE;
		if (s[0] > K_STROBE || !(s[2] | s[3]) || s[19] > scene[0])
			return -1;
		if ((s[0] == K_VIEW || s[0] == K_BURST || s[0] == K_HINGE || s[0] == K_SINE || s[0] == K_CRUSH || s[0] == K_STROBE) && s[1] >= scene[0])
			return -1;
		if (s[0] == K_VIEW && (s[15] & F_TILE)) { // repeating needs sides that are powers of two
			const uint8_t *e = scene + 4 + s[1] * 4;
			if ((e[0] & (e[0] - 1)) || (e[1] & (e[1] - 1)) || e[1] > 63)
				return -1;
		}
	}
	sc = scene;
	nimg = scene[0];
	txt_of[0] = txt_of[1] = -1;
	nsteps = scene[1];
	started = 0;
	return 0;
}

/* The picture seen through the display: zoomed by 2^(ls/256), turned
 * clockwise by ang, the display's middle at (px, py) quarter pixels from the
 * picture's middle. Every LED is the average of n x n points. */
static void view_points(const uint8_t *d, int w, int h, int32_t cu, int32_t cv,
		int32_t ic, int32_t is, int n, int gain, int tile, int add, uint8_t *out);

/* add: the result is added to what out already holds (up to full light) */
static void view(const uint8_t *d, int w, int h, int ls, int ang, int px, int py,
		int gain, int tile, int add, uint8_t *out)
{
	if (!add && !tile && !ls && !(ang & 1023) && !px && !py && gain == 16 && w == FX_W && h == FX_H) {
		// the picture as it is: no arithmetic needed
		for (int i = 0; i < FX_W * FX_H; i++)
			out[i] = pix(d, w, i, 0);
		return;
	}
	uint32_t inv = fx_exp2(-ls); // picture pixels per LED, Q16
	int n = inv > 0x14000 ? 4 : 2;
	int c = fx_cos(ang), s = fx_sin(ang);
	// one sub step along the display's x and y, in picture pixels Q16
	int32_t ic = (int32_t)(((int64_t)inv * c) >> 14) / n;
	int32_t is = (int32_t)(((int64_t)inv * s) >> 14) / n;
	int32_t cu = (w << 15) + (px << 14), cv = (h << 15) + (py << 14);
	view_points(d, w, h, cu, cv, ic, is, n, gain, tile, add, out);
}

FX_RAM
static void view_points(const uint8_t *d, int w, int h, int32_t cu, int32_t cv,
		int32_t ic, int32_t is, int n, int gain, int tile, int add, uint8_t *out)
{
	int wm = w - 1, hm = h - 1; // for a repeating picture
	int half = n * n / 2, sh = n == 4 ? 4 : 2; // n * n = 1 << sh
	/* how far one LED reaches in the picture, with a pixel to spare: an LED
	 * whose first point lies further outside than this stays dark unseen */
	int32_t a_ic = ic < 0 ? -ic : ic, a_is = is < 0 ? -is : is;
	int32_t reach = (a_ic + a_is) * n + 0x10000;
	int32_t umax = ((int32_t)w << 16) + reach, vmax = ((int32_t)h << 16) + reach;

	for (int y = 0; y < FX_H; y++) {
		for (int x = 0; x < FX_W; x++) {
			// sub steps from the display's middle to this LED's first point, times 2
			int ax = (2 * x - FX_W) * n + 1, ay = (2 * y - FX_H) * n + 1;
			int sum = 0;
			int32_t u0 = cu + ((ax * ic + ay * is) >> 1);
			int32_t v0 = cv + ((-ax * is + ay * ic) >> 1);
			if (!tile && (u0 < -reach || u0 > umax || v0 < -reach || v0 > vmax)) {
				if (!add)
					out[y * FX_W + x] = 0;
				continue;
			}
			for (int j = 0; j < n; j++) {
				int32_t u = cu + ((ax * ic + (ay + 2 * j) * is) >> 1);
				int32_t v = cv + ((-ax * is + (ay + 2 * j) * ic) >> 1);
				for (int i = 0; i < n; i++) {
					int iu = u >> 16, iv = v >> 16;
					if (tile)
						sum += pix(d, w, iu & wm, iv & hm);
					else if (iu >= 0 && iu < w && iv >= 0 && iv < h)
						sum += pix(d, w, iu, iv);
					u += ic;
					v -= is;
				}
			}
			int l = ((gain == 16 ? sum : sum * gain >> 4) + half) >> sh;
			if (!l && sum && gain > 16)
				l = 1;
			if (add)
				l += out[y * FX_W + x];
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
	}
}

/* The picture on a door that hangs on a line down the display's middle,
 * seen in perspective. For each of the 2 * FX_W half LED columns: us =
 * where it looks at the picture (1/16 pixel, below 0: nowhere), ks = how
 * many pixels one LED covers upwards there (Q8); for each LED column sh =
 * its light (16 = full). vs, if given: which row of the picture (Q8) is on
 * the display's middle line there, else the picture's middle. Every LED is
 * the average of 2 x 2 points, each taken between two pixels side by side,
 * so that a picture sliding sideways does not jump. */
FX_RAM
static void hinge_points(const uint8_t *d, int w, int h, const int16_t *us,
		const int16_t *ks, const int16_t *vs, const uint8_t *sh, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++) {
		int iu[2], fu[2], kk[2], vm[2];
		for (int i = 0; i < 2; i++) {
			int u = us[2 * x + i];
			iu[i] = u < 0 ? -1 : u >> 4;
			fu[i] = u & 15;
			if (iu[i] >= w)
				iu[i] = -1;
			kk[i] = ks[2 * x + i];
			vm[i] = vs ? vs[2 * x + i] : h * 128;
		}
		for (int y = 0; y < FX_H; y++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int i = k & 1;
				if (iu[i] < 0)
					continue;
				int dy = 4 * y + 2 * (k >> 1) + 1 - 2 * FX_H; // quarter LEDs from the middle line
				int iv = (vm[i] + ((dy * kk[i]) >> 2)) >> 8;
				if (iv >= 0 && iv < h) {
					sum += pix(d, w, iu[i], iv) * (16 - fu[i]);
					if (iu[i] + 1 < w)
						sum += pix(d, w, iu[i] + 1, iv) * fu[i];
				}
			}
			int l = (sum * sh[x] + 512) >> 10;
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
	}
}

/* The same door lying down: it hangs on the display's middle line from
 * left to right. For each of the 2 * FX_H half LED rows: vs = which row of
 * the picture it looks at (1/16 pixel, below 0: none), ks = how many pixels
 * one LED covers sideways there (Q8); for each LED row sh = its light.
 * Every LED is the average of 2 x 2 points, each taken between two pixels
 * one above the other. */
FX_RAM
static void hinge_rows(const uint8_t *d, int w, int h, const int16_t *vs,
		const int16_t *ks, const uint8_t *sh, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		int iv[2], fv[2], kk[2];
		for (int j = 0; j < 2; j++) {
			int v = vs[2 * y + j];
			iv[j] = v < 0 ? -1 : v >> 4;
			fv[j] = v & 15;
			if (iv[j] >= h)
				iv[j] = -1;
			kk[j] = ks[2 * y + j];
		}
		for (int x = 0; x < FX_W; x++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int j = k >> 1;
				if (iv[j] < 0)
					continue;
				int dx = 4 * x + 2 * (k & 1) + 1 - 2 * FX_W; // quarter LEDs from the middle
				int iu = (w * 128 + ((dx * kk[j]) >> 2)) >> 8;
				if (iu >= 0 && iu < w) {
					sum += pix(d, w, iu, iv[j]) * (16 - fv[j]);
					if (iv[j] + 1 < h)
						sum += pix(d, w, iu, iv[j] + 1) * fv[j];
				}
			}
			int l = (sum * sh[y] + 512) >> 10;
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
	}
}

/* Whole root of v. */
static inline __attribute__((always_inline)) uint32_t root(uint32_t v)
{
	uint32_t r = 0, b = 1 << 14;
	while (b) {
		if (v >= r + b) {
			v -= r + b;
			r = (r >> 1) + b;
		} else {
			r >>= 1;
		}
		b >>= 2;
	}
	return r;
}

/* The whole root of v, given the root r of a value close to v: along a row
 * the distance to a point changes little from one LED to the next, so this
 * takes a step or two where root() takes eight rounds. (Measured
 * 2026-12-29: with root() for every point the moire drew only 40 pictures
 * a second.) */
static inline __attribute__((always_inline)) uint32_t root_near(uint32_t r, uint32_t v)
{
	while ((r + 1) * (r + 1) <= v)
		r++;
	while (r * r > v)
		r--;
	return r;
}

/* Two sets of rings around two wandering middles, one laid over the other:
 * where a ring of one meets a gap of the other the LED is lit. Every LED is
 * the average of 2 x 2 points; all lengths are in half LEDs. recip is
 * 256 / ring width. */
FX_RAM
static void moire_points(int c1x, int c1y, int c2x, int c2y, int recip, int level,
		uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		// squared distance and distance of the two points under each
		// other, to middle 0 and middle 1
		uint32_t v00, v01, v10, v11, r00, r01, r10, r11;
		int dy;
		dy = 2 * y - c1y;     v00 = c1x * c1x + dy * dy; r00 = root(v00);
		dy = 2 * y + 1 - c1y; v10 = c1x * c1x + dy * dy; r10 = root(v10);
		dy = 2 * y - c2y;     v01 = c2x * c2x + dy * dy; r01 = root(v01);
		dy = 2 * y + 1 - c2y; v11 = c2x * c2x + dy * dy; r11 = root(v11);
		int n = 0;
		for (int sx = 0; sx < 2 * FX_W; sx++) {
			n += (((r00 * recip) >> 8) ^ ((r01 * recip) >> 8)) & 1;
			n += (((r10 * recip) >> 8) ^ ((r11 * recip) >> 8)) & 1;
			if (sx & 1) {
				out[y * FX_W + (sx >> 1)] = (n * level + 2) >> 2;
				n = 0;
			}
			// one half LED to the right
			int d = 2 * (sx - c1x) + 1;
			v00 += d; r00 = root_near(r00, v00);
			v10 += d; r10 = root_near(r10, v10);
			d = 2 * (sx - c2x) + 1;
			v01 += d; r01 = root_near(r01, v01);
			v11 += d; r11 = root_near(r11, v11);
		}
	}
}

/* A tunnel with chequered walls, seen from inside. Lengths in quarter LEDs.
 * Rings: ring n is a circle around (ox[n], oy[n]) with the squared radius
 * thr[n]; they lie inside each other, the smallest first, and lev[n] is the
 * light of the squares between ring n - 1 and ring n (far away is dark).
 * The small rings sit at the tunnel's far end (fx, fy), the large ones
 * nearer the display's middle: that is the bend of the tunnel.
 * Around: a point's square follows from the side of each of nl lines
 * through the far end it is on.
 * Kept light (the first version drew 57 pictures a second, 12 ms each):
 * along a row the ring a point lies in changes seldom, so the search
 * starts from the last one, and the line tests go on by adding.
 * Every LED is the average of 2 x 2 points. */
#define TUNNEL_RINGS (16)
FX_RAM
static void tunnel_points(int fx, int fy, const int16_t *ox, const int16_t *oy,
		const uint32_t *thr, const uint8_t *lev, int nr, uint32_t par0,
		const int16_t *ls, const int16_t *lc, int nl, uint8_t *out)
{
	for (int sy = 0; sy < 2 * FX_H; sy++) {
		int py = 2 * sy + 1;
		int32_t e[8];
		for (int l = 0; l < nl; l++)
			e[l] = (1 - fx) * ls[l] - (py - fy) * lc[l];
		uint8_t *o = out + (sy >> 1) * FX_W;
		int n = 0, sum = 0;
		for (int sx = 0; sx < 2 * FX_W; sx++) {
			int px = 2 * sx + 1;
			// out of ring n: further out; inside ring n - 1: further in
			while (n < nr) {
				int dx = px - ox[n], dy = py - oy[n];
				if ((uint32_t)(dx * dx + dy * dy) < thr[n])
					break;
				n++;
			}
			while (n > 0) {
				int dx = px - ox[n - 1], dy = py - oy[n - 1];
				if ((uint32_t)(dx * dx + dy * dy) >= thr[n - 1])
					break;
				n--;
			}
			uint32_t par = par0 + n;
			for (int l = 0; l < nl; l++) {
				par ^= (uint32_t)e[l] >> 31;
				e[l] += 2 * ls[l];
			}
			if (par & 1)
				sum += lev[n];
			if (sx & 1) {
				if (sy & 1)
					o[sx >> 1] = (o[sx >> 1] + sum + 2) >> 2;
				else
					o[sx >> 1] = sum; // the upper two points; the lower two follow
				sum = 0;
			}
		}
	}
}

/* A chequered board whose squares are stretched upwards and downwards from
 * the display's middle line by a wave that runs along it: tall squares
 * where the wave is high, flat ones where it is low. Lengths in half LEDs;
 * recip = 256 / side of a square, amp = strength of the wave (256 = the
 * squares' height swings between nothing and double), ph = where the wave
 * is, drift = how far the board has moved sideways. Every LED is the
 * average of 2 x 2 points. */
FX_RAM
static void wave_points(int recip, int amp, int ph, int drift, int level, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++) {
		uint32_t pu[2];
		int g[2];
		for (int i = 0; i < 2; i++) {
			int sx = 2 * x + i;
			// squares per half LED upwards, Q8: fewer where the wave is high
			int s = fx_sin_tab[((sx * 12 + ph) >> 2) & 255]; // Q14
			g[i] = (recip * (256 - ((amp * s) >> 14))) >> 8;
			pu[i] = ((uint32_t)((sx + drift) * recip)) >> 8;
		}
		for (int y = 0; y < FX_H; y++) {
			int n = 0;
			for (int k = 0; k < 4; k++) {
				int dy = 4 * y + 2 * (k >> 1) + 1 - 2 * FX_H; // quarter LEDs from the middle line
				// + 64 squares, so that the count below the line is not negative
				uint32_t pv = (uint32_t)(((dy * g[k & 1]) >> 1) + (64 << 8)) >> 8;
				n += (pu[k & 1] ^ pv) & 1;
			}
			out[y * FX_W + x] = (n * level + 2) >> 2;
		}
	}
}

/* A gradient that runs through all 15 lit levels along a sine wave and
 * moves: da = angle (1/1024 turns) from one LED to the next, dr = from one
 * row to the next (a slant), ph = where the wave is. Never dark, so that a
 * picture cut out of it (F_CUT) shows everywhere. */
FX_RAM
static void grad_points(int da, int dr, int ph, int level, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		int a = y * dr - ph;
		for (int x = 0; x < FX_W; x++, a += da) {
			int i = (a >> 2) & 255, f = a & 3;
			int s = fx_sin_tab[i] + (((fx_sin_tab[i + 1] - fx_sin_tab[i]) * f) >> 2); // Q14
			// 1 .. level, the middle of the wave at the middle level
			out[y * FX_W + x] = 1 + (((s + 16384) * (level - 1) + 16384) >> 15);
		}
	}
}

/* The picture pressed together from the left and the right towards the
 * display's middle: one LED takes "span" picture pixels sideways (Q8, 256 =
 * life size) and shows their average times gain (Q4), so the light piles
 * up as the picture gets narrower. Rows stay where they are. */
FX_RAM
static void crush_points(const uint8_t *d, int w, int h, int32_t span, int gain, uint8_t *out)
{
	int oy = (FX_H - h) / 2;
	int32_t recip = (1 << 20) / span;
	for (int x = 0; x < FX_W; x++) {
		// the picture pixels (Q8) under this LED
		int32_t pl = (w << 7) + ((2 * x - FX_W) * span) / 2, pr = pl + span;
		if (pr <= 0 || pl >= (w << 8))
			continue;
		if (pl < 0)
			pl = 0;
		if (pr > (w << 8))
			pr = w << 8;
		for (int y = 0; y < h; y++) {
			if (y + oy < 0 || y + oy >= FX_H)
				continue;
			int32_t acc = 0;
			for (int c = pl >> 8; c <= (pr - 1) >> 8; c++) {
				int32_t a = c << 8, b = a + 256;
				if (a < pl)
					a = pl;
				if (b > pr)
					b = pr;
				acc += pix(d, w, c, y) * (b - a);
			}
			int v = (int)((((acc * recip) >> 12) * gain + 2048) >> 12);
			out[(y + oy) * FX_W + x] = v > 15 ? 15 : v;
		}
	}
}

/* The same pressed together from the top and the bottom towards the
 * display's middle line: one LED takes "span" picture rows (Q8). */
FX_RAM
static void crush_rows(const uint8_t *d, int w, int h, int32_t span, int gain, uint8_t *out)
{
	int ox = (FX_W - w) / 2;
	int32_t recip = (1 << 20) / span;
	for (int y = 0; y < FX_H; y++) {
		int32_t pl = (h << 7) + ((2 * y - FX_H) * span) / 2, pr = pl + span;
		if (pr <= 0 || pl >= (h << 8))
			continue;
		if (pl < 0)
			pl = 0;
		if (pr > (h << 8))
			pr = h << 8;
		for (int x = 0; x < w; x++) {
			if (x + ox < 0 || x + ox >= FX_W)
				continue;
			int32_t acc = 0;
			for (int r = pl >> 8; r <= (pr - 1) >> 8; r++) {
				int32_t a = r << 8, b = a + 256;
				if (a < pl)
					a = pl;
				if (b > pr)
					b = pr;
				acc += pix(d, w, x, r) * (b - a);
			}
			int v = (int)((((acc * recip) >> 12) * gain + 2048) >> 12);
			out[y * FX_W + x + ox] = v > 15 ? 15 : v;
		}
	}
}

/* The Mandelbrot set: for the point under every LED, how many rounds of
 * z = z * z + c it takes until z is further than 2 from 0. x0, y0 = the
 * point under the top left LED, step = from one LED to the next, all Q28.
 * Points that never leave (the set itself) stay dark; the others get a
 * level that goes up and down with the number of rounds. LEDs that the
 * still picture on top (o) will cover are not worked out at all. */
FX_RAM
static void mandel_points(int32_t x0, int32_t y0, int32_t step, int maxit, int level,
		const uint8_t *o, int ow, int oh, uint8_t *out)
{
	int ox = (FX_W - ow) / 2, oy = (FX_H - oh) / 2;
	for (int y = 0; y < FX_H; y++) {
		int32_t ci = y0 + y * step;
		for (int x = 0; x < FX_W; x++) {
			if (o && x >= ox && x < ox + ow && y >= oy && y < oy + oh && pix(o, ow, x - ox, y - oy))
				continue;
			int32_t cr = x0 + x * step, zr = 0, zi = 0;
			int n = 0;
			for (; n < maxit; n++) {
				int64_t r2 = ((int64_t)zr * zr) >> 28, i2 = ((int64_t)zi * zi) >> 28;
				if (r2 + i2 > ((int64_t)4 << 28))
					break;
				zi = (int32_t)(((int64_t)zr * zi) >> 27) + ci;
				zr = (int32_t)(r2 - i2) + cr;
			}
			if (n >= maxit)
				continue;
			int v = n & 15;
			if (v > 7)
				v = 15 - v;
			out[y * FX_W + x] = 1 + (v * (level - 1) + 3) / 7;
		}
	}
}

/* Plasma: four slow waves added up, one along x, one along y, one
 * slanted and one in rings around a wandering point. Angles in 1/1024
 * turns; ph holds the four phases, k the size of the waves. */
FX_RAM
static void plasma_points(const int32_t *ph, int k, int cx, int cy, int level,
		uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		int dy = 2 * y - cy;
		uint32_t v = cx * cx + dy * dy, r = root(v); // distance in half LEDs
		for (int x = 0; x < FX_W; x++) {
			if (x) { // one LED to the right
				v += 4 * (2 * (x - 1) - cx) + 4;
				r = root_near(r, v);
			}
			int sum = fx_sin_tab[((x * 5 * k + ph[0]) >> 2) & 255]
				+ fx_sin_tab[((y * 11 * k + ph[1]) >> 2) & 255]
				+ fx_sin_tab[(((x + 2 * y) * 3 * k + ph[2]) >> 2) & 255]
				+ fx_sin_tab[(((int)r * 4 * k + ph[3]) >> 2) & 255];
			/* sum is -65536..65536 but seldom far from 0: stretch it, so
			 * that the dark and the bright ends are both reached */
			sum *= 2;
			if (sum > 65535)
				sum = 65535;
			if (sum < -65536)
				sum = -65536;
			out[y * FX_W + x] = ((sum + 65536) * (level + 1)) >> 17;
		}
	}
}

/* Every lit pixel of the picture flies off on its own straight line and
 * fades; where each one goes follows from its number and the seed alone. */
static void burst(const uint8_t *d, int w, int h, uint32_t t, uint32_t dur, uint8_t *out)
{
	int ox = (FX_W - w) / 2, oy = (FX_H - h) / 2;

	memset(out, 0, FX_W * FX_H);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			int l = pix(d, w, x, y);
			if (!l)
				continue;
			uint32_t hsh = hash32(burst_seed + y * w + x);
			int a = hsh & 1023;
			int speed = 5 + ((hsh >> 10) & 31);              // LEDs a second
			uint32_t life = dur / 2 + ((hsh >> 15) % (dur / 2 + 1));
			if (t >= life)
				continue;
			// a short glow before they leave
			uint32_t fly = t > 120 ? t - 120 : 0;
			int32_t dist = (int32_t)(speed * fly) * 66;      // Q16 LEDs: 65536 / 1000
			// half speed up and down: the display is only 11 LEDs high
			int nx = ox + x + (int)(((((int64_t)dist * fx_cos(a)) >> 14) + 0x8000) >> 16);
			int ny = oy + y + (int)(((((int64_t)dist * fx_sin(a)) >> 15) + 0x8000) >> 16);
			if (nx < 0 || nx >= FX_W || ny < 0 || ny >= FX_H)
				continue;
			int b = l - (int)(l * t / life);
			if (b < 1)
				b = 1;
			if (out[ny * FX_W + nx] < b)
				out[ny * FX_W + nx] = b;
		}
	}
}

static void plot(uint8_t *out, int x, int y, int l)
{
	if ((unsigned)x < FX_W && (unsigned)y < FX_H && out[y * FX_W + x] < l)
		out[y * FX_W + x] = l;
}

/* A line between two points given in 1/16 LED, with the light l. Where it
 * runs between two LEDs both get their share, so it has no steps. */
static void line(uint8_t *out, int x0, int y0, int x1, int y1, int l)
{
	x0 -= 8, y0 -= 8, x1 -= 8, y1 -= 8; // the LEDs' middles at whole numbers
	int dx = x1 - x0, dy = y1 - y0, t;
	int steep = (dy < 0 ? -dy : dy) > (dx < 0 ? -dx : dx);
	if (steep) {
		t = x0, x0 = y0, y0 = t;
		t = x1, x1 = y1, y1 = t;
	}
	if (x0 > x1) {
		t = x0, x0 = x1, x1 = t;
		t = y0, y0 = y1, y1 = t;
	}
	dx = x1 - x0;
	int grad = dx ? ((y1 - y0) << 12) / dx : 0;
	for (int x = (x0 + 8) >> 4; x <= (x1 + 8) >> 4; x++) {
		int y = y0 + (((x * 16 - x0) * grad) >> 12);
		int yi = y >> 4, f = y & 15;
		int a = (l * (16 - f) + 8) >> 4, b = (l * f + 8) >> 4;
		if (steep) {
			plot(out, yi, x, a);
			plot(out, yi + 1, x, b);
		} else {
			plot(out, x, yi, a);
			plot(out, x, yi + 1, b);
		}
	}
}

/* A cube of wire, half an edge h (1/16 LED) long, turned by ax, ay, az
 * about the three axes, its middle cx to the right of the display's.
 * Seen from 6 h away, so the near side is larger than the far side; near
 * edges are brighter than far ones. */
static void cube(uint8_t *out, int cx, int ax, int ay, int az, int h, int level)
{
	int px[8], py[8], pz[8];
	int sa = fx_sin(ax), ca = fx_cos(ax), sb = fx_sin(ay), cb = fx_cos(ay);
	int sg = fx_sin(az), cg = fx_cos(az);

	for (int v = 0; v < 8; v++) {
		int x = (v & 1) ? h : -h, y = (v & 2) ? h : -h, z = (v & 4) ? h : -h, t;
		t = (y * ca - z * sa) >> 14; z = (y * sa + z * ca) >> 14; y = t; // about x
		t = (x * cb + z * sb) >> 14; z = (z * cb - x * sb) >> 14; x = t; // about y
		t = (x * cg - y * sg) >> 14; y = (x * sg + y * cg) >> 14; x = t; // about z
		int k = (6 * h << 10) / (6 * h + z); // nearer is larger
		px[v] = FX_W * 8 + cx + ((x * k) >> 10);
		py[v] = FX_H * 8 + ((y * k) >> 10);
		pz[v] = z;
	}
	for (int a = 0; a < 8; a++) {
		for (int bit = 1; bit < 8; bit <<= 1) {
			int b = a ^ bit;
			if (a > b)
				continue;
			// the edge's middle is between -1.5 h (near) and 1.5 h (far)
			int zm = (pz[a] + pz[b]) / 2 + 3 * h / 2;
			int l = level - (level * 5 * zm) / (24 * h); // far: 3/8 of the light
			line(out, px[a], py[a], px[b], py[b], l < 2 ? 2 : l > level ? level : l);
		}
	}
}

/* A cube of wire somewhere in a room: its middle is ox, oy, oz (1/16 LED)
 * from the room's middle, oz away from the viewer, who stands dist in
 * front of that middle. What is nearer is larger and brighter: an edge
 * "range" in front of the middle has the full light, one as far behind it
 * 3/16 of it. */
static void cube_at(uint8_t *out, int ox, int oy, int oz, int ax, int ay, int az,
		int h, int level, int dist, int range)
{
	int px[8], py[8], pz[8];
	int sa = fx_sin(ax), ca = fx_cos(ax), sb = fx_sin(ay), cb = fx_cos(ay);
	int sg = fx_sin(az), cg = fx_cos(az);

	for (int v = 0; v < 8; v++) {
		int x = (v & 1) ? h : -h, y = (v & 2) ? h : -h, z = (v & 4) ? h : -h, t;
		t = (y * ca - z * sa) >> 14; z = (y * sa + z * ca) >> 14; y = t; // about x
		t = (x * cb + z * sb) >> 14; z = (z * cb - x * sb) >> 14; x = t; // about y
		t = (x * cg - y * sg) >> 14; y = (x * sg + y * cg) >> 14; x = t; // about z
		z += oz;
		int den = dist + z; // a corner at or behind the eye: as if just in front of it
		if (den < 4)
			den = 4;
		int k = (dist << 10) / den; // nearer is larger
		px[v] = FX_W * 8 + (((x + ox) * k) >> 10);
		py[v] = FX_H * 8 + (((y + oy) * k) >> 10);
		pz[v] = z;
	}
	for (int a = 0; a < 8; a++) {
		for (int bit = 1; bit < 8; bit <<= 1) {
			int b = a ^ bit;
			if (a > b)
				continue;
			int zm = (pz[a] + pz[b]) / 2 + range; // 0 nearest .. 2 range furthest
			int l = level - (level * 13 * zm) / (32 * range);
			line(out, px[a], py[a], px[b], py[b], l < 1 ? 1 : l > level ? level : l);
		}
	}
}

/* Like a bad signal on a picture tube: for a moment some rows jump
 * sideways, a pair tears, one goes weak or turns to noise, the picture
 * slips a line. Short bursts, clean picture in between. */
static void glitch(int strength, uint32_t now, uint8_t *out)
{
	if (now >= g_until) {
		if (g_burst_left) {
			g_burst_left--;
			g_active = 1;
			g_until = now + 50 + rnd_next() % 50;
			memset(g_shift, 0, sizeof(g_shift));
			memset(g_dim, 0, sizeof(g_dim));
			int k = 1 + rnd_next() % strength;
			for (int b = 0; b < k; b++) {
				int top = rnd_next() % FX_H;
				int dx = 2 + rnd_next() % (2 + 2 * k);
				if (rnd_next() & 1)
					dx = -dx;
				g_shift[top] = dx;
				if (top + 1 < FX_H && (rnd_next() & 1))
					g_shift[top + 1] = dx;
			}
			for (int y = 0; y < FX_H; y++) {
				if ((int)(rnd_next() % 100) < 4 * k)
					g_shift[y] += (int)(rnd_next() & 2) - 1;
				if ((int)(rnd_next() % 100) < 5 * k)
					g_dim[y] = 1 + (rnd_next() & 1);
			}
			g_noise = k >= 2 ? (int)(rnd_next() % FX_H) : -1;
			g_roll = (k == 3 && (rnd_next() & 1)) ? (int)(rnd_next() & 2) - 1 : 0;
		} else if (g_active) { // clean again for a while
			g_active = 0;
			g_until = now + 120 + rnd_next() % 280;
		} else {
			g_burst_left = 2 + rnd_next() % 3;
		}
	}
	if (!g_active)
		return;

	/* in place, to save RAM: rows are done in the order in which each one's
	 * source row is still untouched; the row that wraps around is kept */
	static uint8_t row[FX_W], wrap[FX_W];
	int up = g_roll >= 0; // source is the same row or the one below: go downwards
	memcpy(wrap, out + (up ? 0 : FX_H - 1) * FX_W, FX_W);
	for (int k = 0; k < FX_H; k++) {
		int y = up ? k : FX_H - 1 - k;
		int sy = y + g_roll;
		const uint8_t *s = (sy < 0 || sy >= FX_H) ? wrap : out + sy * FX_W;
		for (int x = 0; x < FX_W; x++) {
			int sx = x - g_shift[y];
			int v = (sx >= 0 && sx < FX_W) ? s[sx] : 0;
			if (y == g_noise) {
				uint32_t r = rnd_next() % 5;
				v = r < 2 ? 0 : r == 2 ? 3 : r == 3 ? 8 : 15;
			}
			row[x] = v >> g_dim[y];
		}
		memcpy(out + y * FX_W, row, FX_W);
	}
}

/* the step that is playing (for measuring over USB) */
int fx_step(void)
{
	return cur;
}

void fx_frame(uint32_t now, uint8_t *out)
{
	memset(out, 0, FX_W * FX_H);
	if (!sc)
		return;
	if (!started) {
		started = 1;
		cur = 0;
		t0 = now;
		burst_seed = rnd_next();
		g_until = 0;
		g_active = 0;
		g_burst_left = 0;
	}
	const uint8_t *st;
	uint32_t dur;
	for (;;) { // the step that "now" falls in
		st = sc + 4 + nimg * 4 + cur * STEP_SIZE;
		dur = st[2] | (st[3] << 8);
		if (now - t0 < dur)
			break;
		if (!st[0] && dur == 0xffff) { // "stop": dark, and the scene does not go on
			t0 = now - 1000;           // (K_DARK is 0)
			break;
		}
		t0 += dur;
		if (++cur >= nsteps)
			cur = 0;
		burst_seed = rnd_next();
		g_until = 0;
		g_active = 0;
		g_burst_left = 0;
	}
	uint32_t t = now - t0;
	/* only the steps that show a picture have one in st[1]: the drawn
	 * ones use that byte for other things */
	int w = 0, h = 0;
	const uint8_t *d = 0;
	if (st[0] == K_VIEW || st[0] == K_BURST || st[0] == K_HINGE || st[0] == K_SINE
			|| st[0] == K_CRUSH || st[0] == K_STROBE)
		d = img(st[1], &w, &h);

	if (st[0] == K_BURST) {
		burst(d, w, h, t, dur, out);
	} else if (st[0] == K_VIEW) {
		int u = (int)((t << 12) / dur); // 0..4095
		int ls = rd16(st + 4) + (((rd16(st + 6) - rd16(st + 4)) * u) >> 12);
		int ang = rd16(st + 8) + (((rd16(st + 10) - rd16(st + 8)) * u) >> 12);
		int px = 0, py = 0;
		/* F_PAN and F_CROSS together: the view's middle goes from (st[12],
		 * st[13]) to (st[14], st[16]), whole pixels off the picture's middle
		 * (signed), in step with the width of what is seen: a zoom about a
		 * fixed point that need not be the picture's middle (2026-12-29) */
		int pan2 = (st[15] & (F_PAN | F_CROSS)) == (F_PAN | F_CROSS);
		if (pan2) {
			int32_t es = fx_exp2(-rd16(st + 4)) >> 4, ee = fx_exp2(-rd16(st + 6)) >> 4;
			int32_t num = es - (int32_t)(fx_exp2(-ls) >> 4), den = es - ee;
			while (den >= (1 << 18) || den <= -(1 << 18))
				den >>= 1, num >>= 1;
			/* 0 at the start, 4096 at the end. Without a zoom it is a plain
			 * slide: slow at both ends, fastest half way */
			int g = den ? (num << 12) / den : (((u * u) >> 12) * (12288 - 2 * u)) >> 12;
			g = g < 0 ? 0 : g > 4096 ? 4096 : g;
			px = 4 * (int8_t)st[12] + ((((int8_t)st[14] - (int8_t)st[12]) * 4 * g) >> 12);
			py = 4 * (int8_t)st[13] + ((((int8_t)st[16] - (int8_t)st[13]) * 4 * g) >> 12);
		}
		if (st[14] && !pan2) {
			int lap = (u * st[14]) >> 2; // 1/1024 turns along the figure 8
			px = -((st[12] * fx_cos(lap)) >> 14);
			py = (st[13] * fx_sin(2 * lap)) >> 14;
			ang += (st[16] * 4 * fx_cos(2 * lap)) >> 14;
		}
		if ((st[15] & F_PAN) && !pan2) {
			/* from (st[12], st[13]) half pixels off the picture's middle
			 * (signed) to the middle, in step with the width of what is
			 * seen, so the starting point stays in sight while zooming out */
			int32_t e0 = fx_exp2(-rd16(st + 4)) >> 4, e1 = fx_exp2(-rd16(st + 6)) >> 4;
			if (e0 > e1) { // zooming in: off the middle at the end instead
				int32_t sw = e0;
				e0 = e1;
				e1 = sw;
			}
			int32_t num = e1 - (int32_t)(fx_exp2(-ls) >> 4), den = e1 - e0;
			while (den >= (1 << 18) || den <= -(1 << 18))
				den >>= 1, num >>= 1;
			int f = den ? (num << 12) / den : 0; // 4096 at the start, 0 at the end
			f = f < 0 ? 0 : f > 4096 ? 4096 : f;
			px = ((int8_t)st[12] * 2 * f) >> 12;
			py = ((int8_t)st[13] * 2 * f) >> 12;
		}
		if ((st[15] & F_CROSS) && !pan2) // from st[12] quarter pixels left of the middle to as far right
			px = (st[12] * (2048 - u)) >> 11;
		view(d, w, h, ls, ang, px, py, st[18] ? st[18] : 16, st[15] & F_TILE, 0, out);
		if (st[15] & F_TWIN) // once more, turned (and flying) the other way, on top
			view(d, w, h, ls, -ang, (st[15] & F_CROSS) ? -px : px, py, st[18] ? st[18] : 16, st[15] & F_TILE, 1, out);
		if ((st[15] & F_TWIN) && (st[15] & F_THIRD)) // and one that stays upright
			view(d, w, h, ls, 0, 0, py, st[18] ? st[18] : 16, st[15] & F_TILE, 1, out);
		if (st[17])
			glitch(st[17] > 3 ? 3 : st[17], now, out);
	}
	if (st[0] == K_MOIRE) {
		// the two middles run on different loops, st[14] times in this step
		int a = (int)(((uint64_t)t << 10) / dur) * (st[14] ? st[14] : 1);
		int c1x = FX_W + ((30 * fx_cos(a)) >> 14);
		int c1y = FX_H + ((14 * fx_sin(2 * a)) >> 14);
		int c2x = FX_W + ((34 * fx_cos(a + 400)) >> 14);
		int c2y = FX_H + ((12 * fx_sin(3 * a + 150)) >> 14);
		int wd = st[12] ? st[12] : 6;
		moire_points(c1x, c1y, c2x, c2y, 256 / wd, st[13] > 15 ? 15 : st[13], out);
	}
	if (st[0] == K_HINGE) {
		/* the picture swings like a door about the upright line through
		 * its middle: first its left side comes towards the viewer,
		 * then its right side, st[14] times; what is nearer is larger
		 * and brighter */
		int16_t us[2 * FX_W], ks[2 * FX_W];
		uint8_t sh[FX_W];
		int amax = st[12] ? st[12] : 142, dq = (st[13] ? st[13] : 60) * 4; // viewer's distance, quarter LEDs
		int zq = st[16] ? st[16] : 48, gain = st[18] ? st[18] : 16;
		int th = (amax * fx_sin((int)((t * 1024 * (st[14] ? st[14] : 2)) / dur))) >> 14;
		int sn = fx_sin(th), cs = fx_cos(th);
		if (st[17]) { // lying down: first the top comes towards the viewer, then the bottom
			for (int sy = 0; sy < 2 * FX_H; sy++) {
				int ys = 2 * sy + 1 - 2 * FX_H;
				int den = (dq * cs - ys * sn) >> 6;
				us[sy] = -1;
				ks[sy] = 0;
				int k = 256;
				if (den > 0) {
					int v = (ys * dq * 256) / den;
					k = ((dq + ((v * sn) >> 14)) * 256) / dq;
					int pv = h * 8 + (v * 256) / zq;
					if (v > -2000 && v < 2000 && pv >= 0 && pv < 32000 && k > 0 && k < 2048) {
						us[sy] = pv;
						ks[sy] = (k * 64) / zq;
					}
				}
				if (sy & 1) {
					int l = 13 - (((k - 256) * 24) >> 8);
					l = l < 3 ? 3 : l > 16 ? 16 : l;
					sh[sy >> 1] = (l * gain) >> 4;
				}
			}
			hinge_rows(d, w, h, us, ks, sh, out);
		} else {
		for (int sx = 0; sx < 2 * FX_W; sx++) {
			int xs = 2 * sx + 1 - 2 * FX_W; // quarter LEDs from the middle
			int den = (dq * cs - xs * sn) >> 6; // Q8
			us[sx] = -1;
			ks[sx] = 0;
			int k = 256;
			if (den > 0) {
				int u = (xs * dq * 256) / den; // on the door, quarter LEDs
				k = ((dq + ((u * sn) >> 14)) * 256) / dq; // 256 at the hinge, less when nearer
				int pu = w * 8 + (u * 256) / zq;
				if (u > -2000 && u < 2000 && pu >= 0 && pu < 32000 && k > 0) {
					us[sx] = pu;
					ks[sx] = (k * 64) / zq;
				}
			}
			if (sx & 1) {
				int l = 13 - (((k - 256) * 24) >> 8);
				l = l < 3 ? 3 : l > 16 ? 16 : l;
				sh[sx >> 1] = (l * gain) >> 4;
			}
		}
		hinge_points(d, w, h, us, ks, 0, sh, out);
		}
	}
	if (st[0] == K_SINE) {
		/* the picture (a line of text) runs through from right to left
		 * during the step, riding on a wave that runs along the display */
		int16_t us[2 * FX_W], ks[2 * FX_W], vs[2 * FX_W];
		uint8_t sh[FX_W];
		int zq = st[16] ? st[16] : 45, gain = st[18] ? st[18] : 16;
		int amp = st[12], wl = st[13] ? st[13] : 22, sp = st[14] ? st[14] : 8;
		// way to go, 1/16 LED: the display's width and the picture's
		int32_t p = (int32_t)(((uint64_t)t * (FX_W * 16 + (w * 16 * zq >> 6) + 16)) / dur);
		int astep = (1024 << 8) / (wl * 4), a0 = (int)(t * sp >> 3);
		for (int sx = 0; sx < 2 * FX_W; sx++) {
			// 1/16 LED from the picture's left edge, then 1/16 pixel
			int32_t u = ((2 * sx + 1) * 4 - (FX_W * 16 - p)) * 64 / zq;
			us[sx] = u < 0 || u > 32000 ? -1 : u;
			ks[sx] = 16384 / zq;
			int off = (amp * fx_sin(a0 + (((2 * sx + 1) * astep) >> 8))) >> 14; // 1/16 LED upwards
			vs[sx] = h * 128 + off * 1024 / zq;
			sh[sx >> 1] = gain;
		}
		hinge_points(d, w, h, us, ks, vs, sh, out);
	}
	if (st[0] == K_WAVE) {
		int cell = st[12] ? st[12] : 8, sp = st[14] ? st[14] : 8;
		wave_points(256 / cell, st[16], (int)(t * sp >> 3), (int)(t * sp >> 9),
				st[13] > 15 ? 15 : st[13], out);
	}
	if (st[0] == K_CUBES && st[17] == 5) {
		/* four cubes on a ring that turns about the upright line through
		 * the display's middle, st[14] times; seen from three ring radii
		 * away and a little from above, so the far ones are smaller,
		 * higher and darker. Each cube turns its own way. */
		int h = st[12] ? st[12] : 30, level = st[13] > 15 || !st[13] ? 15 : st[13];
		int laps = st[14] ? st[14] : 1, sp = st[16] ? st[16] : 8;
		int R = rd16(st + 4) > 0 ? rd16(st + 4) : 224;
		int a = (int)(t * sp >> 5);
		int th0 = (int)(((uint64_t)t * 1024 * laps) / dur);
		for (int i = 0; i < 4; i++) {
			int th = th0 + i * 256;
			int ox = (R * fx_sin(th)) >> 14, oz = (R * fx_cos(th)) >> 14;
			cube_at(out, ox, -((oz + R) * 12) / R, oz, a * 3 / 2 + i * 130, a * 2 + i * 200,
					a / 2 + i * 77, h, level, 3 * R, R + 3 * h / 2);
		}
	}
	if (st[0] == K_CUBES && st[17] != 5) {
		/* two cubes fly at each other, meet in the middle and bounce
		 * back, st[14] times; each turns its own way */
		int h = st[12] ? st[12] : 38, level = st[13] > 15 ? 15 : st[13];
		int n = st[14] ? st[14] : 4, sp = st[16] ? st[16] : 8;
		int c = fx_cos((int)(((uint64_t)t * 512 * n) / dur)); // one half turn per bounce
		if (c < 0)
			c = -c;
		// at the meeting their corners just pass into each other
		int three = st[17] == 3; // a third cube stands in the middle and is hit from both sides
		int near = three ? 2 * h : h, far = FX_W * 8 - 2 * h;
		int cx = near + (((far - near) * c) >> 14);
		int a = (int)(t * sp >> 5); // 1/1024 turns: a quarter turn a second at sp = 8
		if (st[17] == 4) {
			/* four in a row, passing the push on like the balls of a
			 * cradle: the inner two meet in the middle, fly back and
			 * hit the outer two, which fly out (half out of the
			 * display), come back and hit the inner two again. All at
			 * one speed; st[14] rounds. */
			int rin = 3 * h, din = 2 * h, rout = 5 * h, dout = FX_W * 8 - rout;
			if (dout < h)
				dout = h;
			int total = 2 * (din + dout);
			int u = (int)(((uint32_t)t * n * total / dur) % total); // below 2^31: t < 65536, n <= 40, total < 704
			int ci = rin, co = rout;
			if (u < din)
				ci = rin - u;
			else if (u < 2 * din)
				ci = h + u - din;
			else if (u < 2 * din + dout)
				co = rout + u - 2 * din;
			else
				co = rout + total - u;
			cube(out, -co, 500 + a * 5 / 4, 200 - a * 2, a, h, level);
			cube(out, co, 700 - a * 3 / 2, a * 5 / 4, 350 - a, h, level);
			cx = ci;
		}
		cube(out, -cx, a * 3 / 2, a * 2, a / 2, h, level);
		cube(out, cx, 300 - a * 2, 100 - a * 3 / 2, a * 2 / 3, h, level);
		if (three) {
			// it swells for a moment when it is hit
			int hit = c < 4096 ? 4096 - c : 0; // 0..4096
			cube(out, 0, 150 + a, 400 - a * 5 / 4, -a, h + ((h * hit) >> 14), level);
		}
	}
	if (st[0] == K_TUNNEL) {
		int16_t ls[8], lc[8];
		uint32_t thr[TUNNEL_RINGS];
		uint8_t lev[TUNNEL_RINGS + 1];
		int16_t ox[TUNNEL_RINGS], oy[TUNNEL_RINGS];
		int nl = st[12] ? (st[12] > 8 ? 8 : st[12]) : 6;
		int level = st[13] > 15 ? 15 : st[13];
		int sp = st[14] ? st[14] : 8, tw = (int8_t)st[16];
		int rot = (int)((int32_t)t * tw >> 7); // the walls turn
		for (int l = 0; l < nl; l++) {
			ls[l] = fx_sin(rot + l * 512 / nl);
			lc[l] = fx_cos(rot + l * 512 / nl);
		}
		// the far end wanders in a lying figure 8, st[17] times
		int a = (int)(((uint64_t)t << 10) / dur) * (st[17] ? st[17] : 1);
		int fx = 2 * FX_W + ((56 * fx_cos(a)) >> 14), fy = 2 * FX_H + ((12 * fx_sin(2 * a)) >> 14);
		/* each ring is wider than the one inside it by the same factor,
		 * chosen so that the squares are as deep as they are wide:
		 * log2(factor) * 256 = 1160 / nl. They move outwards: flying in. */
		int step = 1160 / nl;
		int full = ((st[18] & 63) ? (st[18] & 63) : 16) * 2; // quarter LEDs (the top two bits are the glitch)
		uint32_t ph = t * sp >> 4; // 256 = one ring
		int nr = 0;
		for (; nr < TUNNEL_RINGS; nr++) {
			int lg = (int)(((nr * 256 + (ph & 255)) * step) >> 8); // log2(radius) * 256
			if (lg >= 7 * 256 + 200) // beyond the display from anywhere on it
				break;
			uint32_t r = fx_exp2(lg) >> 16; // quarter LEDs
			thr[nr] = fx_exp2(2 * lg) >> 16;
			// darker the further in: full light only st[18] half LEDs out
			// st[1] = 2: with the square of the distance, so the middle is
			// darker and the light rises faster towards the outside
			// st[1] = 3: with its cube, steeper still
			lev[nr] = (int)r >= full ? level :
					st[1] == 3 ? (int)(r * r * r * level) / (full * full * full) :
					st[1] == 2 ? (int)(r * r * level) / (full * full) : (int)(r * level) / full;
			/* a ring's middle: at the far end while it is small, at the
			 * display's middle once it is 24 LEDs across (lg = 6.5 * 256);
			 * in between along a curve that leaves the far end gently */
			int k = lg >= 1664 ? 256 : (lg * lg) / 10816; // 0..256
			ox[nr] = fx + (((2 * FX_W - fx) * k) >> 8);
			oy[nr] = fy + (((2 * FX_H - fy) * k) >> 8);
		}
		lev[nr] = level;
		tunnel_points(fx, fy, ox, oy, thr, lev, nr, ph >> 8, ls, lc, nl, out);
	}
	if (st[0] == K_PLASMA) {
		int sp = st[14] ? st[14] : 8; // speed, 8 = normal
		int32_t ph[4] = { (int32_t)(t * sp >> 5), -(int32_t)(t * sp * 3 >> 7),
				(int32_t)(t * sp * 5 >> 8), -(int32_t)(t * sp * 7 >> 8) };
		int a = (int)(t * sp >> 6);
		plasma_points(ph, st[12] ? st[12] : 8, FX_W + ((36 * fx_cos(a)) >> 14),
				FX_H + ((16 * fx_sin(a + a / 2)) >> 14), st[13] > 15 ? 15 : st[13], out);
	}
	if (st[0] == K_CRUSH) {
		/* width from the whole picture down to one LED, slowly at first
		 * and ever faster; the light grows with the root of the squeeze */
		int u = (int)((t << 12) / dur), e = (u * u) >> 12; // 0..4096
		int across = st[17] ? h : w; // st[17] = 1: from the top and the bottom, down to one row
		int smin = 4096 / (across > 0 ? across : 1);
		int s = 4096 - ((e * (4096 - smin)) >> 12);    // width, 4096 = whole
		int32_t span = (256 * 4096) / s;
		int gain = (int)(root((uint32_t)span) * (st[18] ? st[18] : 16)) >> 4;
		if (st[17])
			crush_rows(d, w, h, span, gain, out);
		else
			crush_points(d, w, h, span, gain, out);
	}
	if (st[0] == K_STARS) {
		/* stars drifting from right to left in three layers: the far
		 * ones dim and slow, the near ones bright and fast (6, 12 and 24
		 * LEDs a second at speed 8). Where each one is follows from its
		 * number alone; positions in 1/16 LED, shared between two LEDs. */
		int n = st[12] ? st[12] : 40, sp = st[14] ? st[14] : 8;
		int level = st[13] < 1 || st[13] > 15 ? 15 : st[13];
		for (int i = 0; st[16] == 1 && i < n; i++) {
			/* st[16] = 1: a flight into the display's middle. Each star
			 * has its own line out of the middle and comes nearer all
			 * the time (z from 1024, far, to 1, here; one passage in 2 s
			 * at speed 8): it leaves the middle slowly and dim, and
			 * races off the edge bright. Shared between four LEDs. */
			uint32_t hs = hash32((uint32_t)i * 2654435761u + 977);
			int x0 = (int)(hs & 1023) - 512, y0 = (int)((hs >> 10) & 255) - 128;
			int z = 1024 - (int)((((hs >> 18) & 1023) + (t * sp >> 4)) & 1023);
			int sx = FX_W * 8 - 8 + (x0 * 256) / z, sy = FX_H * 8 - 8 + (y0 * 256) / z; // 1/16 LED
			if (sx < 0 || sy < 0 || sx >= (FX_W - 1) * 16 || sy >= (FX_H - 1) * 16)
				continue;
			// dark at the far end, the light grows with the square of the way come
			int u = 1024 - z, lev = (level * ((u * u) >> 10) + 384) / 640;
			if (lev > level)
				lev = level;
			if (!lev)
				continue;
			int x = sx >> 4, fx = sx & 15, y = sy >> 4, fy = sy & 15;
			for (int k = 0; k < 4; k++) {
				int wgt = ((k & 1) ? fx : 16 - fx) * ((k & 2) ? fy : 16 - fy);
				int l = (lev * wgt + 128) >> 8;
				uint8_t *q = out + (y + (k >> 1)) * FX_W + x + (k & 1);
				if (l > *q)
					*q = l;
			}
		}
		for (int i = 0; st[16] != 1 && i < n; i++) {
			uint32_t hs = hash32((uint32_t)i * 2654435761u + 977);
			int layer = hs % 3, y = (hs >> 4) % FX_H;
			uint32_t moved = (t * (12u << layer) * sp) / 1000;
			int p = (int)(((hs >> 8) % (FX_W * 16) + FX_W * 16 - moved % (FX_W * 16)) % (FX_W * 16));
			int x = p >> 4, f = p & 15, lev = (level * (layer + 1) + 1) / 3;
			uint8_t *q = out + y * FX_W;
			int a = (lev * (16 - f) + 8) >> 4, b = (lev * f + 8) >> 4, x1 = x + 1 < FX_W ? x + 1 : 0;
			if (a > q[x])
				q[x] = a;
			if (b > q[x1])
				q[x1] = b;
		}
	}
	if (st[0] == K_STROBE) {
		/* the picture, still and in the middle, flashing: lit for the
		 * first st[13] sixteenths of every st[12] * 10 ms, dark for the rest */
		uint32_t per = (st[12] ? st[12] : 16) * 10;
		if (t % per < (per * (st[13] ? st[13] : 8)) / 16) {
			int ox = (FX_W - w) / 2, oy = (FX_H - h) / 2;
			for (int y = 0; y < h; y++)
				for (int x = 0; x < w; x++)
					if (x + ox >= 0 && x + ox < FX_W && y + oy >= 0 && y + oy < FX_H)
						out[(y + oy) * FX_W + x + ox] = pix(d, w, x, y);
		}
	}
	if (st[0] == K_MANDEL) {
		/* a zoom into the Mandelbrot set at the point in bytes 4-7 (real)
		 * and 8-11 (imaginary), Q28: the display is 4 / 2^z wide, z from
		 * st[12] / 16 at the start to st[16] / 16 at the end */
		int32_t cr = (int32_t)(st[4] | (st[5] << 8) | (st[6] << 16) | ((uint32_t)st[7] << 24));
		int32_t ci = (int32_t)(st[8] | (st[9] << 8) | (st[10] << 16) | ((uint32_t)st[11] << 24));
		int u = (int)((t << 12) / dur);
		int zl = st[12] * 16 + ((((int)st[16] - (int)st[12]) * 16 * u) >> 12); // octaves * 256
		// 2^-z in two parts, so that the last bits are not lost deep in
		int32_t step = (int32_t)(((int64_t)(((int64_t)4 << 28) / FX_W) * fx_exp2(-(zl & 255))) >> (16 + (zl >> 8)));
		const uint8_t *o = 0;
		int ow = 0, oh = 0;
		if (st[19] && !(st[15] & F_SCROLL))
			o = img(st[19] - 1, &ow, &oh);
		mandel_points(cr - ((FX_W - 1) * step) / 2, ci - ((FX_H - 1) * step) / 2, step,
				st[14] ? st[14] : 48, st[13] < 2 || st[13] > 15 ? 9 : st[13], o, ow, oh, out);
	}
	if (st[0] == K_RASTER) {
		/* raster bars: level bars across the whole display, brightest
		 * along their middle line, each bouncing up and down on a sine,
		 * one behind the other in time. Heights in 1/16 LED, so a bar
		 * moves smoothly between the rows. */
		int n = st[12] ? st[12] : 3, level = st[13] < 1 || st[13] > 15 ? 9 : st[13];
		int sp = st[14] ? st[14] : 8, hw = st[16] ? st[16] : 40;
		int ph = (int)((t * sp * 87) >> 10); // one bounce in 1.5 s at speed 8
		int amp = FX_H * 8 - 16;
		for (int i = 0; i < n; i++) {
			int cy = FX_H * 8 - 8 + ((amp * fx_sin(ph - i * (1024 / (n + 2)))) >> 14);
			for (int y = 0; y < FX_H; y++) {
				int d = y * 16 - cy;
				if (d < 0)
					d = -d;
				if (d >= hw)
					continue;
				int l = (level * (hw - d) + hw / 2) / hw;
				if (l > out[y * FX_W])
					memset(out + y * FX_W, l, FX_W);
			}
		}
	}
	if (st[0] == K_GRAD) {
		int len = st[12] ? st[12] : FX_W; // LEDs per wave
		int sp = st[14] ? st[14] : 8;     // speed, 8 = one wave passes in 2 s
		grad_points(1024 / len, (int8_t)st[16], (int)(t * sp >> 4),
				st[13] < 2 || st[13] > 15 ? 15 : st[13], out);
	}
	if (st[19] && (st[15] & F_SCROLL) && (st[0] == K_PLASMA || st[0] == K_MOIRE || st[0] == K_TUNNEL || st[0] == K_WAVE || st[0] == K_GRAD || st[0] == K_RASTER || st[0] == K_STARS || st[0] == K_VIEW)) {
		/* the top picture runs through from right to left, in steps of
		 * 1/16 LED: after "wait" ms its first column enters on the right,
		 * "tail" ms before the end its last one has left on the left */
		int ow, oh;
		const uint8_t *o = img(st[19] - 1, &ow, &oh);
		uint32_t wait = st[4] | (st[5] << 8), tail = st[6] | (st[7] << 8);
		if (st[0] == K_VIEW) // these bytes are its zoom: the text takes the whole step
			wait = tail = 0;
		if (wait + tail < dur && t >= wait && t < dur - tail) {
			// 16ths of an LED between the picture's left edge and the display's
			int32_t pos = (int32_t)(((uint64_t)(t - wait) * (ow + FX_W) * 16) / (dur - wait - tail))
					- FX_W * 16;
			int f = pos & 15, first = pos >> 4; // picture column under display column 0
			int oy = (FX_H - oh) / 2;
			for (int y = 0; y < oh; y++) {
				if (y + oy < 0 || y + oy >= FX_H)
					continue;
				uint8_t *q = out + (y + oy) * FX_W;
				for (int x = 0; x < FX_W; x++) {
					int c = first + x;
					int p0 = (c >= 0 && c < ow) ? pix(o, ow, c, y) : 0;
					int p1 = (c + 1 >= 0 && c + 1 < ow) ? pix(o, ow, c + 1, y) : 0;
					if (!p0 && !p1)
						continue; // nothing of the picture here
					if (st[15] & F_CUT) { // the picture takes the light away
						int cov = (p0 * (16 - f) + p1 * f + 8) >> 4; // 0..15
						q[x] = (q[x] * (15 - cov) * 273 + 2048) >> 12;
						continue;
					}
					// where the picture is empty the background counts
					q[x] = ((p0 ? p0 : q[x]) * (16 - f) + (p1 ? p1 : q[x]) * f + 8) >> 4;
				}
			}
		}
	} else
	if (st[19] && st[0] != K_DARK) {
		/* a second picture on top, still and in the middle: its lit
		 * pixels replace what is underneath */
		int ow, oh;
		const uint8_t *o = img(st[19] - 1, &ow, &oh);
		int ox = (FX_W - ow) / 2, oy = (FX_H - oh) / 2;
		for (int y = 0; y < oh; y++) {
			if (y + oy < 0 || y + oy >= FX_H)
				continue;
			for (int x = 0; x < ow; x++) {
				int l = pix(o, ow, x, y);
				if (!l || x + ox < 0 || x + ox >= FX_W)
					continue;
				uint8_t *q = out + (y + oy) * FX_W + x + ox;
				/* "through": a lit pixel of the top picture loses part of
				 * its light where the step left the LED dark, so the
				 * pattern underneath runs on across the picture */
				if ((st[15] & F_THROUGH) && l > 1 && !*q)
					l = l > 8 ? l - 6 : 2;
				if (st[15] & F_CUT)
					l = (*q * (15 - l) * 273 + 2048) >> 12;
				*q = l;
			}
		}
	}
	/* Drawn steps have no use for the gain byte: its top two bits are the
	 * strength of the glitch laid over the finished picture, text and
	 * all (2026-12-29; view steps have their own byte for it) */
	if ((st[18] >> 6) && (st[0] == K_PLASMA || st[0] == K_MOIRE || st[0] == K_TUNNEL || st[0] == K_CUBES
			|| st[0] == K_WAVE || st[0] == K_GRAD || st[0] == K_STARS || st[0] == K_RASTER || st[0] == K_MANDEL))
		glitch(st[18] >> 6, now, out);
	/* The scene's fade (byte 3, units of 10 ms): a step that follows a
	 * dark one comes up out of the dark over that time, one that a dark
	 * one follows goes down into it. Steps that follow each other
	 * directly are left alone. */
	uint32_t fd = sc[3] * 10;
	if (fd && st[0] != K_DARK) {
		const uint8_t *all = sc + 4 + nimg * 4;
		uint32_t f = 256;
		if (all[(cur ? cur - 1 : nsteps - 1) * STEP_SIZE] == K_DARK && t < fd)
			f = (t << 8) / fd;
		if (all[(cur + 1 < nsteps ? cur + 1 : 0) * STEP_SIZE] == K_DARK && dur - t < fd) {
			uint32_t g = ((dur - t) << 8) / fd;
			if (g < f)
				f = g;
		}
		if (f < 256)
			for (int i = 0; i < FX_W * FX_H; i++)
				out[i] = (out[i] * f + 128) >> 8;
	}
}
