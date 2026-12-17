#!/usr/bin/env python3
"""Apply display names only. Never touch system IDs, core IDs, paths or saved settings."""
import sys
from pathlib import Path
src=Path(sys.argv[1])/'ui/src'
p=src/'layout.cpp'
s=p.read_text()
a='''			const int fId = sysFieldIndex(f);'''
assert s.count(a)==1
s=s.replace(a,'''			if (f == "emulatorBrand") {
				static const std::pair<const char*,const char*> names[] = {
					{"nds","MichaelDS"},{"gba","MichaelAdvance"},{"gb","MichaelGB"},{"gbc","MichaelGB"},
					{"n64","Michael64"},{"snes","SuperMichael"},{"nes","OriginalMichael"},
					{"megadrive","MichaelDrive"},{"genesis","MichaelDrive"},{"psx","MichaelStation"},{"ps1","MichaelStation"},
					{"ngpc","MichaelGeoPocketColor"},{"ngp","MichaelGeoPocketColor"},
					{"saturn","SegaMichael"},{"dreamcast","MichaelCast"},{"dc","MichaelCast"}
                    ,{"mastersystem","MasterMichael"},{"sms","MasterMichael"},{"gamegear","Michaelgear"},{"gg","Michaelgear"},{"virtualboy","VirtualMichael"},{"vb","VirtualMichael"}
				};
				for (const auto& item : names)
					if (si.id == item.first) { out = EV(item.second); return true; }
				out = EV(""); return true;
			}
'''+a)
p.write_text(s)
p=src/'settings.cpp'
s=p.read_text()
a='fit("BananaOS " +'
# Earlier branding forks use the same About layout with "AzeezOS ".
if a not in s:a='fit("AzeezOS " +'
assert s.count(a)==1
s=s.replace(a,'fit("MikeOS " +')
s=s.replace('melonDS (Azeez Enhanced)','MichaelDS').replace('melonDS hotkeys','MichaelDS hotkeys')
s=s.replace('"melonDS"', '"MichaelDS"').replace('Reset melonDS','Reset MichaelDS')
s=s.replace('Settings > Nintendo DS > melonDS','Settings > Nintendo DS > MichaelDS')
s=s.replace("Stick for enabled CPAD patches in melonDS.", "Stick for enabled CPAD patches in MichaelDS.")
s=s.replace("In melonDS:", "In MichaelDS:").replace("In melonDS,", "In MichaelDS,")
s=s.replace('T2mGBA (standalone)','MichaelAdvance (standalone)').replace('T2mGBA resolution','MichaelAdvance resolution').replace('T2mGBA CRIS','MichaelAdvance CRIS')
s=s.replace('"Graphics and resolution for standalone N64 games."', '"Graphics and resolution for Michael64."')
s=s.replace('{"banananes", "BananaNES"}','{"banananes", "OriginalMichael"}').replace('{ "banananes", "BananaNES" }','{ "banananes", "OriginalMichael" }')
s=s.replace('{"bananasnes", "BananaSNES"}','{"bananasnes", "SuperMichael"}').replace('{ "bananasnes", "BananaSNES" }','{ "bananasnes", "SuperMichael" }')
s=s.replace('AZEEZOS  |  ChatGPT','MIKEOS  |  ChatGPT').replace('CHATGPT  /  AZEEZOS','CHATGPT  /  MIKEOS')
s=s.replace('AzeezOS 3 internal eMMC', 'MikeOS internal eMMC')
assert 'fit("MikeOS " +' in s and 'OriginalMichael' in s and 'SuperMichael' in s
p.write_text(s)
