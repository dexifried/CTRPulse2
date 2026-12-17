# CTR Pulse 2.1 verification

This record distinguishes operator reports, recorded samples, computer tests and open hardware questions. The original console is a CTR-001 running Luma3DS.

## Operator observations

| Appliance | Profile | Field result |
|---|---|---|
| First Samsung TV | Samsung | Operator confirmed control |
| Second Samsung TV | Samsung | Operator confirmed control |
| RCA webOS TV | LG | Operator confirmed control |
| Soundbar | 2.1 Auto learn, SIR transmit | Volume Up and Volume Down worked. Power was learned. |

The operator reported Volume +, Volume - and subsequent success with Power, and reported that all TV buttons tried worked. The operator did not supply a complete per-TV key matrix, model list, or range sweep. The estimated maximum with default SIR was 2 to 3 feet. TX-RC worked intermittently out to about 4 to 5 feet. These observations establish direct TV control on an original 3DS for the reported trials. They do not establish reliable control of every model, the newly added navigation buttons, or full Flipper Zero parity.

The previous 2.0 executable was identified by SHA-256 on the target. The separate 2.1 3DSX was downloaded from the SD card after installation and compared byte for byte with the verified build. This confirms the transfer. The soundbar result below comes from the operator's subsequent observation and a separate read of the diagnostic files.

## Real 2.1 learn and replay test

On 16 December 2026 local time, the operator pointed a soundbar handset at an original CTR-001 and learned three controls without disclosing the brand or model. Both **Volume Up** and **Volume Down** produced the expected physical response when sent from the console. The operator also learned Power, but did not report a playback trial for that button. Neither the soundbar identity nor any soundbar preset was used.

The 2.1 events log contains seven reception attempts and twelve SIR sends. Every capture used **Auto**, rate ID 4 (96,000 baud), variable length, and GPIO edge sampling. The service still reported receiving before cancellation, and its status byte was zero before and after cleanup. No direct sensor activation was requested in this session. The first attempt was rejected for stray pulses. Each of the remaining six was classified as **raw** by Auto, which means the app preserved its pulse timings instead of substituting a decoded protocol entry.

An offline rerun of the same linked ARM learner on the seven diagnostic files reproduced all outcomes. Each accepted sample matched only its partner. The code produced 710 or 249 SIR bytes for the two command lengths, consistent with the console's own log. The file slot identifies a capture, not the name of the key.

| Diagnostic slots | Falling edges | Intervals | Duration per press | Largest interval difference within pair | SIR sends by saved index |
|---|---|---:|---|---:|---:|
| 01 and 02 | 1,778 and 1,776 | 155 | 184.818 and 184.854 ms | 26 µs | 5 on key 1 |
| 03 and 04 | 891 and 888 | 77 | 64.661 and 64.675 ms | 25 µs | 7 on key 2 |
| 05 and 06 | 1,780 and 1,781 | 155 | 184.797 and 184.851 ms | 19 µs | 0 on key 3 |

Accepted carrier estimates ranged from 37,880 to 37,901 Hz. The longer captures contain two 77-interval frames separated by about 55.5 ms, with start times roughly 120.15 ms apart. The shorter capture contains one such frame. The three first frames differ in their internal timings even after excluding the repeated copy. Button names cannot be read from the diagnostics. The two volume directions are deliberately left unassigned to individual slots.

Nine transmits ended with an event and three reached idle without one. The operator confirmed both volume functions, which does not establish a 12-for-12 success rate. No external optical measurement, blocked-window control or post-restart replay was reported for this session. The successful experiment verifies default Auto plus SIR for this remote. It leaves Direct RX untested. The new serial rate and streaming flag changed together, so the data do not isolate the effect of each change.

The [offline replay tool](../tools/replay_captures.py) prints aggregate results from a local copy of the diagnostic folder. It uses the linked ELF in this package. No actual captured command, local network address or saved remote file is included here.

## Why the 2.0 learner failed on one handset

The 2.0 log contains 23 attempts with different buttons on one remote. Twelve had 59 to 64 edges and zero UART bytes. Eleven had 169 to 172 edges and one UART byte. The estimated carrier ranged from 37,880 to 37,912 Hz. The 17 timing errors and six stray-pulse errors occurred with pulses present on the receive pin. Only the final raw capture was retained in 2.0.

That sample contains 61 falling edges, 61 measured low widths, a largest polling gap of 29.29 microseconds, and an estimated 37,890 Hz carrier. The linked 2.0 decoder reconstructed one continuous 1,600 microsecond mark with no space. Both Auto and Raw rejected it. The on-screen plot needed a populated total, so it appeared empty. The 2.1 decoder replayed the same saved ticks in both modes, displayed a 1,600 microsecond mark and refused to make a key from one burst. No brand lookup, assumed command or guessed missing gaps were used. The sample and private event log are excluded from the distribution.

