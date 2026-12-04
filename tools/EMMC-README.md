# AzeezOS 3 internal eMMC engineering candidate
Based on successful unified OTA 3.0.0-dev.47225442465. Original RG DS only, not Plus.

This is a whole-disk image for internal eMMC only, not an OTA and not an SD-card image. It replaces the Android partition table and Android installation. Do not flash it onto the ROM SD card. Do not flash until hardware identification and the flashing path have been verified. The image does not contain a write-to-device script.

Both system slots are prepopulated and uniquely named; the internal data partition is created on first boot. The SD card is initially mounted read-only when it has a roms directory. USB support stays on the existing separate path. Hardware boot and recovery remain unverified. Do not install standard SD-channel OTA updates on this candidate until internal layout support is integrated into that channel.

CI checks OTA provenance, archive checksums, both root slots, boot configuration and GPT layout. It does not establish hardware bootability.
