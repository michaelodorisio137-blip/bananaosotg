# Instagram web uploader
This is a staged integration, not an installed or validated browser.
It opens Instagram's official site in a persistent local Firefox profile. Sign in there, choose Create, select media from local storage, review the caption and explicitly publish. No passwords, tokens or media are sent by the launcher.
Prerequisites: a functional ARM64 Firefox build, a compatible graphical session on RG DS, a file picker with access to SD card media, and a successful on-device login/upload test. Browser policies in this repository do not supply those prerequisites.
Run integrate.py only against a compatible firmware image. The installer refuses firmware without Firefox; do not ship a dead menu item. Validate launch, photo and video selection, and return to the main menu before publishing an OTA.
