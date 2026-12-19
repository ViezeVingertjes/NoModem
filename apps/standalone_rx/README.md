# On-device LTE synchronization search

The board tunes, captures and searches for LTE synchronization signals. A serial
terminal sends commands and prints results. No host DSP is required. This is an
experimental receiver for the classic ESP32, ESP32-C3 and ESP32-C6.
It doesn't decode broadcast channels, correct the crystal, transmit LTE or attach
to a network. We tested the ESP32-D0WD-V3 on a Cheap Yellow Display (CYD) board.
The display and touch controller are unused.

## Build and flash

Use a Linux ESP-IDF 6.1.1 shell. From the NoModem root, choose the target
and port below. Flashing replaces the installed firmware.

| Target | Connection | Example port |
| --- | --- | --- |
| esp32 | UART bridge | /dev/ttyUSB0 |
| esp32c3 | Native USB Serial/JTAG | /dev/ttyACM1 |
| esp32c6 | Native USB Serial/JTAG | /dev/ttyACM0 |

```sh
t=esp32
port=/dev/ttyUSB0
apps/standalone_rx/build.sh "$t"
(cd "apps/standalone_rx/build/$t" && python -m esptool --chip "$t" -p "$port" -b 460800 write-flash @flash_args)
python -m serial.tools.miniterm "$port" 2000000 --eol LF --echo
```

The build script clones [ESP-SDR](https://github.com/ESPARGOS/esp-sdr/tree/3ab3b65)
under the ignored build directory, checks out a pinned revision, and applies
the command and build integration there. Use the same checkout for all three
targets. If you have just run the RAM test and C6 flash commands time out,
unplug and reconnect it.

## Serial commands

Send one line at a time. Wait for each command to finish.

- `LTE TEST` generates a known noisy cell in the capture buffer. Expect
  `LTE TEST OK` within two minutes. This tests identification without RF.
- `LTE 2120 5` tunes to 2120 MHz and processes five independent bursts.
  Replace 2120 with a local LTE downlink center in whole MHz (1840–2690).
  The accepted range does not guarantee PLL lock. Choose 1–100 bursts.
  Each result gives the burst number, candidate PCI and search time in ms.
  The final line is `END`. Use Ctrl+] to exit miniterm.

PCI -1 means no strong candidate. Each burst covers about 1 ms with long
gaps. Look for repeats at the same frequency. A repeat alone doesn't verify
a cell. Omit cell identities from public reports. On RISC-V, individual
bursts can take tens of seconds, especially when testing multiple candidates.

## Memory and validation

The serial dispatcher handles one request at a time. On C3 and C6, the radio
backend reserves a region below its snapshot. The detector stores two decimated
phases there after capture. It then uses 48 KiB of the consumed snapshot for
the PSS reference and work arrays, releasing them before the next capture.
These assumptions depend on the pinned backend's memory map. The original
ESP32 uses the ordinary allocating path. The search runs at idle priority so
the idle task can service the watchdog.

Run `make -C apps/search_test check` to test both storage paths on the host.
The original S3 scanner retains its normal memory allocation and radio driver.
