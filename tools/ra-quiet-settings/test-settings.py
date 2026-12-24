#!/usr/bin/env python3
import importlib.machinery
import importlib.util
from pathlib import Path
import os
import re
import subprocess
import tempfile
import sys
import json

root=Path(__file__).parent/'rootfs'
helper=root/'usr/libexec/banana/ra-quiet-settings'
loader=importlib.machinery.SourceFileLoader('quiet_settings',str(helper))
spec=importlib.util.spec_from_loader(loader.name,loader)
m=importlib.util.module_from_spec(spec);loader.exec_module(m)

def values(p):
    return dict(re.findall(rb'^\s*([A-Za-z0-9_]+)\s*=\s*"([^"]*)"\s*$',p.read_bytes(),re.M))

for path in ('etc/banana/retroarch.cfg','usr/bin/retroarch'):
    assert (root/path).is_file()
default=root/'etc/banana/retroarch.cfg'
assert all(values(default)[k]==v for k,v in m.QUIET.items())
assert values(default)[b'video_threaded']==b'true'
assert values(default)[b'audio_sync']==b'true'
assert b'fps_show' not in m.QUIET and b'video_statistics_show' not in m.QUIET

with tempfile.TemporaryDirectory() as t:
    t=Path(t)
    data=t/'data/retroarch';runtime=t/'run/banana'
    data.mkdir(parents=True);runtime.mkdir(parents=True)
    base=data/'retroarch.cfg'
    extra=(b'\r\n# comments and unrelated settings must survive\r\n'
           b'fps_show = "true"\r\n'
           b'video_threaded = "true"\r\n'
           b'cheevos_enable = "true"\r\n'
           b'cheevos_hardcore_mode_enable = "true"\r\n'
           b'video_driver = "gl"\r\n'
           b'custom_viewport_width = "640"\r\n'
           b'input_player1_a_btn = "2"\r\n'
           b'savefile_directory = "/data/saves"\r\n'
           b'other = "video_font_enable=true"\r\n')
    base.write_bytes(extra + b' video_font_enable = "true"\r\nvideo_font_enable = "true"\r\nmenu_enable_widgets="true"\r\n')
    base.chmod(0o600)
    override=data/'config/Mupen64Plus-Next/Mupen64Plus-Next.cfg'
    override.parent.mkdir(parents=True)
    override.write_bytes(b'video_font_enable = "true"\nfps_show = "true"\ncore_option = "value"\nnotification_show_fast_forward = "true"')
    folder=override.parent/'N64 Folder.cfg';folder.write_bytes(b'menu_enable_widgets = "true"\naudio_latency = "64"\n')
    game=override.parent/'Test Game.cfg';game.write_bytes(b'video_font_enable = "true"\nnotification_show_screenshot_flash = "0"\ncustom_viewport_height = "480"\n')
    fresh=data/'config/unrelated.cfg';fresh.write_bytes(b'video_smooth = "false"\n')
    outside=t/'outside.cfg';outside.write_bytes(b'video_font_enable = "true"\n')
    link=data/'config/symlink.cfg';link.symlink_to(outside)
    append=runtime/'retroarch-settings.cfg';append.write_bytes(b'notification_show_screenshot = "true"\nvideo_vsync = "true"\n')
    account=runtime/'retroarch-account.cfg';account.write_bytes(b'cheevos_username = "example"\n')
    args=['--config',str(base),'--appendconfig',str(append)+'|'+str(account)+'|'+str(outside),'-L','/usr/lib/libretro/mupen64plus_next_libretro.so','Test Game.z64']
    m.run(args,data=data,runtime=runtime)
    assert all(values(base)[k]==v for k,v in m.QUIET.items())
    assert base.read_bytes().startswith(extra)
    assert base.stat().st_mode & 0o777 == 0o600
    assert values(override)=={b'video_font_enable':b'false',b'fps_show':b'true',b'core_option':b'value',b'notification_show_fast_forward':b'false'}
    assert values(folder)=={b'menu_enable_widgets':b'false',b'audio_latency':b'64'}
    assert values(game)=={b'video_font_enable':b'false',b'notification_show_screenshot_flash':b'2',b'custom_viewport_height':b'480'}
    assert values(append)=={b'notification_show_screenshot':b'false',b'video_vsync':b'true'}
    assert fresh.read_bytes()==b'video_smooth = "false"\n'
    assert outside.read_bytes()==b'video_font_enable = "true"\n'
    assert link.is_symlink()
    assert account.read_bytes()==b'cheevos_username = "example"\n'
    paths=[base,override,folder,game,fresh,append,account]
    before=[(p.read_bytes(),p.stat().st_ino,p.stat().st_mtime_ns) for p in paths]
    m.run(args,data=data,runtime=runtime)
    assert before==[(p.read_bytes(),p.stat().st_ino,p.stat().st_mtime_ns) for p in paths]
    assert not list(t.rglob('.mikeos-ra-quiet-*'))

    # Released launcher entry, with only the hard-coded absolute executables
    # redirected to local stubs. Confirm policy runs before every backend route
    # and original quoted core/ROM args remain intact.
    wrapper=(root/'usr/bin/retroarch').read_text()
    mock=t/'mock'; mock.mkdir()
    record=t/'record'
    for name in ('retroarch-reflection-bin','retroarch-vulkan-bin','mikeos-n64-mirror.so'):
        (mock/name).touch(); (mock/name).chmod(0o755)
    local_helper=mock/'ra-quiet-settings'
    local_helper.write_text('#!/bin/sh\nprintf "quiet\\n" >> "'+str(record)+'"\n')
    local_helper.chmod(0o755)
    vulkan=mock/'azeez-vulkan'
    vulkan.write_text('#!/bin/sh\nprintf "%s\\n" "$@" >> "'+str(record)+'"\n')
    vulkan.chmod(0o755)
    for prefix in ('/usr/libexec/banana/ra-quiet-settings','/usr/libexec/banana/retroarch-reflection-bin','/usr/libexec/banana/retroarch-vulkan-bin','/usr/lib/banana/mikeos-n64-mirror.so','/usr/bin/azeez-vulkan'):
        wrapper=wrapper.replace(prefix,str(mock/Path(prefix).name))
    test_wrapper=t/'retroarch';test_wrapper.write_text(wrapper);test_wrapper.chmod(0o755)
    for system,core,want,water in (
       ('nes','fceumm','retroarch-reflection-bin',True),
       ('n64','mupen64plus_next','retroarch-vulkan-bin',True),
       ('gba','mgba','retroarch-vulkan-bin',False),
       ('psx','pcsx_rearmed','retroarch-reflection-bin',True),
    ):
        if record.exists():record.unlink()
        env=dict(os.environ,BANANA_SYSTEM=system,MIKEOS_EXPERIMENTAL_WATER='1' if water else '',BANANA_REFLECTION_FD='11',BANANA_DRM_LEASE_FD='12')
        call=['--config',str(base),'-L',f'/usr/lib/libretro/{core}_libretro.so','/data/roms/Some Game.rom']
        subprocess.run([str(test_wrapper),*call],env=env,check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        actual=record.read_text().splitlines()
        assert actual==['quiet','run',str(mock/want),*call],actual

print('PASS stock policy, supported routes, override precedence, formatting/mode, idempotence, no external config edits, unrelated settings preserved')
