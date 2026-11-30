/* Built-in ROM fixes for the AzeezOS mGBA integer core.
 * Record each revision separately. The list contains edits, not ROM images.
 */
#include <mgba-util/crc32.h>
#include <mgba-util/vfs.h>

struct AzeezRomEdit {
	size_t offset;
	uint8_t original;
	uint8_t replacement;
};

struct AzeezRomFix {
	size_t size;
	uint32_t crc;
	const struct AzeezRomEdit* edits;
	size_t editCount;
};

/* Super Mario Bros. Deluxe (USA, Europe), viewport object TEST01.
 * The first two edits update the cartridge's global checksum.
 */
static const struct AzeezRomEdit azMarioDeluxeViewport[] = {
	{ 0x0014E, 0xBF, 0xC0 },
	{ 0x0014F, 0xDF, 0xEF },
	{ 0x02834, 0xB8, 0xF8 },
	{ 0x028E1, 0xB8, 0xF8 },
	{ 0x02AD1, 0xB0, 0xE0 },
	{ 0x02C8E, 0xB0, 0xE0 },
	{ 0x22067, 0xB0, 0xE0 },
};

static const struct AzeezRomFix azRomFixes[] = {
	{ 1048576, 0xA4CD26FF, azMarioDeluxeViewport,
	  sizeof(azMarioDeluxeViewport) / sizeof(azMarioDeluxeViewport[0]) },
};

static bool azRomFixMatches(const struct AzeezRomFix* fix, const uint8_t* bytes) {
	for (size_t i = 0; i < fix->editCount; ++i) {
		const struct AzeezRomEdit* edit = &fix->edits[i];
		if (edit->offset >= fix->size || bytes[edit->offset] != edit->original) {
			return false;
		}
	}
	return doCrc32(bytes, fix->size) == fix->crc;
}

static struct VFile* azApplyRomFix(struct VFile* rom) {
	const ssize_t size = rom->size(rom);
	for (size_t i = 0; i < sizeof(azRomFixes) / sizeof(azRomFixes[0]); ++i) {
		const struct AzeezRomFix* fix = &azRomFixes[i];
		if (size != (ssize_t) fix->size) {
			continue;
		}

		const uint8_t* bytes = rom->map(rom, fix->size, MAP_READ);
		if (!bytes) {
			return rom;
		}
		struct VFile* patched = azRomFixMatches(fix, bytes)
			? VFileMemChunk(bytes, fix->size) : NULL;
		rom->unmap(rom, (void*) bytes, fix->size);
		if (!patched) {
			continue;
		}

		uint8_t* writable = patched->map(patched, fix->size, MAP_WRITE);
		if (!writable) {
			patched->close(patched);
			return rom;
		}
		for (size_t j = 0; j < fix->editCount; ++j) {
			const struct AzeezRomEdit* edit = &fix->edits[j];
			writable[edit->offset] = edit->replacement;
		}
		patched->unmap(patched, writable, fix->size);
		rom->close(rom);
		return patched;
	}
	return rom;
}
