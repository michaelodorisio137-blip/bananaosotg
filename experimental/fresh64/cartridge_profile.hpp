#pragma once
#include <cstdint>
#include <vector>

// Board selection is independent from per-game storage: storage still uses
// the internal title. An unrecognized retail board is Unknown, never None.
enum class SaveHardware {
    Unknown, None, Eeprom4Kbit, Eeprom16Kbit, Sram32KiB, Sram96KiB, Flash128KiB, Sram128KiB
};
struct CartridgeProfile {
    SaveHardware save=SaveHardware::Unknown;
    bool rtc=false;
};
inline CartridgeProfile cartridgeProfile(const std::vector<uint8_t>& rom) {
    if(rom.size()<64)return {};
    if(rom[0x3c]=='E' && rom[0x3d]=='D'){
        static constexpr SaveHardware types[]={SaveHardware::None,SaveHardware::Eeprom4Kbit,
            SaveHardware::Eeprom16Kbit,SaveHardware::Sram32KiB,SaveHardware::Sram96KiB,
            SaveHardware::Flash128KiB,SaveHardware::Sram128KiB};
        const auto type=rom[0x3f]>>4;
        return {type<7?types[type]:SaveHardware::Unknown,(rom[0x3f]&1)!=0};
    }
    // Audited hardware anchors, not a complete per-revision database.
    if(rom[0x3b]=='N' && rom[0x3c]=='S' && rom[0x3d]=='M' && rom[0x3e]=='E' &&
       rom[0x3f]==0 && rom[0x10]==0x63 && rom[0x11]==0x5a && rom[0x12]==0x2b &&
       rom[0x13]==0xff && rom[0x14]==0x8b && rom[0x15]==2 && rom[0x16]==0x23 && rom[0x17]==0x26)
        return {SaveHardware::Eeprom4Kbit,false};
    if(rom[0x3b]=='N' && rom[0x3e]=='E' &&
       ((rom[0x3c]=='G' && rom[0x3d]=='E' && rom[0x3f]==0) ||
        (rom[0x3c]=='S' && rom[0x3d]=='W' && rom[0x3f]<=2)))
        return {SaveHardware::Eeprom4Kbit,false};
    // Audited US rev 0 retail cartridge board save capacities. The values
    // are bits, not bytes: 4 Kbit = 512 bytes, 16 Kbit = 2048 bytes.
    // https://micro-64.com/database/gamesave.shtml
    if(rom[0x3b]=='N' && rom[0x3e]=='E' && rom[0x3f]==0){
        if(rom[0x3c]=='R' && rom[0x3d]=='S')return {SaveHardware::Eeprom4Kbit,false};
        if(rom[0x3c]=='F' && rom[0x3d]=='U')return {SaveHardware::Eeprom16Kbit,false};
    }
    if(rom[0x3b]=='C' && rom[0x3c]=='D' && rom[0x3d]=='Z' && rom[0x3e]=='J')
        return {SaveHardware::Sram96KiB,false};
    if(rom[0x3b]=='N' && rom[0x3c]=='A' && rom[0x3d]=='F' && rom[0x3e]=='J')
        return {SaveHardware::Flash128KiB,true};
    return {};
}
