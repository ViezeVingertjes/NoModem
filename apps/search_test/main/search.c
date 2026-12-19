/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <math.h>
#include "cell_search.h"
#include "search.h"

void fft1024_init(void);

int search_words(const uint32_t *words, int count)
{
	static float x[2][2048];
	static bool ready;
	if (count < 5120 || count > 16380) return -2;
	if (!ready) {
		fft1024_init();
		if (pss_init()) return -2;
		ready = true;
	}
	int n = cs_decimate(words, count, 0, x[0]);
	int m = cs_decimate(words, count, CS_DEC / 2, x[1]);
	struct pss_hit h;
	pss_search(x[0], n, CS_SHIFTS_WIDE, &h);
	for (int r = 0; r < 3; r++) {
		if (h.cand[r][0].metric < CS_PSS_MIN) continue;
		struct cs_ident id;
		if (cs_identify(x[0], n, x[1], m, h.cand[r], &id) == 2 &&
		    fabsf(id.pss.cfo_hz) <= 50000) return id.pci;
	}
	return -1;
}
