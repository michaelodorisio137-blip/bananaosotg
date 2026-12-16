#!/usr/bin/env python3
from pathlib import Path
import sys
kind,root=sys.argv[1:];root=Path(root)
if kind=='core':
    p=root/'src/core/cheats.c';s=p.read_text()
    a=s.index('\t\t\tchar* cur = parsed;',s.index('bool mCheatParseLibretroFile'))
    b=s.index('\n\n\t\t\tfor (++i;',a)
    s=s[:a]+r'''			char* pending = NULL;
			for (char* cur = parsed; cur;) {
				char* next = strchr(cur, '+');
				if (next) *next++ = '\0';
				while (isspace((unsigned char)*cur)) ++cur;
				rtrim(cur);
				size_t n = strlen(cur);
				bool hex = n && strspn(cur, "0123456789ABCDEFabcdef") == n;
				if (pending && hex && (n == 4 || n == 8)) {
					char line[18];
					snprintf(line, sizeof(line), "%s %s", pending, cur);
					mCheatAddLine(set, line, 0);
					pending = NULL;
				} else {
					if (pending) mCheatAddLine(set, pending, 0);
					pending = hex && n == 8 && next ? cur : NULL;
					if (!pending && n) mCheatAddLine(set, cur, 0);
				}
				cur = next;
			}
			if (pending) mCheatAddLine(set, pending, 0);'''+s[b:]
    p.write_text(s);sys.exit(0)
