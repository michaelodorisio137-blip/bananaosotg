# Michael64 cartridge hardware and saves

Select cartridge hardware using verified board/revision evidence or an explicit override. The retail header does not generally declare a save type. The internal ROM title remains the storage namespace for all per-game files; hardware selection is deliberately separate. Unknown is not the same as no save. Normalize z64, v64, and n64 byte orders before inspecting the header.

| Device | Raw storage | Verified scope in this branch |
| --- | ---: | --- |
| No onboard save | 0 | Explicit no-device profile; optional Controller Pak is independent. |
| EEPROM 4 Kbit | 512 bytes | Functional 8-byte Joybus blocks and per-title file. Used by the three North American baseline games below. |
| EEPROM 16 Kbit | 2,048 bytes | Functional 8-byte blocks, separate ID, per-title file. EEPROM busy timing remains open. |
| Battery SRAM 256 Kbit | 32,768 bytes | Raw big-endian byte order, PI access and DMA, per-title file. |
| Banked SRAM 768 Kbit | 98,304 bytes | Dezaemon 3D: three 32 KiB banks at physical 08000000/08040000/08080000, packed into one file. |
| FlashRAM 1 Mbit | 131,072 bytes | Functional PI command, ID/status, page programming and erase. Multiple Macronix and Matsushita IDs; old word-indexed and new byte-indexed array reads. Program/erase busy timing and board-wide model selection remain open. |
| SRAM 1 Mbit | 131,072 bytes | Contiguous homebrew/flashcart extension, not a confirmed retail requirement. |
| Controller Pak | 32,768 bytes per port | Separate per-title and per-port files; no host-side formatting. |
| Transfer Pak | Inserted GB/GBC cartridge dependent | Supports a subset of GB mappers; GB RTC, launcher persistence and several mappers are not complete. |

- Dōbutsu no Mori pairs FlashRAM with cartridge RTC. Clock command behavior is modeled, but battery-backed clock persistence remains open.
- Mario no Photopi has two removable SmartMedia slots; neither is ordinary PI SRAM. Morita Shōgi 64 combines EEPROM and a built-in modem. Randnet Modem is a separate cartridge peripheral. SmartMedia and modem emulation are open; emulation would not restore a historical network service.
- N64DD is separate: drive IPL and controller, variable disk geometry, disk RTC, and writable disk areas. Cartridge saves do not substitute for disk writes. Disk types 0–6 have 38,444,480 / 29,501,120 / 21,303,040 / 13,850,240 / 7,142,720 / 1,942,080 / 0 writable bytes.
- Raw files are exact-size, guest-order device data; emulator save states are versioned snapshots, not battery files. Writes are staged and exact-size reads reject malformed files. No automated import conversion is provided.

The opt-in EverDrive ED homebrew header supports save selectors 0–6 and a cartridge RTC flag. It is not used as proof of retail board configuration. The [CC0 MAME board/ROM list](https://github.com/mamedev/mame/blob/master/hash/n64.xml) documents the board/chip combinations used as initial anchors. Many rows lack chip evidence; a complete independently verified per-revision retail database is not yet present.

Sources: [Nintendo EEPROM programming manual](https://ultra64.ca/files/documentation/online-manuals/man/pro-man/pro26/26-06.html), [Nintendo PI domains](https://ultra64.ca/files/documentation/online-manuals/man/pro-man/pro27/27-01.html), [N64 Flash hardware measurements](https://n64brew.dev/wiki/Flash), [EverDrive X7 manual](https://krikzz.com/pub/support/everdrive-64/x-series/everdrive-64-manual.pdf#page=12), [64DD disk types](https://ultra64.ca/files/documentation/online-manuals/man-v5-2/allman52/64ddman/dd11/11-05.htm).
