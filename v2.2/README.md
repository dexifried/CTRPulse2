# CTR Pulse 2.2

Native IR remote and IR learning for the original Nintendo 3DS, with new Fire TV control over Wi-Fi using ADB. Enable ADB debugging on your own Fire TV and approve the console's authorization prompt.

## Install

Copy [CTRPulse22.3dsx](sd/3ds/CTRPulse22/CTRPulse22.3dsx) to /3ds/CTRPulse22/CTRPulse22.3dsx on your SD card. Launch CTR Pulse 2.2 in Homebrew Launcher. Earlier versions can remain installed.

The 2.2 binary was transferred to the original test console and verified by SHA-256. Physical operation of the new features has not yet been independently verified. The historical 2.1 instructions and test record below describe the earlier version.

---

# CTR Pulse 2.1

Use an original Nintendo 3DS (CTR-001) as an infrared TV remote. The console sends commands directly through its rear IR window. The homebrew app runs from the SD card with Luma3DS. It includes Samsung and LG layouts, smart TV navigation, four universal libraries, Flipper .ir file support and a two-sample learner with experimental capture options.

**Verified on an original 3DS** · The operator used 2.1 to learn Volume Up, Volume Down and Power from a soundbar handset without entering a brand or model. Both volume commands worked on the soundbar. The log confirms **Auto** captured raw timing at about 37.9 kHz and **SIR** sent the saved keys. Soundbar Power was learned and awaits playback verification.

The Samsung profile controlled two different Samsung TVs and the LG profile controlled an RCA webOS TV. TV Power worked in earlier testing with SELECT + A. The new navigation controls and experimental Direct RX path still need field verification. [Read the measurements and test limits](evidence/TEST-RECORD.md).

![TV pad rendered by the app in ARM emulation](evidence/tv-pad.png)

## Install

Merge the SD archive's 3ds folder into the SD root, or copy [the app](sd/3ds/CTRPulse21/CTRPulse21.3dsx) to **/3ds/CTRPulse21/CTRPulse21.3dsx**. Start **CTR Pulse 2.1** in Homebrew Launcher. Keep the 2.0 folder as a backup. To bring older saved keys into the browser, copy their .ir file to the new remotes folder.

The optional Windows command `python tools/install_ftpd.py HOST 5000` uploads beside the known 2.0 app. Substitute the current address shown by ftpd on your console. It checks the older binary, downloads and verifies the staged upload, and leaves a different existing destination in place. Use an SD card for a fresh install. Exit ftpd before launching CTR Pulse.

## TV pad

Choose a remote with **L** on the regular grid. Use **Samsung** for a Samsung TV or try **LG** on an RCA webOS TV. Start on **SIR**. Aim the rear window directly at the TV receiver from a short distance.

Tap **TV pad** near the top right of the touchscreen or hold **SELECT** and press **X**. Opening the pad sends nothing. In this mode each available touchscreen button sends immediately.

| Control | In TV pad |
|---|---|
| D-pad | Move the TV selection up, down, left or right. |
| A | OK / Enter |
| B | Back / Return on the TV |
| X | Home / Smart Hub |
| L / R | Volume down / up |
| Y | Return to the earlier grid selection. |
| Touchscreen | Also has Menu, Exit, Mute, Input and Info. |

Holding one physical direction or volume button repeats up to 12 times. Release to stop after the current send. The regular grid can select each of the 17 keys individually. Power stays on that grid and needs **SELECT + A**.

My remote and individual SD remotes can use TV pad too. Give each key a distinct name such as Up, Down, Left, Right, OK, Back or Home. Enter, Return, Arrow_up and Dpad Left are also understood. Missing or ambiguous actions are unavailable. The pad never substitutes a command from a different profile. Universal candidate lists use the regular grid.

## Regular remote

| On the remote | Action |
|---|---|
| D-pad or touchscreen | Select a key. Touch the top arrows to move 12 keys at once. |
| TV pad or SELECT + X | Open TV navigation when the remote has named navigation controls. |
| A or Send | Send the selected key once, including any required protocol repeats. |
| SELECT + A | Confirm recognized Power keys or recordings longer than 750 ms. Hold B to stop a long TX-RC recording during a pause over 4 ms. |
| L | Open Remotes. Choose Samsung, LG, My remote, a universal library or an imported remote. |
| R | Cycle SIR, TX-RC and Pair 36. Changing output resets trim. |
| X | Learn a key. On a universal candidate grid X saves the candidate to My remote. |
| Y | Check TX-RC if needed. Otherwise open Signal details. |
| B | Open Tools or return to the remote. |
| START | Exit from a normal screen. A transmission or listening window may need to finish first. |

In lists, tap an item or use the D-pad and A. For Tools, tap the row to select and A to perform the action. L and R change list pages. Any physical command can have an unexpected function if a file is mislabeled. Power detection covers familiar labels and the two known power codes. It cannot identify every raw recording. Test only with devices you control.

## Learn an unfamiliar handset

1. Press **X** on the regular Samsung or LG grid. Aim one handset at the 3DS's rear window from about 2 to 10 cm. Keep it aimed away from the appliance.
2. Try **Auto**. Press **A** on the console, then briefly tap one handset button while Listening appears. Release it.
3. If you see **Only one burst received**, press **L** for **Direct RX**. Press A to start a fresh sample. A single carrier burst cannot identify the key.
4. After a first sample, press **A** once more and tap the **same** handset key again. If two valid samples differ, the newest becomes the first sample for another attempt.
5. After a match, use **X** to name the key or keep the generated name. **A** saves it to My remote. Exit with START. Put away the handset, relaunch, press **L**, open My remote, select the saved key and press **A**. Watch the appliance for a real response.

![Example of an incomplete reception, simulated on the linked code](evidence/isolated.png)