**Working hypothesis.** The serial controller may stop receiving on a framing error and the IR module may then put the transceiver back to sleep. The log cannot prove this mechanism. Optical overload, transceiver filtering and interruptions during capture remain alternatives. [StartRecvTransfer](https://www.3dbrew.org/wiki/IRU%3AStartRecvTransfer) documents termination on a transfer error even in streaming mode. See [IR services](https://www.3dbrew.org/wiki/IR_Services), [bit rates](https://www.3dbrew.org/wiki/IRU%3ASetBitRate) and [receive cleanup](https://www.3dbrew.org/wiki/IRU%3AWaitRecvTransfer).

Two approaches are available. The first has the field result above.

1. **Normal service with a different receiver setting.** The old 38,400 baud fixed transfer is the control. The default now uses 96,000 baud variable length, with 115,200 baud as another comparison. This changes how pulse trains line up with serial framing. The CPU still measures physical RXD. Before ending the transfer the app records transfer state and the raw status byte. It also records status afterward. A stopped stream with a plausible raw prefix is rejected.
2. **Experimental Direct RX.** The [P24 pinout](https://mgba-emu.github.io/gbatek/#p24---12pin---ir-daughterboard-i2c-device-29ah) shows RXD on GPIO bank 3 bit 5 and TX-RC on bit 4. The app requires CTR-001, Luma 13.0.2 or newer, a verified mapping from 0x1EC47020 to 0x10147020, an input RX pin, low TX and an idle IR session. It uses a temporary second handle to the IR bridge service via [Luma ControlService](https://github.com/LumaTeam/Luma3DS/blob/master/k11_extension/source/svc/ControlService.c). No process is terminated or restarted. The app checks UART state and GPIO direction. It temporarily clears only the shutdown output on bridge GPIO0 when required, samples RXD, then restores and verifies the prior outputs before decoding. Every return path attempts cleanup, including a reported error on the activation write. Persistent restoration failure locks IR and triggers another cleanup attempt at app exit. A crash or power loss could interrupt this sequence.

The [I²C service table](https://www.3dbrew.org/wiki/I2C_Services) identifies device 13 at 0x9A. The [NXP SC16IS750 data sheet](https://www.nxp.com/docs/en/data-sheet/SC16IS740_750_760.pdf) defines MCR register 4 bit 6, IODir register 10, IOState register 11 (I²C subaddress 0x58), IOIntEna register 12 and EFCR register 15 bits 1 and 2. The code requires IrDA mode, both UART directions disabled, GPIO0 configured as output and no GPIO interrupt enables. It writes neither UART configuration nor CPU pin directions. [3DSir's bridge observations](https://github.com/Doridian/3DSir/blob/9376a932a4f29a192428a5288ba2a9e5f5ac8f5b/source/irhw.c) informed this experiment. The physical sensor may still suppress some or all light pulses under these conditions.

## Transmitter observations

The 2.0 log includes 36 SIR transfers, 33 reporting idle with an event and three idle without one. Of 24 TX-RC sends, 12 stopped after a long high interval and the other 12 skipped 2 to 7 pulses. Estimated CPU-side high intervals on the aborted sends reached roughly 24 to 42 microseconds, compared with a 4.4 microsecond target at 38 kHz. These readings cannot measure optical duty or prove which sends reached a TV. Scheduler delays are plausible. Their precise cause is unverified. Version 2.1 locks TX-RC for the session after a wide high interval, a severe timing gap or certain pin faults. Use SIR first.

## Navigation codes

These values are hexadecimal Flipper parsed commands, with address 07 for [Samsung32](https://github.com/Lucaslhm/Flipper-IRDB/blob/677dcea60a8bcfb4071062bbb6bf518768505628/TVs/Samsung/Samsung_BN59-01178W.ir) and address 04 for [LG NEC](https://github.com/Lucaslhm/Flipper-IRDB/blob/677dcea60a8bcfb4071062bbb6bf518768505628/TVs/LG/LG_TV_AKB75375604.ir). Home maps to Smart Hub on the Samsung reference.

| Profile | Up | Down | Left | Right | OK | Back | Home | Menu | Exit |
|---|---|---|---|---|---|---|---|---|---|
| Samsung | 60 | 61 | 65 | 62 | 68 | 58 | 79 | 1A | 2D |
| LG | 40 | 41 | 07 | 06 | 44 | 28 | 7C | 43 | 5B |

The new controls were checked against references and decoded from the compiled application's planned waveforms. An appliance may interpret Home or other commands differently.

## Reproducibility

The 882,980-byte 3DSX has SHA-256 **677ef1592eb093be30b2c207c24de18a71ec4f5adc6bb7557f3f74a45a8b0ec2**. A clean build on Windows from source and assets produced identical 3DSX and ELF files. The linker drops debug paths and preserves the ELF symbol table for offline tests.

The [54 tests](tests.txt) cover the original 24 buttons against 1.1 reference hashes for SIR, Pair 36 and TX-RC, directional and touch mappings on both built-ins, absent keys, hold release and bounds, power checks, raw and decoded learning, the two-sample requirement, replay after restart, synthetic receiver faults, restoration retries, SD errors, log alignment, rolling captures and a mock installer. They execute linked ARM11 functions under Unicorn with simulated services and pins or test the Python tools. The screenshot images were generated with simulated inputs through the compiled renderer. A separate compatibility run parsed and planned 11,272 entries in 406 TV files from the IRDB checkout linked in [NOTICE](../NOTICE.md).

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

## Physical test procedure

1. Place the TV in a known menu with two neighboring selectable items. Record profile, output, distance and starting selection in [trials.csv](trials.csv). Put other remotes out of reach. Use SIR and the location that worked previously.
2. Open TV pad. Check Right then Left, Up then Down, A on a harmless item, B and X. Record each actual change. Check Menu separately because Home may be model-dependent. Repeat on both Samsung sets and on the RCA using LG.
3. Cover only the 3DS IR window with an IR-opaque barrier. Repeat from the same state, uncover it and repeat once more. A valid optical result changes with the cover. Repeat enough times to distinguish reliable operation from a single response.
4. For learning, aim the handset at the 3DS away from the appliance. Use identical short taps of one key for each pair. Compare Auto with Direct RX from the same distance. For an unknown signal also compare Raw or Direct Raw. Vary distance separately. Only after a capture pair matches, name and save the key, exit, set the handset aside, relaunch and send from My remote. Check the appliance with the window clear, covered and clear again. Learn a second distinct key separately and verify that it produces a different response.
5. An ESP32 can passively compare the handset and 3DS with its transmitter disabled. Compare mark count and durations, spaces and repeats. A demodulating receiver normally loses the carrier itself. Use a fast optical detector if measuring carrier or duty. A software completion or IR camera flash alone is insufficient.

## Limits

- The direct target is 32–60 kHz with a one-sixth high interval. The carrier period is rounded on the processor clock. Serial mode uses nearby supported rates and introduces residual light in the spaces. Recorded duty is metadata and does not set peak drive. Actual optical power and carrier duty have not been measured.
- The format allows up to 1,024 recorded durations including optional trailing silence. The planner allows 1,023 active intervals, up to 24,576 rises and six seconds overall. A mark must have at least three nominal cycles and be no longer than 40 ms. Spaces must be 40 microseconds to 180 ms. The app limits aggregate mark time to 560 ms and checks 75 ms per 100 ms, 130 ms per 250 ms and 250 ms per second. These are software limits chosen for this build. They are not certified device ratings. Long transfers require confirmation. Repeated timing warnings warrant stopping direct tests.
- Holding a key repeats bounded presses. It cannot promise every appliance's exact response to a sustained hold. Power recognition relies on the label or a known built-in command. Unknown raw keys can operate different functions.
- A Flipper Zero has its own [infrared hardware](https://docs.flipper.net/zero/infrared) and [learning behavior](https://docs.flipper.net/zero/infrared/read). This work does not establish equivalent range, sensitivity or arbitrary-carrier capture.

## Diagnostic files

Each events.csv row stores the last TX index, settings and status. The input column identifies Auto, Raw, Burst, Direct RX or Direct Raw. State 3 before cancellation means IRU still reported receiving. State 1 means ready. State 255 is a placeholder for unavailable measurements. A nonzero query result takes precedence over its output byte. Gate values are hexadecimal and are meaningful only for the direct path. A reported restoration fault requires exit. The slot number indexes the most recent eight nonempty recordings, and -1 means none was archived for that action. A slot is reused after eight further recordings.

The last_rx.bin file duplicates the latest nonempty slot. IRX2 has six little-endian 32-bit header fields, magic 0x32585249, ARM ticks per second, edge count, largest polling interval in ticks, estimated Hz and UART count. Two arrays follow, one relative timestamp and one low width per edge in ticks. Widths can be unavailable in Burst mode. Use [inspect_rx.py](../tools/inspect_rx.py) locally to estimate gaps and inspect incomplete captures.
