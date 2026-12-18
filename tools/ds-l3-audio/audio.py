#!/usr/bin/env python3
"""Michael DS optional PCM smoothing, still one conversion to the 48 kHz ALSA path."""
import sys
from pathlib import Path
p=Path(sys.argv[1])/"bananads/src/emu.cpp"
s=p.read_text()
old="    args.OutputSampleRate = 48000.0;"
assert s.count(old)==1
p.write_text(s.replace(old,old+"""
    // Keep the emulated sample clock and 48 kHz output. Interpolate PCM/ADPCM
    // channels only; melonDS's PSG/noise, timers and host resampling are unchanged.
    if(cfg_.flag("audio.pcm_smoothing", true)) {
        args.Interpolation = AudioInterpolation::Linear;
        Log(LogLevel::Info,"[audio] PCM smoothing enabled; 48000 Hz output\\n");
    }
""".rstrip()))
