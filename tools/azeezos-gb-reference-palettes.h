/* Four DMG shades each for BG, OBP0 and OBP1, ordered light to dark.
 * ROM identifiers: libretro/libretro-database, metadat/no-intro/Nintendo - Game Boy.dat
 * Each profile maps selected reference colors to DMG drawing layers.
 */
#include <mgba/internal/gb/io.h>

#define AZ_REFERENCE_PALETTE "AzeezOS Reference (Auto)"

/* Super Mario Bros. (NES), GroundPaletteData and PlayerColors.
 * https://gist.github.com/strfry/5788896
 * RGB conversion: libretro/libretro-fceumm src/palettes/palettes.h, palette[].
 * BG uses indices 30/22/1A/0F, Mario uses 22/27/16/18, other objects 22/27/17/0F.
 */
static const uint32_t azMario[12] = {
    0xFFFFFF, 0x5D96FF, 0x00AA00, 0x000000,
    0x5D96FF, 0xFF9A38, 0xDB2800, 0x8A7100,
    0x5D96FF, 0xFF9A38, 0xCB4D0C, 0x000000
};

/* Link's Awakening DX, Mabe Village background and Link / orange object colors.
 * https://github.com/zladx/LADX-Disassembly/tree/main/src/data/palettes
 * overworld.asm (OverworldPalette03), default_sprites.asm (ObjectPalettes).
 */
static const uint32_t azZelda[12] = {
    0xF8F888, 0x20B048, 0x084828, 0x000000,
    0xF8F888, 0xF8B888, 0x10A840, 0x000000,
    0xF8F888, 0xF8B888, 0xF87808, 0x000000
};

/* Pokemon Crystal: daytime green ground, red and blue NPC palettes.
 * https://github.com/pret/pokecrystal/blob/master/gfx/tilesets/bg_tiles.pal
 * https://github.com/pret/pokecrystal/blob/master/gfx/overworld/npc_sprites.pal
 * Source RGB5 values are left-shifted three bits for GBVideoSetPalette.
 */
static const uint32_t azPokemon[12] = {
    0xB0F850, 0x60C808, 0x287000, 0x383838,
    0xD8F8D8, 0xF89850, 0xF83808, 0x000000,
    0xD8F8D8, 0xF89850, 0x5048F8, 0x000000
};