assert kind=='frontend'
p=root/'tools/run-t2mgba';s=p.read_text()
a=s.index('# Seed lists are opened')
b=s.index("printf 'ROM SHA256",a)
s=s[:a]+r'''# Seed files are read-only. Existing valid per-game profiles still win.
unset T2MGBA_CHEAT_SEED T2MGBA_CHEAT_NAME_SEED
if [ -z "$pinned_cheats" ] && [ -z "$pinned_database" ]; then
    for f in "${original_rom}.cht" "${original_rom%.*}.cht"; do
        if [ -f "$f" ] && [ -r "$f" ]; then T2MGBA_CHEAT_SEED=$f; export T2MGBA_CHEAT_SEED; break; fi
    done
    if valid_name "$archive_name"; then database_name=$archive_name; fi
fi
db=/usr/share/banana/gba-cheats/native
candidate=
if [ -r "$db/$database_name.cht" ]; then
    candidate="$db/$database_name.cht"
else
    for f in "$db/$database_name (Code Breaker).cht" "$db/$database_name (CodeBreaker).cht" "$db/$database_name (Gameshark).cht"; do
        [ -r "$f" ] || continue
        if [ -n "$candidate" ]; then candidate=; break; fi
        candidate=$f
    done
fi
if [ -n "$candidate" ]; then
    if [ -n "$pinned_database" ]; then
        T2MGBA_CHEAT_SEED=$candidate; export T2MGBA_CHEAT_SEED
    else
        T2MGBA_CHEAT_NAME_SEED=$candidate; export T2MGBA_CHEAT_NAME_SEED
    fi
fi
'''+s[b:]
p.write_text(s)
p=root/'tools/t2mgba.c';s=p.read_text()
a=s.index('static void cheat_load(')
b=s.index('static int cheat_save(',a)
s=s[:a]+r'''static int cheat_recovered;
static int cheat_try(const char* path,int seeded){
    struct VFile* vf=VFileOpen(path,O_RDONLY);
    if(!vf)return -1;
    const int parsed=mCheatParseFile(cheat_device,vf);
    vf->close(vf);
    for(size_t i=mCheatSetsSize(&cheat_device->cheats);i>0;i--){
        struct mCheatSet* set=*mCheatSetsGetPointer(&cheat_device->cheats,i-1);
        if(!parsed||seeded||!StringListSize(&set->lines)){
            set->enabled=false;mCheatRefresh(cheat_device,set);
        }
        if(!parsed||!StringListSize(&set->lines)){
            mCheatRemoveSet(cheat_device,set);mCheatSetDeinit(set);
        }
    }
    return mCheatSetsSize(&cheat_device->cheats)!=0;
}
static void cheat_load(struct mCore* c,const char* save){
    cheat_device=c->cheatDevice(c);if(!cheat_device)return;
    char path[4096],recovered[4096];
    cheat_recovered=0;
    if(!cheat_path(path,sizeof path,save))return;
    const int personal=cheat_try(path,0);
    if(personal>0)return;
    if(personal==0||access(path,F_OK)==0){
        cheat_recovered=1;
        if(file_path(recovered,sizeof recovered,path,".recovered.cht")&&cheat_try(recovered,0)>0)return;
    }
    const char* seed=getenv("T2MGBA_CHEAT_SEED");
    if(seed&&*seed&&cheat_try(seed,1)>0)return;
    uint32_t crc=0;
    c->checksum(c,&crc,mCHECKSUM_CRC32);
    snprintf(path,sizeof path,"/usr/share/azeez-gba-cheats/%08X.cht",(unsigned)crc);
    if(cheat_try(path,1)>0)return;
    seed=getenv("T2MGBA_CHEAT_NAME_SEED");
    if(seed&&*seed&&cheat_try(seed,1)>0)return;
    status("NO SUPPORTED CHEAT CODES");
}
'''+s[b:]
a='    char path[4096],tmp[4096];\n    if(!cheat_path(path,sizeof path,save)||!file_path(tmp,sizeof tmp,path,".XXXXXX"))return 0;'
b='    char path[4096],base[4096],tmp[4096];\n    if(!cheat_path(base,sizeof base,save)||!file_path(path,sizeof path,base,cheat_recovered?".recovered.cht":"")||!file_path(tmp,sizeof tmp,path,".XXXXXX"))return 0;'
assert s.count(a)==1
s=s.replace(a,b)
a='static int layers_selftest(void){'
assert s.count(a)==1
s=s.replace(a,r'''static bool cheat_fixture(struct mCore* c,const char* fixture,bool recover){
    char seed[]="/tmp/t2mgba-cheat-test.XXXXXX",saved[128],side[160];
    int fd=mkstemp(seed); if(fd<0)return false;
    if(write(fd,fixture,strlen(fixture))!=(ssize_t)strlen(fixture)){close(fd);unlink(seed);return false;}close(fd);
    snprintf(saved,sizeof saved,"%s.saved.cht",seed);
    snprintf(side,sizeof side,"%s.recovered.cht",saved);
    if(recover){
        FILE* f=fopen(saved,"w");if(!f){unlink(seed);return false;}
        fputs("# Broken\ninvalid\n",f);fclose(f);
    }
    setenv("T2MGBA_CHEAT_SEED",seed,1);setenv("T2MGBA_CHEAT_FILE",saved,1);
    cheat_load(c,saved);
    bool ok=cheat_count()==1;
    if(ok){
        struct mCheatSet* set=*mCheatSetsGetPointer(&cheat_device->cheats,0);
        c->busWrite16(c,0x03000000,0);c->runFrame(c);
        ok=!set->enabled&&c->busRead16(c,0x03000000)==0;
        set->enabled=1;mCheatRefresh(cheat_device,set);
        ok=ok&&cheat_save(saved);
        c->busWrite16(c,0x03000000,0);c->runFrame(c);
        ok=ok&&c->busRead16(c,0x03000000)==0x2a;
        set->enabled=0;mCheatRefresh(cheat_device,set);
        c->busWrite16(c,0x03000000,0);c->runFrame(c);
        ok=ok&&c->busRead16(c,0x03000000)==0;
    }
    if(recover){
        char line[64]={0};FILE* f=fopen(saved,"r");
        if(f){fgets(line,sizeof line,f);fclose(f);}
        ok=ok&&!strcmp(line,"# Broken\n")&&access(side,R_OK)==0;
    }
    mCheatDeviceClear(cheat_device);
    unsetenv("T2MGBA_CHEAT_SEED");unsetenv("T2MGBA_CHEAT_FILE");
    unlink(seed);unlink(saved);unlink(side);
    return ok;
}
'''+a)
a='    c->unloadROM(c);mCoreConfigDeinit(&c->config);c->deinit(c);'
assert s.count(a)==1
s=s.replace(a,r'''    const bool native_cheat=cheat_fixture(c,"# Fixture\n83000000 002A\n",false);
    const bool ra_cheat=cheat_fixture(c,"cheats = 1\ncheat0_desc = \"Fixture\"\ncheat0_code = \"83000000+002A\"\ncheat0_enable = false\n",true);
    fprintf(stderr,"real GBA RAM cheat test: native=%s RetroArch+recovery=%s\n",native_cheat?"PASS":"FAIL",ra_cheat?"PASS":"FAIL");
    ok &= native_cheat&&ra_cheat;
'''+a)
p.write_text(s)
