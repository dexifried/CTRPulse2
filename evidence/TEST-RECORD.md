# CTR Pulse 2.0 verification

**16 December 2026 · Original Nintendo 3DS (CTR-001) · Release candidate**

The installed CTR Pulse 1.1 build has a field report from the operator. The TV responded to every control tried, including Power on a second test. The operator estimated a 2–3 ft maximum for SIR and intermittent responses around 4–5 ft for TX-RC. The exact TV, key-by-mode breakdown and direction of the Power test were unspecified. Those distances apply only to that test.

**CTR Pulse 2.0 has passed computer-based checks.** This release still needs a physical learn, save, restart and replay test. All screen images in this folder are simulated captures of the actual ARM rendering code. The Luma version, hardware state and timing shown in them are simulated inputs.

## Release checks

The 869,576-byte 3DSX has SHA-256 `584b7de37219d2e28308a2b31fdec271cb04a1665ecf5a3aa7b2b09847533fb0`. A second build from a copy containing source and assets, without previous objects, produced the same bytes. The full source includes the linked debug ELF and the test harness. The program was built on Windows using devkitPro, devkitARM and libctru.

The [40 automated checks](tests.txt) exercise the linked code using ARM11 emulation, simulated services, a memory-backed SD filesystem, scripted key events, and synthetic IR inputs. They cover the following.