**L** changes between the normal service and experimental Direct RX. **Y** changes decoding mode within that path. **R** restarts capture. **B** cancels without saving. Changes of mode or rate start the two-sample process over.

**Direct RX** briefly enables the sensor through the IR bridge while its UART is idle. It checks the console model, mapping, pin state and bridge registers before activation, then verifies restoration. It uses Luma's service extension. It can refuse an unexpected configuration. Direct Raw is available with Y. If direct reception is unavailable, return to Auto with L. On a restoration failure, exit with START and restart the console if needed.

**SELECT** in Auto or Raw changes the receive transfer between 96,000 baud streaming, 115,200 baud streaming and the older 38,400 baud fixed-length mode. These are serial settings. The carrier estimate comes from the physical receive pin. No soundbar make or model is used to learn a button.

- **Auto** samples the receive pin. It validates known commands and can preserve an unfamiliar envelope with a measurable carrier. It can also recognize some known pulse-distance commands when only starts or levels are available.
- **Raw** keeps the measured envelope and estimates the carrier. It resolves shorter gaps. Missed pulses may look like pauses, so use short, consistent handset taps.
- **Burst** times changes in the operating system's receive count. Try it if you see received bytes without a clean carrier. It can recognize NEC, NEC42, Samsung32, Pioneer, RCA and Kaseikyo when timing and redundancy agree. It refuses batched counts or ambiguous data. It does not recover unknown raw timings.

## Remotes and files

Copy version 1 Flipper [infrared files](https://developer.flipper.net/flipperzero/doxygen/infrared_file_format.html) to `/3ds/CTRPulse21/remotes/` and reopen the app. The browser scans up to four subfolder levels, 512 SD remotes, 2,048 buttons per file, 1 MiB per file and 47 bytes per button name. The renderer shows ASCII labels. Files on SD are indexed by relative path. For the large public IRDB, select the devices you need.

- **Tools → Save to My remote** copies a working key from another remote. **My remote** combines learned and copied buttons in `/3ds/CTRPulse21/MyRemote.ir`. You can rename, move or remove individual entries there. Removal needs SELECT + A. The previous version is retained in `MyRemote.ir.bak` after edits.
- **Tools → Export copy** in My remote creates a separate named `.ir` file in the remotes folder. It will not replace an existing file. Imported remotes are opened for reading only.
- **Universal libraries** contain TV, audio, projector and air conditioner controls. Pick a function, try a candidate, then press X to save a working one. The candidate number is local to that function. Tools → Change function returns to its list.
- **Hold A** defaults to off. Enabling it in Tools steps through candidates in one universal group while held. In ordinary remotes it repeats discrete button presses. Release to stop after the current send. A hold is limited to 12 sends. A warning, error, or long sequence stops progression. Use particular care with volume. The app does not activate a library sweep at startup.

## Output and timing

SIR uses the serial IR method tested with version 1.1. It sends an entire press in one transfer. TX-RC schedules individual pulses on the original console with a target duty of one-sixth. It requires CTR-001, Luma 13.0.2 or later as reported by Luma, verified memory mapping and a Y pin check. A changed pin state, slow polling or long timing interruption can stop a send. Use SIR first. A wide pulse or severe timing interruption locks TX-RC for this app session. Use R to return to SIR. Pair 36 is an experimental serial alternative for 35–40 kHz entries.

Auto frames uses the protocol minimum, including the three Sony frames or two Pioneer frames where required. Tools → Frames per press requests a minimum of 2–5 instead. A short repeat may differ from the first frame. Raw uses the supplied full sequence, including internal silences. Extra raw copies use a recorded final silence if available, otherwise 45 ms. **Shorten pulses** adjusts the end of each burst by 0, 80 or 160 microseconds, keeping the next start fixed. Leave it at 0 unless measurement indicates a reason to change it.

The original file's duty cycle is retained as metadata. The built-in hardware sets the actual pulse shape. There are intentional limits on carrier rate, activity, duration and buffer size. See [engineering notes](evidence/TEST-RECORD.md). The software is not a substitute for every capability or the optical performance of a Flipper Zero.

## Diagnostics and removal

The console writes events.csv and saves up to eight nonempty recordings as rx-00.bin through rx-07.bin in the app folder. The latest is also last_rx.bin. The log records the setting, service state, interval count and any receiver restoration fault. Y on the regular remote shows details, or checks a selected TX-RC output. Avoid repeated tests if direct output shows timing errors.

Copy the records to a local computer to inspect them with `python tools/inspect_rx.py FOLDER --envelope`. The tool estimates bursts without guessing a protocol. With the offline test dependencies, run `python tools/replay_captures.py FOLDER` to check which recordings match using the compiled ARM learner. The replay runs entirely on the PC. IR recordings can contain usable commands. Keep them private unless you deliberately choose to share them.

To uninstall, close the application, save any .ir files you want and remove only /3ds/CTRPulse21/. The older apps and firmware stay in place.

## Rebuild and verify

From Windows PowerShell with devkitPro installed, use `./build.ps1`. Use `-DevkitPro` with a custom installation root. A devkitPro shell can use `make -j4` inside `native/` instead. All codec source, IR libraries, the generated font and the app icon are included. The optional `native/font.py` regenerates the glyph table from the bundled fonts.

For the offline test suite use the same Python interpreter for the following commands.

```powershell
python -m pip install -r tests/requirements.txt
python -B tools/verify.py
```

A rebuild creates a 3DSX in native/ and stages it in sd/3ds/CTRPulse21/. Debug paths are dropped during linking. The tests use the linked ELF symbol table. They depend on the devkitARM ABI and symbol names. They do not emulate a whole Horizon boot. [Source and credits](NOTICE.md) identify the pinned Flipper firmware, data and third-party licenses.
