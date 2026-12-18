# Michael64 N64 audio coverage

## What the hardware accepts

The final N64 Audio Interface (AI) transfers **signed, big-endian, interleaved
stereo PCM16** from RDRAM, left then right. It does not parse media containers
or decode ADPCM. A game's mono source is mixed or duplicated before AI. The
guest can change the sample rate; the native output is not inherently 32,
44.1 or 48 kHz. Use the Nintendo SDK's video-oscillator constants:

| Guest television mode | Nominal oscillator (Hz) |
| --- | ---: |
| NTSC | 48,681,812 |
| PAL | 49,656,530 |
| MPAL | 48,628,316 |

`AI_DACRATE` is a 14-bit sample-period divider: sample rate is the oscillator
divided by `AI_DACRATE + 1`. `AI_BITRATE` is the 4-bit **serial clock** half
period, not source bit depth or an audio format: when nonzero, bit clock is
oscillator divided by `2 * (AI_BITRATE + 1)`. A zero serial divider register
stops that clock. Proper stereo transmission requires
`AI_DACRATE + 1 >= 66 * (AI_BITRATE + 1)`; libdragon documents that values 1
and 2 for `AI_BITRATE` are too fast for a clean AI stream in practice.

The functional model implements aligned RDRAM addresses and lengths, the
documented 15-bit early / 18-bit later length fields, two DMA slots, enable,
busy/full, the buffer-activation interrupt and write-to-acknowledge, native
sample timing, and the delayed address carry after a DMA ending on an 8 KiB
boundary. Tests use artificial buffers and verify sign, channel order,
divisors, queue order, status, interrupt acknowledgment and the carry result.
Invalid serial settings suppress samples instead of imitating garbled DAC
output. DMA arbitration, exact register/interrupt-cycle calibration against
a console, underrun decay, DAC analog response, and handheld host output
remain unverified or outside this model. Host resampling belongs above AI
and must not change guest timing or report a higher native precision.

## What games may store or synthesize

| Layer | Formats and semantics | Michael64 status |
| --- | --- | --- |
| AI/DAC input | Interleaved signed stereo PCM16, game-selected native rate | Functional AI unit implemented; no retail game/RG DS output proven |
| Stock audio-library sample data | `AL_RAW16_WAVE` uncompressed source and `AL_ADPCM_WAVE` Nintendo VADPCM with predictor codebook and optional loop state | Must run actual RSP audio microcode; not decoded by AI |
| SDK authoring and bank data | AIFF / compressed AIFC during authoring; `.ctl` control and `.tbl` wavetable banks; Standard MIDI or compressed sequences for playback | Parsed by guest software; not additional AI wire formats |
| Engine-specific and homebrew formats | Games may supply arbitrary CPU decoders or custom RSP microcode; for example, libdragon WAV64 commonly supports raw PCM, VADPCM, Opus or ULC | Coverage requires guest CPU/RSP execution and format-specific fixtures, not one assumed universal ROM audio decoder |
| Controller voice peripheral | VRU microphone / command and recognition path | Separate Joybus device, not AI playback |

Primary references: [Nintendo RCP register definitions](https://ultra64.ca/files/documentation/online-manuals/man/header/rcp.htm);
[Nintendo AI I/O overview](https://ultra64.ca/files/documentation/online-manuals/man/pro-man/pro08/08-08.html);
[Nintendo audio file formats](https://ultra64.ca/files/documentation/online-manuals/man/pro-man/pro19/19-01.html);
[libdragon AI register notes](https://libdragon.dev/ref/group__lowlevel.html);
[libdragon hardware workaround](https://github.com/DragonMinded/libdragon/blob/trunk/src/audio.c);
[libdragon audio playback API](https://libdragon.dev/ref/group__audio.html).