- Each of the 24 default keys matches the SHA-256 of the earlier SIR bytes, Pair 36 bytes and TX-RC pulse schedule. The previous 3DSX had SHA-256 `b87860cff31c37899fcabf99bac788311020bfd31b60213ab431ddeffa3a7cb3`.
- Two Samsung captures, label entry, save, a new simulated app session and replay produced the expected serial packet and direct pulse count. The same sequence for an unfamiliar raw envelope preserved its timing within the tested tolerance. Mismatched inputs restarted confirmation. Incomplete captures produced no saved key.
- Other cases include duplicate labels, an unreadable file, failed writes, missed events, alternate address mappings, slow or interrupted output, wraparound of the processor timer, hold release, changing the RC toggle bit, and cancellation of a long transmission.
- A second test supplies only the starts of bursts to the receive-count method. This method is experimental on CTR-001 hardware. Using the [public 3DSir timing samples](https://github.com/Doridian/3DSir/blob/9376a932a4f29a192428a5288ba2a9e5f5ac8f5b/tests/decode_test.c) separately, the decoder recovered NEC, Samsung32, Kaseikyo, RCA and Pioneer. It declined the SIRC and RC5 start-only traces. The 3DSir author obtained these via a different sampling method. This test checks timing interpretation only.

## Native library test

The application contains the four [Flipper universal libraries](https://docs.flipper.net/zero/infrared/universal-remotes) from the revision in [NOTICE](../NOTICE.md). For each entry the [test driver](../tests/catalog.py) runs the compiled Flipper file parser, protocol encoder, GPIO planner, file exporter and parser again. It reconstructs burst envelopes from ideal rising-edge timestamps. For protocol-coded buttons the decoder must recover the reference protocol, address and command. For raw entries the test checks equality of the timing list and frequency before scheduling, excluding an optional final idle from the active frame. It verifies the file round trip separately.

| Library | Coded | Raw | TX-RC plan | SIR packet fits |
|---|---:|---:|---:|---:|
| TV | 456 | 315 | 771/771 | 764/771 |
| Audio | 715 | 12 | 727/727 | 727/727 |
| Projector | 144 | 43 | 187/187 | 180/187 |
| Air conditioner | 17 | 272 | 289/289 | 286/289 |
| **Total** | **1,332** | **642** | **1,974/1,974** | **1,957/1,974** |

The same test also injects ideal edge timestamps into the learner, using Auto on parsed entries and Raw for raw entries. All 1,974 entries matched in that model. The largest timing difference between the input and the reconstructed TX-RC envelope was 13 microseconds. This is quantization in software. The model excludes scheduler jitter, the LED driver, the receiver's optical filtering and the TV. A fitted SIR packet only establishes that the requested serial stream fits one transfer.

The libraries exercise 13 protocol variants. Another 17 independent NEC42ext vectors from the [firmware unit tests](https://github.com/flipperdevices/flipperzero-firmware/blob/430e9978c6e744e58a19f50d28df90b85cf31612/applications/debug/unit_tests/resources/unit_tests/infrared/test_nec42ext.irtest) exercise the fourteenth. The [row-by-row results](catalog.csv) have 1,991 rows plus the header. [Test log](catalog-test.txt).

A separate run used [406 TV files from Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB/tree/677dcea60a8bcfb4071062bbb6bf518768505628/TVs). All 11,272 entries parsed, rendered and produced a TX-RC schedule. To reproduce that optional run, use `python -B tools/check_external.py PATH_TO_TVs external.csv` with the linked checkout. The .ir files from that third-party collection are not bundled.

## Physical validation sheet

1. Keep the console, distance, angle, TV settings, output method and room lighting fixed. Test a known-good control before learning. Remove any external transmitter or network control. An ESP32 may act as a passive observer.
2. With the handset aimed away from the TV, learn Vol - twice. Save it with a unique name. Exit the app, remove the handset from the test area, relaunch, and select the saved button in My remote. Check that the label survived.
3. From the same position, test the saved key with the rear window clear, blocked by a verified IR-opaque barrier and clear again. Repeat in a mixed order. Record five clear and five blocked attempts. Restore the starting volume between trials with a known independent key. Check that the action stops when the beam is blocked and returns when clear.
4. Repeat separately in SIR and TX-RC. For TX-RC run Y from the remote after choosing that output. The Y check alone is never a TV result. Check Power separately and record entering standby and waking up independently. Mark misses and timings in [trials.csv](trials.csv).
5. To assess raw learning, repeat with Y → Raw in the learner. Compare the handset and 3DS envelopes with a passive receiver. A demodulating receiver can report burst timing, but measuring carrier rate and duty requires a validated fast detector. Save events.csv and last_rx.bin before another reception replaces the latter.

## Limits that matter

- The rear port does all optical work. See [GBATEK's board pinout](https://mgba-emu.github.io/gbatek/#p24---12pin---ir-daughterboard-i2c-device-29ah). The original field app's model check, mapping check, output read-back and shutdown behavior are retained. No process takeover, GPIO direction changes or kernel patching are part of this app.
- The direct target is 32–60 kHz with a one-sixth high interval. The carrier period is rounded on the processor clock. Serial mode uses nearby supported rates and introduces residual light in the spaces. Recorded duty is metadata and does not set peak drive. Actual optical power and carrier duty have not been measured.
- The format allows up to 1,024 recorded durations including optional trailing silence. The planner allows 1,023 active intervals, up to 24,576 rises and six seconds overall. A mark must have at least three nominal cycles and be no longer than 40 ms. Spaces must be 40 microseconds to 180 ms. The app limits aggregate mark time to 560 ms and checks 75 ms per 100 ms, 130 ms per 250 ms and 250 ms per second. These are software limits chosen for this build. They are not certified device ratings. Long transfers require confirmation. Repeated timing warnings warrant stopping direct tests.
- Holding a key repeats bounded presses. It cannot promise every appliance's exact response to a sustained hold. Power recognition relies on the label or a known built-in command. Unknown raw keys can operate different functions.
- A Flipper Zero has its own [infrared hardware](https://docs.flipper.net/zero/infrared) and [learning behavior](https://docs.flipper.net/zero/infrared/read). This work does not establish equivalent range, sensitivity or arbitrary-carrier capture.

## Diagnostic data

`events.csv` is a software log. On RX its tx index is the last transmit number. On TX the button number is the original file entry, which can differ from a universal category's candidate number. In `last_rx.bin`, a little-endian six-word header stores the magic IRX2, ticks per second, sample count, largest observed polling interval, estimated carrier and UART count. It is followed by that many 32-bit relative edge ticks, then an equally sized array of 32-bit low widths. The method in events.csv is 0 for none, 1 for carrier, 2 for level timing and 3 for burst starts. Widths can be unavailable in Burst mode.
