// SPDX-License-Identifier: MIT
//
// The pixel work of cheip-camera for Xiaomi Redmi Note 7 (xiaomi-lavender):
// SDM660 CAMSS delivers packed 10-bit MIPI Bayer frames (GRBG on rear S5KGM1,
// BGGR on front OV13855). Built with no libc (-fno-builtin -nostdlib) so the
// same file compiles for Alpine musl or host tests.
#include <stdint.h>

#define LUT_MAX 4095

// Byte offset in the rotated (quarter turns counter-clockwise: 1 or 3) and
// optionally mirrored RGB24 output for source pixel (y, x) of an h x w frame.
static inline int32_t place(int y, int x, int h, int w, int rot, int mirror)
{
	int row = rot == 1 ? w - 1 - x : x;
	int col = rot == 1 ? y : h - 1 - y;

	if (mirror)
		col = h - 1 - col;
	return (int32_t)(row * h + col) * 3;
}

// Apply 3x3 colour matrix (1/1024 fixed-point, including WB) and tone LUT.
static inline void colour(const int32_t *m, const uint8_t *gamma, int r, int g,
			  int b, int shift, uint8_t *out)
{
	for (int i = 0; i < 3; i++, m += 3) {
		int32_t v = (m[0] * r + m[1] * g + m[2] * b) >> shift;

		out[i] = gamma[v < 0 ? 0 : v > LUT_MAX ? LUT_MAX : v];
	}
}

// Live preview: one RGB pixel per 2x2 Bayer cell (half size each way).
// bayer=0: GRBG (S5KGM1 rear), bayer=1: BGGR (OV13855 front).
// Processes output rows y0..y1 so multiple threads can run concurrently.
void isp_preview(const uint8_t *src, int stride, int w, int h, const int32_t *m,
		 const uint8_t *gamma, int black, int rot, int mirror, int bayer,
		 uint8_t *out, int y0, int y1)
{
	int ow = w / 2, oh = h / 2;

	for (int x0 = 0; x0 < ow; x0 += 32) {
		int x1 = x0 + 32 < ow ? x0 + 32 : ow;

		for (int y = y0; y < y1; y++) {
			const uint8_t *a = src + (int32_t)(2 * y) * stride + x0 / 2 * 5;
			const uint8_t *c = a + stride;

			for (int x = x0; x < x1; x += 2, a += 5, c += 5) {
				for (int k = 0; k < 2; k++) {
					int p = 2 * k;
					int p00 = (a[p] << 2) | ((a[4] >> (2 * p)) & 3);
					int p01 = (a[p + 1] << 2) | ((a[4] >> (2 * p + 2)) & 3);
					int p10 = (c[p] << 2) | ((c[4] >> (2 * p)) & 3);
					int p11 = (c[p + 1] << 2) | ((c[4] >> (2 * p + 2)) & 3);
					int r = bayer ? p11 : p01;
					int bl = bayer ? p00 : p10;
					int g = (bayer ? (p01 + p10) : (p00 + p11)) >> 1;

					colour(m, gamma, r - black, g - black, bl - black, 10,
					       out + place(y, x + k, oh, ow, rot, mirror));
				}
			}
		}
	}
}

// Unpack 10-bit MIPI RAW10 packed lines into 16-bit samples.
void isp_unpack(const uint8_t *src, int stride, int w, int h, uint16_t *dst)
{
	for (int y = 0; y < h; y++) {
		const uint8_t *a = src + (int32_t)y * stride;

		for (int x = 0; x < w; x += 4, a += 5)
			for (int p = 0; p < 4; p++)
				*dst++ = (a[p] << 2) | ((a[4] >> (2 * p)) & 3);
	}
}

// Accumulate an aligned burst frame (dx, dy even) with ghost rejection.
void isp_add(const uint16_t *ref, const uint16_t *frame, int w, int h, int dx,
	     int dy, uint16_t *sum)
{
	for (int y = 0; y < h; y++) {
		int sy = y + dy;

		for (int x = 0; x < w; x++, ref++, sum++) {
			int sx = x + dx, v = *ref;

			if (sy >= 0 && sy < h && sx >= 0 && sx < w) {
				int f = frame[(int32_t)sy * w + sx];
				int d = f > v ? f - v : v - f;

				if (d <= 24 + (v >> 3))
					v = f;
			}
			*sum = (uint16_t)(*sum + v);
		}
	}
}

// Reflection preserving Bayer phase parity (requires even w, h).
static inline int edge(int i, int n)
{
	return i < 0 ? -i : i >= n ? 2 * n - 2 - i : i;
}

// Full-resolution Malvar-He-Cutler demosaic over n accumulated frames (rows y0..y1).
// bayer=0: GRBG (S5KGM1 rear), bayer=1: BGGR (OV13855 front).
void isp_photo(const uint16_t *sum, int n, int w, int h, const int32_t *m,
	       const uint8_t *gamma, int black, int rot, int bayer, uint8_t *out,
	       int y0, int y1)
{
	int32_t scale = (4 << 16) / n;

	for (int y = y0; y < y1; y++) {
		const uint16_t *row[5];
		int r_row = bayer ? (y & 1) : !(y & 1);

		for (int k = 0; k < 5; k++)
			row[k] = sum + (int32_t)edge(y + k - 2, h) * w;
		for (int x = 0; x < w; x++) {
			int xx[5], p[5][5];

			for (int k = 0; k < 5; k++)
				xx[k] = edge(x + k - 2, w);
#define AT(j, i) ((int)(((uint32_t)row[j][xx[i]] * (uint32_t)scale) >> 16))
			p[2][2] = AT(2, 2);
			p[1][2] = AT(1, 2); p[3][2] = AT(3, 2);
			p[2][1] = AT(2, 1); p[2][3] = AT(2, 3);
			p[0][2] = AT(0, 2); p[4][2] = AT(4, 2);
			p[2][0] = AT(2, 0); p[2][4] = AT(2, 4);
			p[1][1] = AT(1, 1); p[1][3] = AT(1, 3);
			p[3][1] = AT(3, 1); p[3][3] = AT(3, 3);
#undef AT
			int c = p[2][2];
			int ns = p[1][2] + p[3][2], ew = p[2][1] + p[2][3];
			int ns2 = p[0][2] + p[4][2], ew2 = p[2][0] + p[2][4];
			int dg = p[1][1] + p[1][3] + p[3][1] + p[3][3];
			int r, g, b;
			int green = bayer ? ((y & 1) != (x & 1)) : ((y & 1) == (x & 1));

			if (green) {
				int hor = (10 * c + 8 * ew - 2 * dg - 2 * ew2 + ns2) >> 4;
				int ver = (10 * c + 8 * ns - 2 * dg - 2 * ns2 + ew2) >> 4;

				g = c;
				r = r_row ? hor : ver;
				b = r_row ? ver : hor;
			} else {
				int other = (12 * c + 4 * dg - 3 * (ns2 + ew2)) >> 4;

				g = (8 * c + 4 * (ns + ew) - 2 * (ns2 + ew2)) >> 4;
				r = r_row ? c : other;
				b = r_row ? other : c;
			}
			colour(m, gamma, r - 4 * black, g - 4 * black, b - 4 * black,
			       12, out + place(y, x, h, w, rot, 0));
		}
	}
}