static const struct {
    uint32_t crc;
    const uint32_t* colors;
} azGbPaletteDatabase[] = {
    { 0x4407C759, azZelda }, /* Legend of Zelda, The - Link's Awakening (Canada) (Fr) */
    { 0xBF2AB18B, azZelda }, /* Legend of Zelda, The - Link's Awakening (France) */
    { 0x760AB4E7, azZelda }, /* Legend of Zelda, The - Link's Awakening (Germany) */
    { 0x8CF27C90, azZelda }, /* Legend of Zelda, The - Link's Awakening (USA, Europe) */
    { 0x7D1B6CD6, azZelda }, /* Legend of Zelda, The - Link's Awakening (USA, Europe) (Rev 1) */
    { 0x34D08E7B, azZelda }, /* Legend of Zelda, The - Link's Awakening (USA, Europe) (Rev 2) */
    { 0xB77BE1E0, azPokemon }, /* Pocket Monsters - Aka (Japan) (Rev 1) (SGB Enhanced) */
    { 0x13652705, azPokemon }, /* Pocket Monsters - Aka (Japan) (SGB Enhanced) */
    { 0xE4468D14, azPokemon }, /* Pocket Monsters - Ao (Japan) (SGB Enhanced) */
    { 0x37AE8DC4, azPokemon }, /* Pocket Monsters - Midori (Japan) (Rev 1) (SGB Enhanced) */
    { 0xBAEACD2B, azPokemon }, /* Pocket Monsters - Midori (Japan) (SGB Enhanced) */
    { 0x9C336307, azPokemon }, /* Pokemon - Blaue Edition (Germany) (SGB Enhanced) */
    { 0xD6DA8A1A, azPokemon }, /* Pokemon - Blue Version (USA, Europe) (SGB Enhanced) */
    { 0xD95416F9, azPokemon }, /* Pokemon - Edicion Azul (Spain) (SGB Enhanced) */
    { 0xD8507D8A, azPokemon }, /* Pokemon - Edicion Roja (Spain) (SGB Enhanced) */
    { 0x9F7FDD53, azPokemon }, /* Pokemon - Red Version (USA, Europe) (SGB Enhanced) */
    { 0x89197825, azPokemon }, /* Pokemon - Rote Edition (Germany) (SGB Enhanced) */
    { 0x50E2FC1D, azPokemon }, /* Pokemon - Version Bleue (France) (SGB Enhanced) */
    { 0x337FCE11, azPokemon }, /* Pokemon - Version Rouge (France) (SGB Enhanced) */
    { 0x4D0984A9, azPokemon }, /* Pokemon - Versione Blu (Italy) (SGB Enhanced) */
    { 0x2945ACEB, azPokemon }, /* Pokemon - Versione Rossa (Italy) (SGB Enhanced) */
    { 0x90776841, azMario }, /* Super Mario Land (World) */
    { 0x2C27EC70, azMario }, /* Super Mario Land (World) (Rev 1) */
    { 0xD5EC24E4, azMario }, /* Super Mario Land 2 - 6 Golden Coins (USA, Europe) */
    { 0xE6F886E5, azMario }, /* Super Mario Land 2 - 6 Golden Coins (USA, Europe) (Rev 1) */
    { 0x635A9112, azMario }, /* Super Mario Land 2 - 6 Golden Coins (USA, Europe) (Rev 2) */
    { 0xA715DAF5, azMario }, /* Super Mario Land 2 - 6-tsu no Kinka (Japan) */
    { 0xBF733E10, azMario }, /* Super Mario Land 2 - 6-tsu no Kinka (Japan) (Rev 1) */
    { 0x29E0911A, azMario }, /* Super Mario Land 2 - 6-tsu no Kinka (Japan) (Rev 2) */
    { 0x39A6684E, azZelda }, /* Zelda no Densetsu - Yume o Miru Shima (Japan) */
    { 0xEA20B82A, azZelda }, /* Zelda no Densetsu - Yume o Miru Shima (Japan) (Rev 1) */
};

#include "azeezos-gb-online.h"

static bool azCheckedPaletteFile;
static uint32_t azFileColors[12];
static const uint32_t* azMatchedColors;

static const uint32_t* azFindGbColors(uint32_t crc) {
    if (azCheckedPaletteFile) return azOriginal ? azGray : azMatchedColors;
    azCheckedPaletteFile=true;
    azMatchedColors=NULL;
    azPrepareDir();
    char path[PATH_MAX];
    if (azGamePath(path,crc,"off") && access(path,F_OK)==0) azOriginal=true;
    if (azOriginal) return azGray;

    const char* systemDir=NULL;
    if (environCallback(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY,&systemDir) && systemDir && *systemDir) {
        int n=snprintf(path,sizeof(path),"%s/azeezos/gb-palettes/%08x.rgb",systemDir,(unsigned)crc);
        if (n>0 && n<PATH_MAX && azReadRgb(path,azFileColors)) return azMatchedColors=azFileColors;
    }
    if (azGamePath(path,crc,"rgb") && azReadRgb(path,azFileColors)) return azMatchedColors=azFileColors;
    azStartFetch(azScreenshot(crc));
    if (!azMatchedColors) {
        for (size_t i = 0; i < sizeof(azGbPaletteDatabase) / sizeof(azGbPaletteDatabase[0]); ++i) {
            if (crc == azGbPaletteDatabase[i].crc) {
                azMatchedColors = azGbPaletteDatabase[i].colors;
                break;
            }
        }
    }
    return azMatchedColors;
}

