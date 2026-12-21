/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <math.h>
#include "main/search.h"

#define CAP_RATE_HZ 16e6 /* CAP rate code 6 */

static void unpack(const unsigned char *data, int count, uint32_t *words)
{
	for (int i = 0; i < count; i++, data += 4)
		words[i] = data[0] | (data[1] << 8) | ((data[2] & 15) << 16);
}

/* Moves a signal that sits shift_hz above the tuned frequency down to the centre, in place.
 * The search only looks near the centre, and the tuner takes whole MHz: this reaches a cell
 * whose centre is in between.
 * Bits 19:10 are taken as the real part and bits 9:0 as the imaginary part, as cs_decimate
 * does, so shift_hz has the sign of the cfo_hz the search reports.
 * The mean (the LO leak at 0 Hz) is removed first: mixed, it would land at -shift_hz, inside
 * the decimator's passband. The result is rounded back to the 10-bit fields. */
static void shift_words(uint32_t *words, int count, double shift_hz)
{
	double mr = 0, mi = 0;
	for (int k = 0; k < count; k++) {
		mr += (int32_t)(words[k] << 12) >> 22;
		mi += (int32_t)(words[k] << 22) >> 22;
	}
	mr /= count;
	mi /= count;
	const double step = -2.0 * 3.14159265358979323846 * shift_hz / CAP_RATE_HZ;
	for (int k = 0; k < count; k++) {
		const double re = ((int32_t)(words[k] << 12) >> 22) - mr;
		const double im = ((int32_t)(words[k] << 22) >> 22) - mi;
		const double c = cos(step * k), s = sin(step * k);
		long r = lround(re * c - im * s), i = lround(re * s + im * c);
		if (r > 511) r = 511;
		if (r < -512) r = -512;
		if (i > 511) i = 511;
		if (i < -512) i = -512;
		words[k] = ((uint32_t)(r & 0x3ff) << 10) | (uint32_t)(i & 0x3ff);
	}
}

/* One 16 MS/s snapshot, in ESP-SDR's native little-endian CAP format.
 * The upper and lower fields match the S3 dump word used by cs_decimate.
 * Single-threaded: the search uses shared work buffers. */
int search(const unsigned char *data, int count)
{
	static uint32_t words[16380];
	if (count < 5120 || count > 16380) return -2;
	unpack(data, count, words);
	return search_words(words, count);
}

/* The same, for a cell whose centre is shift_hz above the tuned frequency. */
int search_shift(const unsigned char *data, int count, double shift_hz)
{
	static uint32_t words[16380];
	if (count < 5120 || count > 16380) return -2;
	unpack(data, count, words);
	shift_words(words, count, shift_hz);
	return search_words(words, count);
}
