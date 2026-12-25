#!/usr/bin/env python3
"""Pinned doubletake integration patches: one truthful readiness marker in
sender AFTER accepted negotiated setup and capture initialization, and one
diagnostic-only flag enabling the LG fixture's existing expected NTP fallback.
Never ship diagnostic receiver. Do not alter protocol/security behavior."""
import pathlib,sys
root=pathlib.Path(sys.argv[1])
mode=sys.argv[2]
def patch(path,old,new):
    p=root/path;s=p.read_text()
    if s.count(old)!=1:raise SystemExit('unexpected pinned source anchor '+repr(old))
    p.write_text(s.replace(old,new))
if mode=='sender':
    patch('cmd/doubletake/main.go','\t\tif err == nil {\n\t\t\terr = session.StreamMedia(ctx, capture)\n\t\t}',
          '\t\tif err == nil {\n\t\t\tlog.Println("MIKEOS_AIRPLAY_MEDIA_READY")\n\t\t\terr = session.StreamMedia(ctx, capture)\n\t\t}')
elif mode=='receiver':
    p='cmd/doubletake-test-receiver/main.go'
    patch(p,'\tforceNTP := flags.Bool("ntp", false, "advertise and use NTP independently of the selected profile")',
            '\tforceNTP := flags.Bool("ntp", false, "advertise and use NTP independently of the selected profile")\n\tallowNTPFallback := flags.Bool("accept-ntp-fallback", false, "allow authenticated NTP fallback after incomplete PTP negotiation (upstream LG fixture)")')
    patch(p,'\t\tForceNTP:          *forceNTP,','\t\tForceNTP:          *forceNTP,\n\t\tAcceptNTPFallback: *allowNTPFallback,')
    patch(p,'p.VideoDecoded, p.VideoPlayed, p.AudioSamples,', 'p.VideoDecoded, p.VideoPlayed, p.VideoChanges, p.AudioSamples,')
    patch(p,' video_decoded=%d video_played=%d audio_samples=%d',' video_decoded=%d video_played=%d video_changes=%d audio_samples=%d')
else:raise SystemExit('mode sender or receiver')
