# Diagnostics release gates for Michael64

The parser accepts the numeric split emitted by the separate Michael64
split-profile branch. A split is included only alongside its associated
combined interval; unavailable estimates are dropped rather than zero-filled.
This staging work does not change the emulator binary or installable firmware.

Before releasing the diagnostics feature:

- Build the instrumented Michael64 into the same firmware candidate. Collect
  bounded, separately labeled samples for authentic 64DD Insert Disk boot
  and a repeatable Super Mario 64 startup span. Do not infer scenes from
  filenames or treat a single latest interval as a controlled benchmark.
- Set up account-bound private HTTPS receipt and authenticated readback.
  Verify device enrollment, explicit Send, successful receipt status,
  offline retry of the approved batch, and disabling/revocation. Do not
  bundle credentials or ask the player to transfer files.
- Compare the two fixed windows on an RG DS against the OTA 23 baseline.
  Report emulation speed and video cadence separately, with CPU/IO,
  renderer timing, RSP estimate and sample count. Leave the normal feed
  unchanged until the feature is verified end to end.
