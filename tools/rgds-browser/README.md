# DS-style AzeezOS browser bring-up

Native WPE WebKit 2.54+ and SDL2, not a DS ROM, remote-rendered viewer, or Firefox desktop session. One web process renders one page; SDL makes both physical screens from those pixels.

- Overview: the touch screen shows a draggable zoom scope over an actual page snapshot, with a current-viewport fallback for very long pages. The other display shows the scoped region at reading scale. Swap puts the detail on the touch screen for following links.
- Fit: one 640px-wide viewport continues across the hinge, leaving a native toolbar on the bottom.
- URL entry, links, drag scrolling, a native alphabetic touch keyboard, Back/Forward/Reload, URL, screen swap, and quit are wired to real actions. Tap Saved to manage seven bookmarks or cancel a download. Downloads require confirmation. On RG DS, bookmarks and downloads use /data/mikeweb. Session data uses /run/mikeweb and clears on reboot. Handwriting is not implemented.

`make test` verifies screen and touch transforms. `make` requires the actual WPE WebKit 2.54+ SDK with WPEPlatform, SDL2, SDL2_ttf, and a font. The program refuses to run as root. `RGDS_BROWSER_HOST=1` permits two desktop windows or an SDL dummy host. `--smoke https://example.com/` requires a real, titled page, a document overview snapshot, and nonuniform WebKit pixels before returning success; a static toolbar or browser error does not pass. The existing AzeezOS Buildroot pin ships an older WPE branch in its package recipes, so the ABI build alone is not an installable firmware. Do not add a device launcher until the runtime and two-panel input work on the RG DS, without disabling the browser sandbox.

Reference: Nintendo DS Browser instruction manual (Overview and SSR modes), and WPEPlatform’s upstream browser and platform tutorials. No Nintendo artwork, code, or ROM payload is used.
