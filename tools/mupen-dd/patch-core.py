#!/usr/bin/env python3
"""Port the private Michael64 reset NDD gate to pinned Mupen64Plus-Next, boot-only build."""
from pathlib import Path
import sys
root=Path(sys.argv[1]); here=Path(__file__).resolve().parent
core=root/'mupen64plus-core/src'; lib=root/'libretro/libretro.c'
def rep(p,a,b):
    s=p.read_text(); assert s.count(a)==1, (p,a,s.count(a)); p.write_text(s.replace(a,b,1))
# Original private gate and 64DD MMIO doorbell. New cross-thread signal is only
# observed from the frontend's own retro_run after the real guest writes it.
dd=core/'device/dd'; (dd/'mike_reset.h').write_text((here/'mike_reset.h').read_text())
rep(dd/'dd_controller.h','struct dd_controller\n{','#include "mike_reset.h"\nstruct dd_controller\n{\n    struct mike_reset* mike_reset;\n    const struct storage_backend_interface* mike_pending_disk;')
rep(dd/'dd_controller.h','void poweron_dd(struct dd_controller* dd);','void poweron_dd(struct dd_controller* dd);\nvoid mike_insert_reset_disk(struct dd_controller* dd);')
rep(dd/'dd_controller.c','    dd->disk = disk;','    dd->mike_reset = NULL;\n    dd->mike_pending_disk = NULL;\n    dd->disk = disk;')
rep(dd/'dd_controller.c','void read_dd_regs(void* opaque, uint32_t address, uint32_t* value)','''void mike_insert_reset_disk(struct dd_controller* dd)
{
    dd->idisk = dd->mike_pending_disk;
    dd->regs[DD_ASIC_CMD_STATUS] |= DD_STATUS_DISK_PRES | DD_STATUS_DISK_CHNG;
}

void read_dd_regs(void* opaque, uint32_t address, uint32_t* value)''')
rep(dd/'dd_controller.c','    /* disk presence test */','''    if (dd->mike_reset && !dd->idisk && reg == DD_ASIC_CMD_STATUS && !dd->mike_reset->seen_empty) {
        dd->mike_reset->seen_empty = 1;
        DebugMessage(M64MSG_STATUS, "Michael64 IPL observed empty drive");
    }
    /* disk presence test */''')
rep(dd/'dd_controller.c','''    struct dd_controller* dd = (struct dd_controller*)opaque;

    if (address < MM_DD_REGS || address >= MM_DD_MS_RAM) {
        DebugMessage(M64MSG_ERROR, "Unknown access in DD registers MMIO space %08x", address);
        return;''','''    struct dd_controller* dd = (struct dd_controller*)opaque;
    if (dd->mike_reset && address == MIKE_RESET_ADDRESS) {
        mike_reset_write(dd->mike_reset, address, value, mask);
        return;
    }

    if (address < MM_DD_REGS || address >= MM_DD_MS_RAM) {
        DebugMessage(M64MSG_ERROR, "Unknown access in DD registers MMIO space %08x", address);
        return;''')
# Mupen-Next's disk-open command has no libretro path fallback unlike main_run.
rom=core/'main/rom.c'
rep(rom,'    /* ask the core loader for DD disk filename */\n    char* dd_disk_filename', '    extern char* retro_dd_path_img;\n    /* ask the core loader for DD disk filename */\n    char* dd_disk_filename')
rep(rom,'        ? NULL\n        : g_media_loader.get_dd_disk(g_media_loader.cb_data);', '        ? (retro_dd_path_img ? strdup(retro_dd_path_img) : NULL)\n        : g_media_loader.get_dd_disk(g_media_loader.cb_data);')
main=core/'main/main.c'
rep(main,'    netplay_check_sync(&g_dev.r4300.cp0);\n    retro_return();','''    if (g_dev.dd.mike_reset) {
        struct mike_reset* state = g_dev.dd.mike_reset;
        extern void mike_reset_receipt_request(void);
        if (state->handoff) {
            mike_reset_receipt_request();
        } else if (!state->inserted) {
            BUTTONS keys;
            keys.Value = 0;
            if (Controls[0].Present) input.getKeys(0, &keys);
            mike_reset_scanout(state, (g_dev.vi.regs[VI_STATUS_REG] & 3) >= 2 &&
                               g_dev.vi.regs[VI_ORIGIN_REG] && g_dev.vi.regs[VI_WIDTH_REG]);
            if (mike_reset_start(state, keys.START_BUTTON)) {
                mike_insert_reset_disk(&g_dev.dd);
                hard_reset_device(&g_dev);
                DebugMessage(M64MSG_STATUS, "Michael64 Start inserted the dummy reset disk");
            }
        }
    }
    netplay_check_sync(&g_dev.r4300.cp0);
    retro_return();''')
rep(main,'    int save_format = 0; //ConfigGetParamInt(g_CoreConfig, "SaveDiskFormat");','''    int save_format = 0; //ConfigGetParamInt(g_CoreConfig, "SaveDiskFormat");
    if (getenv("MIKE64_DD_RESET")) save_format = -1;''')
