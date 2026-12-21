/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <assert.h>
#include "cell_search.h"

int search(const unsigned char *data, int count);
int search_shift(const unsigned char *data, int count, double shift_hz);

int main(void)
{
	static uint32_t words[16380];
	static unsigned char raw[4 * 16380];
	uint32_t seed = 42;
	assert(search(raw, 5119) == -2);
	assert(search(raw, 16381) == -2);
	for (int n = 8192; n <= 16380; n += 8188) {
		for (int i = 0; i < 4; i++) {
			int pci = 123 + i;
			cs_synth_words(words, n, 3300, pci, 0, 12000, i == 3 ? 0 : 150, 40, &seed);
			for (int k = 0; k < n; k++)
				for (int j = 0; j < 4; j++)
					raw[4 * k + j] = words[k] >> (8 * j);
			assert(search(raw, n) == (i == 3 ? -1 : pci));
		}
	}
	/* A cell 300 kHz off the tuned frequency: out of reach as it is, found once shifted. */
	assert(search_shift(raw, 5119, 0) == -2);
	for (int i = 0; i < 2; i++) {
		const double shift = i ? -300000 : 300000;
		const int n = 16380, pci = 77 + i;
		cs_synth_words(words, n, 3300, pci, 5 * i, (float)shift + 12000, 150, 40, &seed);
		for (int k = 0; k < n; k++)
			for (int j = 0; j < 4; j++)
				raw[4 * k + j] = words[k] >> (8 * j);
		assert(search(raw, n) == -1);
		assert(search_shift(raw, n, shift) == pci);
		assert(search_shift(raw, n, -shift) == -1);
	}
	return 0;
}
