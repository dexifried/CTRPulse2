# Source and credits

CTR Pulse 2.1 is an independent homebrew application for the original Nintendo 3DS. The combined source package is provided under GNU GPL version 3. See [LICENSE](LICENSE). Retain the included third-party notices and provide the corresponding source with redistribution.

## Flipper Zero firmware

[Flipper Devices and contributors](https://github.com/flipperdevices/flipperzero-firmware/tree/430e9978c6e744e58a19f50d28df90b85cf31612) provide the IR codec, remote databases and test vectors under the repository's GNU GPL v3 license. The source is pinned to revision `430e9978c6e744e58a19f50d28df90b85cf31612`.

- `native/vendor/infrared` comes from `lib/infrared/encoder_decoder`. The two flexible data arrays in `common/infrared_common_i.h` received explicit word alignment for ARM11 on 16 December 2026.
- `native/vendor/assets` contains the four original IR library files from `applications/main/infrared/resources/infrared/assets`.
- `tests/test_nec42ext.irtest` comes from the upstream infrared unit-test resources.
- The compatibility headers in `native/port`, bounded working memory, signal wrapper, file handling, 3DS drivers, user interface and tests are local integration work. The application uses its own fixed TX-RC duty target.

## Other components

The application links [libctru](https://github.com/devkitPro/libctru). See [its notice](evidence/libctru-notice.md). The bundled Atkinson Hyperlegible fonts are copyright 2020 Braille Institute of America, Inc. The [font license](native/vendor/atkinson/OFL.txt) is the SIL Open Font License 1.1. [Google Fonts](https://github.com/google/fonts/tree/main/ofl/atkinsonhyperlegible) supplied the typefaces. The font table is generated locally from the unmodified TTF files.

[Doridian's 3DSir](https://github.com/Doridian/3DSir) documented the use of serial infrared pulses for TV control and timed reception. The implementation here retains the original CTR Pulse transmitter and adds its own learning and playback integration with the Flipper codec. No 3DSir source is linked into this application. The [Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB/tree/677dcea60a8bcfb4071062bbb6bf518768505628/TVs) TV collection supplied separate test inputs. Each built-in TV profile retains the original 12 command values from CTR Pulse 1.1. The five additional navigation codes were cross-checked in the [Samsung](https://github.com/Lucaslhm/Flipper-IRDB/blob/677dcea60a8bcfb4071062bbb6bf518768505628/TVs/Samsung/Samsung_BN59-01178W.ir) and [LG](https://github.com/Lucaslhm/Flipper-IRDB/blob/677dcea60a8bcfb4071062bbb6bf518768505628/TVs/LG/LG_TV_AKB75375604.ir) reference files. The bundled files use CTR Pulse's own layout.

The experimental direct receiver builds on the [hardware observations in 3DSir](https://github.com/Doridian/3DSir/blob/9376a932a4f29a192428a5288ba2a9e5f5ac8f5b/source/irhw.c), the [original 3DS board documentation](https://mgba-emu.github.io/gbatek/#p24---12pin---ir-daughterboard-i2c-device-29ah) and the [NXP bridge datasheet](https://www.nxp.com/docs/en/data-sheet/SC16IS740_750_760.pdf). The gate and capture routines in this package are independent work. The included test screenshots are simulated.

No affiliation with Nintendo, Flipper Devices or the TV manufacturers is implied.