# main_run's DD disk is preloaded, but electrically empty until fresh Start.
rep(main,'    /* Load 64DD IPL ROM and Disk */','''    struct mike_reset mike_reset_state = {0};
    const int mike_reset_boot = getenv("MIKE64_DD_RESET") && g_rom_size == 0;
    /* Load 64DD IPL ROM and Disk */''')
rep(main,'    // Attach rom to plugins','''    g_dev.dd.mike_reset = NULL;
    if (mike_reset_boot && dd_rom_size && dd_idisk) {
        g_dev.dd.mike_reset = &mike_reset_state;
        g_dev.dd.mike_pending_disk = g_dev.dd.idisk;
        g_dev.dd.idisk = NULL;
    }

    // Attach rom to plugins''')
rep(main,'    run_device(&g_dev);','    run_device(&g_dev);\n    g_dev.dd.mike_reset = NULL;')
# Frontend side shutdown after receipt, not STOP from the emulation thread.
# Atomic flag is read by the original libretro frontend thread after co_switch.
rep(lib,'char* retro_dd_path_rom = NULL;', '''char* retro_dd_path_rom = NULL;
static unsigned mike_reset_requested;
static bool mike_reset_boot;
static bool mike_reset_sent;
void mike_reset_receipt_request(void)
{
    __atomic_store_n(&mike_reset_requested, 1, __ATOMIC_RELEASE);
}
static void mike_reset_frontend(void)
{
    if (!mike_reset_boot || mike_reset_sent ||
        !__atomic_load_n(&mike_reset_requested, __ATOMIC_ACQUIRE)) return;
    const char* path = getenv("MIKE64_DD_RECEIPT");
    if (!path) return;
    FILE* fp = fopen(path, "wx");
    if (!fp) return;
    int good = fputs("M64B\\n", fp) >= 0;
    good &= fclose(fp) == 0;
    if (!good) { remove(path); return; }
    mike_reset_sent = true;
    environ_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
}
''')
rep(lib,'    if(CoreDoCommand(M64CMD_ROM_OPEN, game_size, (void*)game_data))','''    if (mike_reset_boot ? CoreDoCommand(M64CMD_DISK_OPEN, 0, NULL) :
                         CoreDoCommand(M64CMD_ROM_OPEN, game_size, (void*)game_data))''')
rep(lib,'    // Workaround for broken subsystem on static platforms','''    mike_reset_boot = false;
    mike_reset_sent = false;
    __atomic_store_n(&mike_reset_requested, 0, __ATOMIC_RELEASE);
    const char* disk = getenv("MIKE64_DD_RESET");
    if (disk && game && game->path && strcmp(disk, game->path) == 0) {
        free(retro_dd_path_img);
        retro_dd_path_img = strdup(disk);
        mike_reset_boot = retro_dd_path_img != NULL;
        if (!mike_reset_boot) return false;
    }
    // Workaround for broken subsystem on static platforms''')
# Force the IPL's LLE RSP, same hardware GL renderer and dynarec. Advanced
# settings use isolated options. Avoid persistent side effects from boot.
rep(lib,'    update_variables(true);\n\n    if(current_rdp_type', '''    update_variables(true);
    if (mike_reset_boot) {
        plugin_connect_rdp_api(RDP_PLUGIN_GLIDEN64);
        plugin_connect_rsp_api(RSP_PLUGIN_CXD4);
        EnableThreadedRenderer = 1;
        unsigned poll_type_early = 1;
        environ_cb(RETRO_ENVIRONMENT_POLL_TYPE_OVERRIDE, &poll_type_early);
    }

    if(current_rdp_type''')
rep(lib,'    game_data = malloc(game->size);\n    memcpy(game_data, game->data, game->size);\n    game_size = game->size;', '''    if (mike_reset_boot) {
        game_data = NULL;
        game_size = 0;
    } else {
        game_data = malloc(game->size);
        memcpy(game_data, game->data, game->size);
        game_size = game->size;
    }''')
s=lib.read_text(); assert s.count('CoreDoCommand(M64CMD_ROM_CLOSE, 0, NULL);')==2; lib.write_text(s.replace('CoreDoCommand(M64CMD_ROM_CLOSE, 0, NULL);','CoreDoCommand(mike_reset_boot ? M64CMD_DISK_CLOSE : M64CMD_ROM_CLOSE, 0, NULL);'))
rep(lib,'        video_cb(NULL, retro_screen_width, retro_screen_height, screen_pitch);\n    }\n}\n\nvoid retro_reset','''        video_cb(NULL, retro_screen_width, retro_screen_height, screen_pitch);
    }
    mike_reset_frontend();
}

void retro_reset''')
# Do not advertise a fake general NDD route; only dedicated boot build accepts it.
rep(lib,'info->valid_extensions = "n64|v64|z64|bin|u1";', 'info->valid_extensions = "n64|v64|z64|bin|u1|ndd";')
print('PASS pinned Mupen-Next native 64DD gate source integration')
