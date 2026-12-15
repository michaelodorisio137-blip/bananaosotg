# True analog input for patched DS games
The normal RG DS KMS standalone melonDS (launch without the separate Vulkan
renderer) provides proportional stick input to emulator-ready CPAD game patches.
It neither synthesizes touch nor installs a ROM/cheat patch automatically.

Use the CPAD patch for the exact game revision. Use an emulator-ready ARM9-only
version from [ds-emu-dac](https://github.com/bmpriest/ds-emu-dac), not the
original 3DS RTCom relay. If using a melonDS .mch cheat, enable just one
compatible CPAD code in the Cheats page and restart the game to change between
patch variants. For a prepatched ROM, put a plain text file beside it named
`game.nds.cpad` (for a ZIP, `game.zip.cpad`) with one of these words:
`left` (movement only), `packed` (packed dual stick), or `extended`
(extended dual stick layout used by certain mods). Remove the sidecar to
disable. Do not use a sidecar for an unpatched game.

Compatible examples include emulator-ready Super Mario 64 DS CPAD to test
walking versus running at different stick angles, and Metroid Prime Hunters
CPAD + Nub for left movement and right aim with the matching revision.
The D-pad and lower touchscreen retain their regular behavior. The digital
stick mode stays unchanged when no compatible patch is enabled. DS mode only;
shoulder remapping and gyro are not part of this bridge. Slot-2 analog patches
are a different protocol.
