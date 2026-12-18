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
five scripted titles. No racing speed or 3.0.16 device result is implied.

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
