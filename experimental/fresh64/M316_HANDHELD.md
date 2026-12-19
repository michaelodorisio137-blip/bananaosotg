# Michael64 on RG DS, December 18, 2026

## Using the experimental emulator

Select **Michael64 Experimental: 64DD** in the Nintendo 64 graphics menu.
Press **Menu** or click **R3** during startup or play to pause on the top
screen. Choose with the D-pad and A. B or a second press of Menu or R3
resumes. Resume is selected initially. **Quit to library** and the existing
L + R + Start shortcut both finish rendering and flush pending game and Pak
writes. Use the game's own save function first. There is no save state.

The built-in Menu key can arrive as BTN_MODE or KEY_F1 on a separate Linux
input device. The frontend handles it independently of guest controller
reads. The pause loop stops guest execution, queued audio playback and
rumble. Paused time is excluded from pacing and FPS measurements.

## Reading the display

The LCD counter measures frames presented. The suffix covers the last
measurement interval. **GPU** means at least one RDP compute batch completed
on a Mali, Panfrost or Panthor renderer. **GL** means an OpenGL batch ran
on another driver, including software GL in forced host tests. **CPU**
means no successful batch in the interval or that fallback is active.
The menu displays the driver and cumulative batch count or fallback reason.
Full details go to `/data/banana/launch-logs/n64-experimental.log`.

The handheld requests GLES presentation on KMS. The hardware path tries
an ES 3.1 compute context on the presentation display, with a surfaceless
option for devices without a pbuffer. Without a current EGL display it can
use Mesa's surfaceless platform. Hardware mode submits all supported batches
and rejects software drivers. Auto mode also keeps small batches on CPU.
The CPU still runs the guest CPU, RSP and the ordered RDP resolver.

## Evidence

On 3.0.15 the tester reached Super Mario 64 gameplay, with LCD readings of
3–4 FPS. The tester also reached Mario Kart 64 gameplay with full audio.
The 6 FPS photograph is of the title screen. Mario Kart 64 was outside the
five scripted titles. No racing speed was measured.

On 3.0.16 the RG DS displayed **4.0 FPS GPU** during the Super Mario 64
letter scene. Hardware dispatch succeeded in that interval. The LCD
measurement alone cannot locate the bottleneck.

On an x86-64 host a 6.2 billion step Super Mario 64 replay took 117.51 s
before and 103.52 s after the RSP and raster changes (one software run
each, including instrumentation). All 1,807 accepted frames matched within
the central 320×224 region. Final RDRAM, CPU and audio hashes matched.
The scene was rendered before two late black fills covered the first and
last eight rows. The presentation path retains the original pixels under
matched terminal fills on a complete 320×240 scene. Guest writes remain
intact. Four additional frame changes were visible. This handles a specific
mask pattern and does not establish coverage of all games.

GLES 3.2 via Mesa llvmpipe and the CPU renderer agreed on frame, audio,
memory and CPU fingerprints for 4,247 frames of Super Mario 64, GoldenEye
007, Shadows of the Empire, Rogue Squadron and Conker's Bad Fur Day using
the [scripted runs](M315_OPENGL.md). The host runs do not predict RG DS
speed. Check the HUD and menu on the device to identify the active path.

## Development measurements after 3.0.16

The development renderer packs a span length and output offset into one
word and a workgroup index and row address into another. Draws without
depth tests or writes use one result word per pixel. The CPU uses the
same integer sample positions for partial coverage. Draws using Z still
return a full second word. The mixed-format test also checks 1024-wide
spans, coverage, reserved colors and projected edges.

For the scripted letter sequence from 1.5 to 2.1 billion guest steps,
191 frames required 382 dispatches. Payloads exclude driver overhead.

| Buffer data | 3.0.16 | Development |
| --- | ---: | ---: |
| Upload bytes | 221,573,080 | 194,273,568 |
| Readback bytes | 307,776,640 | 210,608,064 |
| Total bytes | 529,349,720 | 404,881,632 |

Total payload fell 23.5%. A single llvmpipe host run took 11.49 seconds
versus 11.12 seconds for the baseline. Device FPS impact is unknown.
The new pause screen reports milliseconds per presented frame over the
last sampled interval. GL includes upload, driver wait, readback and
context switching. Resolve covers CPU processing after the data returns.
Other costs include guest instructions, RSP, packet preparation, audio,
presentation and pacing. Neither value measures GPU utilization.

## MikeOS 3.0.17 launcher

Both interactive independent launch modes wait at the disk launcher entry
for a fresh Start press. Holding Start while entering the screen does not
launch. B returns to the library. The prompt executes no guest instructions
and is excluded from the speed counters. The cartridge-test route still
uses the original isolated handoff fixture. Trace-only commands are unchanged.

### Earlier live-insertion experiment (superseded)

The 64DD mode starts with a connected drive but no inserted media. It
shows native IPL video without the 3.0.17 frontend prompt or FPS overlay.
After the empty-drive status has been observed and the logo intro has
had 240 visible fields, a new Start press sets Disk Present and Disk
Changed in the running ASIC. The cartridge-test mode bypasses this
screen so it remains an explicitly separate diagnostic.

The supplied US IPL reached its own animated logo and clock on the host.
Cold boot with media present reached the cartridge application. In the
empty-drive run, inserting the same disk after the animation let the
IPL acknowledge media change, but it kept polling RTC without seeking
or handing off. That is an unresolved release blocker; no OTA is produced
by this development branch.


### 64DD cartridge and disk tabs (unreleased)

Boot the original 64DD IPL with an empty drive on the top LCD. The bottom
menu defaults to **Cartridge** when opened from an N64 game, and to **64DD
Disks** when opened from the standalone library. Left/Right or Menu switches
the tabs. Up/Down selects a disk. A fresh Start after the original screen is
ready resets only the emulated console. Start on Cartridge runs the selected
cartridge startup; Start on Disks restarts the original IPL with that disk
mounted. The previous real IPL frame stays on top until the new program
draws. No new prompt, physical reboot, file modification, or automatic
fallback occurs. A disk that cannot be mounted is reported on the bottom
screen without leaving the native menu.

The disk picker is a read-only browser, and the native disk parser is still
limited to compatible US type-6 logical NDD layouts. Disk writes and save
persistence are not supported. The bottom renderer uses SDL's existing DRM fd
and refuses a shared or uncertain output. The selected cartridge path works
without the additional screen if the route is unavailable, but the disk
picker does not borrow the top panel.

Host verification: the supplied US IPL reached its own empty-drive screen,
then a reset into Super Mario 64 reached the cartridge application and
produced ten new frames. A second run selected an original homebrew NDD; the
unmodified IPL loaded and executed its guest code after the reset. SDL dummy and Mesa GLES smoke tests, mocked KMS
route isolation and restore, launcher argument handling, and library
installation passed. Physical RG DS output and retail NDD games are unverified.
