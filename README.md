# Latest: CTR Pulse 2.2

[Download the 2.2 homebrew binary](v2.2/sd/3ds/CTRPulse22/CTRPulse22.3dsx) | [2.2 source and installation](v2.2/README.md)

The original 2.0 documentation follows below.

---

# CTR Pulse 2.0

Native infrared remote for the original Nintendo 3DS (CTR-001) with Luma3DS. Both transmitters use the console's rear IR window. The app contains the Samsung and LG layouts, four universal libraries, a Flipper file reader and writer, and a two-sample learner. There is no network relay, external emitter or installation to system memory.

**Hardware status** · The operator tested CTR Pulse 1.1 and reported that every TV button tried worked, including Power. This release preserves the same single-press timing for those layouts. Version 2.0 has passed offline tests, including saving a simulated capture, reopening it and replaying it. Physical reception, range and replay from this new build still require a console test. [Read the test record](evidence/TEST-RECORD.md).

![Simulated original 3DS remote screens](evidence/remote.png)

## Install

Copy `sd/3ds/CTRPulse2/CTRPulse2.3dsx` to **/3ds/CTRPulse2/CTRPulse2.3dsx** on your SD card. The SD archive already has the correct folder structure. Keep your current files on the card. The 1.1 app in `/3ds/CTRPulse/` is separate. Start **CTR Pulse 2** in Homebrew Launcher. The app creates its data folder if needed. No additional system module or firmware patch is required.

If you already have the 1.1 field build and use ftpd, [the optional installer](tools/install_ftpd.py) can copy the new file over a trusted local network. Open ftpd, read its address, and run `python tools/install_ftpd.py ADDRESS PORT` from a Windows terminal in the source folder. The script identifies the old build by its hash, leaves it in place and checks a download of the new file. Exit ftpd before starting the remote.

## First field test

1. Confirm a familiar command first. From the Samsung layout use Vol - with A, then restore the previous volume using Vol +. Use the same output, aim and distance that worked before. If your earlier test used the LG layout, press L and choose LG.
2. Press **X** on the Samsung or LG screen. Point an IR handset at the rear window from 2–10 cm away. Aim away from the TV while learning. Choose a key that you know uses IR.
3. Press **A** on the 3DS. While Listening appears, tap the handset key briefly and release it. Wait for the result. Repeat the same steps for a second sample.
4. After a match, use **X** to give it a label, or keep the suggested Key number. Press **A** to save. Look for the saved confirmation. The app verifies the file after writing it.
5. Exit with START and put the handset away. Reopen CTR Pulse 2, press **L** and open **My remote**. Select the saved key and use A to send. Try SIR first. If needed switch with R to TX-RC and check the pin with Y. Hold **SELECT** and tap **A** on a recognized Power key.
6. Watch the TV. Repeat with the IR window blocked by an opaque barrier, then clear again. Record the selected key, mode, distance and observed response. A status message alone does not establish optical success.

![Simulated learning sequence](evidence/confirm.png)

## Controls

| On the remote | Action |
|---|---|
| D-pad or touchscreen | Select a key. Touch the top arrows to move 12 keys at once. |
| A or Send | Send the selected key once, including any required protocol repeats. |
| SELECT + A | Confirm recognized Power keys or recordings longer than 750 ms. Hold B to stop a long TX-RC recording during a pause over 4 ms. |
| L | Open Remotes. Choose Samsung, LG, My remote, a universal library or an imported remote. |
| R | Cycle SIR, TX-RC and Pair 36. Changing output resets trim. |
| X | Learn a key. On a universal candidate grid X saves the candidate to My remote. |
| Y | Check TX-RC if needed. Otherwise open Signal details. |
| B | Open Tools or return to the remote. |
| START | Exit from a normal screen. A transmission or listening window may need to finish first. |

In lists, tap an item or use the D-pad and A. For Tools, tap the row to select and A to perform the action. L and R change list pages. Any physical command can have an unexpected function if a file is mislabeled. Power detection covers familiar labels and the two known power codes. It cannot identify every raw recording. Test only with devices you control.

## Learn and save

While learning, **Y** cycles the capture mode and begins again. **R** restarts the current mode. **B** cancels without saving. Two captures must agree and a separate A press saves them. A different second capture becomes the new first sample.

