/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <assert.h>
#include "cell_search.h"
#include "main/search.h"

int main(void)
{
	static _Alignas(16) uint32_t words[16380];
	static float phases[2][2048];
	uint32_t seed = 42;
	assert(search_snapshot(words, 12287, phases) == -2);
	assert(pss_init_workspace((float *)words, 12287) == -1);
	assert(pss_init_workspace((float *)(words + 1), 16379) == -1);
	for (int i = 0; i < 4; i++) {
		cs_synth_words(words, 16380, 3300, 123 + i, 0, 12000, i == 3 ? 0 : 150, 40, &seed);
		assert(search_snapshot(words, 16380, phases) == (i == 3 ? -1 : 123 + i));
	}
	/* Returning borrowed storage must leave the allocating path usable. */
	assert(pss_init() == 0);
	pss_free();
}
