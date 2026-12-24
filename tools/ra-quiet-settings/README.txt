MikeOS stock RetroArch 1.22.2 settings only, based on released 3.0.28.19.
The same lightweight settings helper runs once before each normal or reflection
frontend launch. Both ELF binaries, emulator cores, and MikeOS menus are
unchanged. Apply all notification categories and both OSD masters; preserve
user game/core settings apart from notification keys, and preserve config
ownership and modes. No persistent process or emulation overhead.

Stock RetroArch draws its own FPS/font-based counters through the same OSD
master. They are hidden at the user's request to disable all notifications.
MikeOS's private numeric diagnostics, on-screen MikeOS menu and any HUD drawn
directly by a game remain unaffected. The helper does not disable achievements,
cheats, screenshots, saves or emulator features; only their notifications.
A change made by the user during RetroArch runtime is restored to quiet
settings on the next launch. Physical RG DS confirmation remains pending.
