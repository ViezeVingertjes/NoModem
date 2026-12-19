/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once
#include "search.h"
#include "cell_search.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* Run at idle priority so the watchdog's idle task gets CPU time even
 * during multi-second software floating-point synthesis and identification. */
static int lte_search(bool synthetic)
{
	UBaseType_t priority = uxTaskPriorityGet(NULL);
	vTaskPrioritySet(NULL, tskIDLE_PRIORITY);
	if (synthetic) {
		uint32_t seed = 42;
		cs_synth_words(IQ_BUFFER, IQ_WORDS, 3300, 123, 0, 12000, 150, 40, &seed);
	}
#ifdef LTE_REUSE_CAPTURE
	/* The pinned C3 and C6 drivers reserve the 64 KiB below IQ_BUFFER.
	 * Access it only after the capture engine returns ownership to the CPU. */
	float (*phases)[2048] = (void *)((uintptr_t)IQ_BUFFER - 65536);
	int pci = search_snapshot(IQ_BUFFER, IQ_WORDS, phases);
#else
	int pci = search_words(IQ_BUFFER, IQ_WORDS);
#endif
	vTaskPrioritySet(NULL, priority);
	return pci;
}

/* Included by ESP-SDR's burst command dispatcher after the target defines
 * spectrum_acquire. Consume the native snapshot before the next capture. */
static bool lte_command(const char *line)
{
	if (strncmp(line, "LTE ", 4)) return false;
	if (!strcmp(line, "LTE TEST")) {
		reply(lte_search(true) == 123 ? "LTE TEST OK\n" : "ERR LTE test\n");
		return true;
	}
	unsigned mhz, bursts;
	char extra;
	if (sscanf(line + 4, "%u %u %c", &mhz, &bursts, &extra) != 2 ||
	    mhz < 1840 || mhz > 2690 || !bursts || bursts > 100) {
		reply("ERR LTE <1840-2690 MHz> <1-100 bursts>\n");
		return true;
	}
	frequency_mhz = mhz;
	rx_ready = false;
	prepare_rx();
	for (unsigned i = 0; i < bursts; i++) {
		const uint32_t *words;
		unsigned elapsed;
		if (!spectrum_acquire(IQ_WORDS, 6, &words, &elapsed)) {
			reply("ERR LTE capture\n");
			return true;
		}
		int64_t start = esp_timer_get_time();
		int pci = lte_search(false);
		if (pci == -2) {
			reply("ERR LTE workspace\n");
			return true;
		}
		char result[96];
		snprintf(result, sizeof(result), "LTE %u MHz burst %u PCI %d search %ld ms\n",
			 mhz, i + 1, pci, (long)((esp_timer_get_time() - start) / 1000));
		reply(result);
		vTaskDelay(1);
	}
	reply("END\n");
	return true;
}
