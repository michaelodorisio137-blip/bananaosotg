# Scene-search speed candidate (28.81)

Scope: GB/GBC GameMan and GBA T2mGBA. This is a source-only candidate, not an OTA. The patches require exact source hashes; no per-title geometry, palette, HUD, save, audio, timing or layer settings are changed.

## GB/GBC
- Build exact, ordered two-byte postings lazily on the existing read-only background discovery worker. Select the least frequent pair in a query, then compare all original bytes. Overlapping matches, ordering, caps, ambiguity rejection, cancellation and live proof are preserved. Never cache rendered pixels.
- Reuse the immutable ROM index across searches; rebuild mutable WRAM/SRAM indexes from each immutable job snapshot. Release at ROM change/exit. Memory bounded at four bytes per indexed byte plus 256 KiB offsets per bank; ROM max 8 MiB. Allocation failure falls back to the original search.
- Reuse one exclusively owned snapshot structure; no repeated full tracker-array allocation/zero during lock loss. Copy only addressable provenance ranges; retain current worker cancellation, cadence, and native fallback.

## GBA
- Direct regular-text-map matching computes exact map and hardware ring column offsets once per live proof; same probes, budget, full native word comparison, source art validation and uniqueness threshold. Candidate pointer deduplication uses a bounded exact hash set, not an O(n²) scan. Long metatile table qualification now checks cooperative cancellation at 256-entry intervals. No change to foreground snapshot gate, live descriptor revalidation or async worker semantics.

## Host evidence (Jan 1, 2027)
- 4,096 exact queries with variable lengths/caps: random 1 MiB 36.16x; repetitive 32 KiB 20.38x; locally authorized Mario Deluxe 53.91x; locally authorized Wario Land 109.19x. Index construction included. All offsets identical. No ROMs are included here.
- Complete relocated DMG/CGB/DX discovery fixture (including rejection/invalidation): 0.377 s baseline vs 0.082 s indexed, 4.6x. Each positive fixture independently checked 53,760 exterior pixels; conflicting attributes withheld. Actual SameBoy committed-write/worker cancellation/teardown test passed.
- Actual user-provided Super Mario Land paired 5,000-frame controller replay: all 5,000 frame records identical, 2,848 locked frames, zero native, WRAM, SRAM, VRAM or expanded output mismatch.
- GBA four hardware ring layouts: 307,200 independently decoded pixels, movement, ambiguity and opt-out passed. Async pressure/cached reacquisition/toggle test passed. 30,000 direct proofs per host run: baseline 3.36–4.55 μs, candidate 2.32–2.81 μs (load varies). Meta matching optimization was deliberately discarded after inconsistent benchmark; only the cancellation checks retained.

ARM64 native CI verifies exact source hashes and builds both emulators. Host timing is not physical RGDS frame rate. No claim of full-speed or whole-game completion until device tests.
