# Experimental cell search on ESP32D0WDV3, ESP32C3 and ESP32C6

Two tests share the PSS and SSS detector from [cell_scan](../cell_scan) and a scalar FFT.
The RAM test runs on the chip. For live signals, the chip captures samples and a Linux
computer searches them. Neither path uses the S3 radio driver, decodes MIB/SIB1,
calibrates the crystal, transmits LTE or attaches to a network. We tested the ESP32D0WDV3 on a Cheap Yellow Display (CYD) board using its
serial port only. Its display and touch controller are unused.

## Synthetic test on the board

Use the ESP-IDF 6.1.1 shell with esptool 5.7.0. From this directory, choose
`esp32` (ESP32D0WDV3, UART), `esp32c3` or `esp32c6` (native USB Serial/JTAG).

```sh
idf.py set-target esp32c6
idf.py build
python run.py /dev/ttyACM0
```

The loader resets the board, runs from RAM and resets again. Power cycle the ESP32C6
if it stops responding to flash commands afterward. Allow a few minutes on RISC-V.
Success prints `search_test: 0 errors`. Three noisy FDD bursts cover the three PSS
roots, both frame halves and offsets of −12, 0 and +12 kHz. The fourth contains
only noise. Timings exclude signal synthesis. This is a smaller test than the
S3 scanner's selftest.

## Live receive test

Install [ESP-SDR](https://github.com/ESPARGOS/esp-sdr) burst firmware once.
This replaces the board's flash application. From a separate ESP-SDR checkout
with the same ESP-IDF environment, choose the correct target and port.

```sh
git checkout 3ab3b65
git submodule update --init --recursive
t=esp32c6
idf.py -B build-$t -DIDF_TARGET=$t -DSDKCONFIG=build-$t/sdkconfig \
  -DSDKCONFIG_DEFAULTS=sdkconfig.defaults.$t build
idf.py -B build-$t -p /dev/ttyACM0 flash
```

Back in `apps/search_test`, use the IDF Python environment (pyserial), Make
and a host C compiler. Run the command for the connected board.

```sh
make check
python receive.py /dev/ttyACM0 2120 2140 2160 --bursts 100
python receive.py /dev/ttyACM1 2120 --bursts 100
python receive.py /dev/ttyACM0 2120.3 --bursts 100
python receive.py /dev/ttyUSB0 --slow-uart 2120 --bursts 64
```

The client uses ESP-SDR v6's raw `CAP` command with rate code 6 (16 MS/s).
It checks the CRC of each burst before decoding. Native USB uses up to 16,380
samples. The CYD's serial bridge needed 1 Mbaud and 8,192 samples for reliable
transfers. The raw command is implementation-specific to the tested firmware.

Supply center frequencies in MHz. The radio tunes to whole MHz and the search
reaches ±50 kHz around the center. For a center in between, such as 2120.3,
the client tunes to the nearest whole MHz and the host shifts the burst by the
rest before the search. `--tune-offset-mhz 1` tunes 1 MHz further away and
shifts that too. Use it on a known cell to check the shift. Shifts up to
1.3 MHz were tried. Each burst covers at most 1.024 ms, with
gaps during transfer. The host reports the first strong identity per burst
within ±50 kHz and prints candidates repeated at least twice per frequency.
Before each capture the client waits a random 0 to 5 ms (`--jitter-ms`).
The loop time is otherwise steady, and a burst that keeps landing between
the sync signals, which repeat every 5 ms, misses them for a whole run.
The firmware looks for a command once per 1 ms tick, so a capture starts a
fixed time after a tick of the board's clock. PSS and SSS repeat every 5 ms,
so for as long as the board keeps running they land at nearly the same place
in every burst that holds them, moving only with the crystal's error (about
1 µs per second at 1 ppm). When that place is at the start or the end of the
burst nothing is found, with or without the wait: 2 of 6 runs of 40 bursts
on a cell that the other 4 found 7 or 8 times. Opening the port restarts the
board (seen with an ESP32C6 on native USB, from Windows) and its ticks with it,
so the client spreads a run over several openings: `--reopen-every`, 25 bursts
by default, 0 for one opening.

`--gpio PIN=STATE` sets a spare GPIO (`Z`, `0` or `1`) each time the port is
opened, because the restart clears them. A Seeed XIAO ESP32C6 needs
`--gpio 3=0 --gpio 14=1` for its external antenna and `--gpio 3=0 --gpio 14=0`
for the built-in one. With both pins left alone its antenna switch has no
power and one known cell was found about half as often.
An empty result can mean a missed signal. A repeated candidate still needs
broadcast-channel validation. Keep cell identities out of public reports.

## Board report

Tested with NoModem c47d28d, ESP-IDF 6.1.1 and ESP-SDR 3ab3b65.
All three boards reported 4 MB flash and 40 MHz crystals. All passed the
four synthetic cases. The timings are for the three synthetic cells at
160 MHz CPU clock. Live results are from selected runs at 2120 MHz.

| Chip | Search and identify per burst | Live result |
| --- | ---: | --- |
| ESP32C6 v0.2 | 5.54–5.70 s | Same candidate in 3/100 bursts |
| ESP32C3 v0.4 | 10.05–10.32 s | Valid captures, no repeat in 350 bursts |
| ESP32D0WDV3 v3.1 | 0.75–0.78 s | Same candidate as ESP32C6 in 7/64 bursts |

The burst counts describe individual runs under uncontrolled RF conditions.
They do not measure relative receiver sensitivity.