static bool azApplyGbReferencePalette(void) {
    if (!core || core->platform(core) != mPLATFORM_GB) {
        return false;
    }
    struct GB* gb = core->board;
    if (gb->model != GB_MODEL_DMG || !gb->memory.rom ||
        (gb->memory.rom[0x143] & 0x80)) {
        return false;
    }
    struct retro_variable choice = { "mgba_gb_colors", NULL };
    if (environCallback(RETRO_ENVIRONMENT_GET_VARIABLE, &choice) && choice.value &&
        strcmp(choice.value, AZ_REFERENCE_PALETTE) != 0) {
        return false;
    }
    int hardwarePreset = 0;
    mCoreConfigGetIntValue(&core->config, "gb.colors", &hardwarePreset);
    if (hardwarePreset) {
        return false;
    }
    const uint32_t* colors = azFindGbColors(gb->romCrc32);
    if (!colors) {
        return false;
    }
    for (unsigned shade = 0; shade < 12; ++shade) {
        GBVideoSetPalette(&gb->video, shade, colors[shade]);
    }
    GBVideoWritePalette(&gb->video, GB_REG_BGP, gb->memory.io[GB_REG_BGP]);
    GBVideoWritePalette(&gb->video, GB_REG_OBP0, gb->memory.io[GB_REG_OBP0]);
    GBVideoWritePalette(&gb->video, GB_REG_OBP1, gb->memory.io[GB_REG_OBP1]);
    return true;
}

static void azClearGameColors(void) {
    azStopFetch();
    azStateDir[0]=0;
    azOriginal=azAttempted=azL3Down=azChord=azCheckedPaletteFile=false;
    azMatchedColors=NULL;
}

static void azGameColorControls(void) {
    if (core->platform(core)!=mPLATFORM_GB) return;
    struct GB* gb=core->board;
    if (gb->model!=GB_MODEL_DMG || !gb->memory.rom || (gb->memory.rom[0x143]&0x80)) return;
    bool down=inputCallback(0,RETRO_DEVICE_JOYPAD,0,RETRO_DEVICE_ID_JOYPAD_L3)!=0;
    if (down && inputCallback(0,RETRO_DEVICE_JOYPAD,0,RETRO_DEVICE_ID_JOYPAD_R3)) azChord=true;
    bool toggle=!down && azL3Down && !azChord;
    azL3Down=down;
    if (!down) azChord=false;
    if (toggle) {
        struct retro_variable choice={"mgba_gb_colors",NULL};
        int preset=0;
        mCoreConfigGetIntValue(&core->config,"gb.colors",&preset);
        if (preset || (environCallback(RETRO_ENVIRONMENT_GET_VARIABLE,&choice) && choice.value &&
                       strcmp(choice.value,AZ_REFERENCE_PALETTE)!=0)) return;
        azPrepareDir();
        azStopFetch();
        azOriginal=!azOriginal;
        bool saved=false;
        char path[PATH_MAX];
        if (azGamePath(path,gb->romCrc32,"off")) {
            if (azOriginal) {
                FILE* marker=fopen(path,"wb");
                if (marker) saved=fclose(marker)==0;
            } else saved=unlink(path)==0 || errno==ENOENT;
        }
        azAttempted=false;
        azCheckedPaletteFile=false;
        if (!saved && !azOriginal) {
            /* Keep the displayed status consistent with an existing read-only marker. */
            if (azGamePath(path,gb->romCrc32,"off") && access(path,F_OK)==0) azOriginal=true;
        }
        azApplyGbReferencePalette();
        const char* text=azOriginal ? "GB colors: original grayscale" : "GB colors: automatic";
        if (!saved) text=azOriginal ? "Original grayscale (storage unavailable)" : "Auto colors (storage unavailable)";
        struct retro_message msg={text,120};
        environCallback(RETRO_ENVIRONMENT_SET_MESSAGE,&msg);
    }
    if (azFinishFetch(gb->romCrc32)) {
        azCheckedPaletteFile=false;
        azApplyGbReferencePalette();
    }
}