- **Auto** samples the receive pin. It validates known commands and can preserve an unfamiliar envelope with a measurable carrier. It can also recognize some known pulse-distance commands when only starts or levels are available.
- **Raw** keeps the measured envelope and estimates the carrier. It resolves shorter gaps. Missed pulses may look like pauses, so use short, consistent handset taps.
- **Burst** times changes in the operating system's receive count. Try it if you see received bytes without a clean carrier. It can recognize NEC, NEC42, Samsung32, Pioneer, RCA and Kaseikyo when timing and redundancy agree. It refuses batched counts or ambiguous data. It does not recover unknown raw timings.

If a smart remote uses radio for some buttons, try an ordinary IR handset. A known IR source and a separate receiver or camera sensitive to IR can help diagnose failures. A camera cannot verify the command or the carrier. Try small changes in distance, reduce direct sunlight, and avoid holding the key down. A successful capture is still a candidate until the appliance responds.

## Remotes and files

Copy version 1 Flipper [infrared files](https://developer.flipper.net/flipperzero/doxygen/infrared_file_format.html) to `/3ds/CTRPulse2/remotes/` and reopen the app. The browser scans up to four subfolder levels, 512 SD remotes, 2,048 buttons per file, 1 MiB per file and 47 bytes per button name. The renderer shows ASCII labels. Files on SD are indexed by relative path. For the large public IRDB, select the devices you need.

- **Tools → Save to My remote** copies a working key from another remote. **My remote** combines learned and copied buttons in `/3ds/CTRPulse2/MyRemote.ir`. You can rename, move or remove individual entries there. Removal needs SELECT + A. The previous version is retained in `MyRemote.ir.bak` after edits.
- **Tools → Export copy** in My remote creates a separate named `.ir` file in the remotes folder. It will not replace an existing file. Imported remotes are opened for reading only.
- **Universal libraries** contain TV, audio, projector and air conditioner controls. Pick a function, try a candidate, then press X to save a working one. The candidate number is local to that function. Tools → Change function returns to its list.
- **Hold A** defaults to off. Enabling it in Tools steps through candidates in one universal group while held. In ordinary remotes it repeats discrete button presses. Release to stop after the current send. A hold is limited to 12 sends. A warning, error, or long sequence stops progression. Use particular care with volume. The app does not activate a library sweep at startup.

## Output and timing

SIR uses the serial IR method tested with version 1.1. It sends an entire press in one transfer. TX-RC schedules individual pulses on the original console with a target duty of one-sixth. It requires CTR-001, Luma 13.0.2 or later as reported by Luma, verified memory mapping and a Y pin check. A changed pin state, slow polling or long timing interruption can stop a send. Only try the direct mode after the check passes. Pair 36 is an experimental serial alternative for 35–40 kHz entries.

Auto frames uses the protocol minimum, including the three Sony frames or two Pioneer frames where required. Tools → Frames per press requests a minimum of 2–5 instead. A short repeat may differ from the first frame. Raw uses the supplied full sequence, including internal silences. Extra raw copies use a recorded final silence if available, otherwise 45 ms. **Shorten pulses** adjusts the end of each burst by 0, 80 or 160 microseconds, keeping the next start fixed. Leave it at 0 unless measurement indicates a reason to change it.

The original file's duty cycle is retained as metadata. The built-in hardware sets the actual pulse shape. There are intentional limits on carrier rate, activity, duration and buffer size. See [engineering notes](evidence/TEST-RECORD.md). The software is not a substitute for every capability or the optical performance of a Flipper Zero.

## Diagnostics and removal

The app writes `events.csv` and the most recent `last_rx.bin` inside its folder. Use Y for the last status. The recorded timing and skips describe software requests. If the last action aborted because of repeated timing or pin warnings, switch to SIR. If shutdown or cleanup fails, exit and restart. The tools menu's test output sends a short diagnostic pattern or runs the TX check. It does not send the selected button.

To uninstall, exit the app, back up any remotes you want to keep, then remove only `/3ds/CTRPulse2/`. This leaves CTR Pulse 1.1 untouched.

## Rebuild and verify

From Windows PowerShell with devkitPro installed, use `./build.ps1`. Use `-DevkitPro` with a custom installation root. A devkitPro shell can use `make -j4` inside `native/` instead. All codec source, IR libraries, the generated font and the app icon are included. The optional `native/font.py` regenerates the glyph table from the bundled fonts.

For the offline test suite use the same Python interpreter for the following commands.

```powershell
python -m pip install -r tests/requirements.txt
python -B tools/verify.py
```

The tests use the unstripped linked ELF. They depend on the devkitARM ABI and symbol names. They do not emulate a whole Horizon boot. [Source and credits](NOTICE.md) identify the pinned Flipper firmware, data and third-party licenses.
