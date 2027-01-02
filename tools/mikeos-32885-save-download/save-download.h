// Included inside banana::testpack, after the pinned ZIP/card primitives.
// All sources are read-only firmware entries or expressly permitted owner release assets.
// The catalog is data only, and can grow without changing downloader code.
inline bool saveHex(const std::string&s){return s.size()==64&&s.find_first_not_of("0123456789abcdef")==std::string::npos;}
inline bool saveLeaf(const std::string&s){
 return !s.empty()&&s.size()<=128&&s[0]!='.'&&s[0]!='-'&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==std::string::npos;
}
inline std::string saveSystem(const std::string&s){return s=="gb"||s=="gbc"?"gb":s=="gba"?"gba":"";}
inline bool ownerSaveURL(const std::string&url){
 const std::string p="https://github.com/michaelodorisio137-blip/bananaosotg/releases/download/";
 if(url.rfind(p,0)!=0)return false;
 auto rest=url.substr(p.size());auto slash=rest.find('/');
 return slash!=std::string::npos&&saveLeaf(rest.substr(0,slash))&&saveLeaf(rest.substr(slash+1));
}
struct DownloadedSelection {
 std::string rom,seed,system,filename,url;
 unsigned size=0;
 bool pinnedPack=false;
 bool ready()const{return saveHex(rom)&&saveHex(seed)&&size>0&&size<=2097152&&!system.empty()&&saveSystem(system)==system;}
 std::string leaf()const{return "complete-"+seed+".sav";}
 std::string folder()const{return "banana/viewport-test/downloaded-saves/"+rom;}
};
inline constexpr const char* SaveCatalog="/usr/share/banana/save-catalog.tsv";
inline constexpr const char* SaveBundle="/usr/share/banana/complete-test-saves";
// Catalog TSV: rom_sha, save_sha, bytes, gb|gba, local filename, URL or "-";
// maintained in read-only firmware, deliberately not fetched from arbitrary sites.
inline bool lookupSave(const std::string&hash,const std::string&requested,DownloadedSelection&out,
                       const std::string&catalog=SaveCatalog){
 out={};auto system=saveSystem(requested);if(system.empty()||!saveHex(hash))return false;
 Fd f(open(catalog.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));struct stat st;
 if(f){
  std::vector<uint8_t> data;
  if(fstat(f.n,&st)||!S_ISREG(st.st_mode)||st.st_size>1048576||!readBounded(f.n,data,1048576))return false;
  std::istringstream stream(std::string(data.begin(),data.end()));std::string line;
  size_t seen=0;DownloadedSelection selected;
  while(std::getline(stream,line)){
   if(line.empty()||line[0]=='#')continue;
   std::istringstream fields(line);DownloadedSelection s;std::string count,extra;
   if(!(fields>>s.rom)||s.rom!=hash)continue;
   if(++seen!=1||!(fields>>s.seed>>count>>s.system>>s.filename>>s.url)||(fields>>extra))return false;
   if(!saveHex(s.seed)||count.empty()||count.size()>7||count[0]=='0'||count.find_first_not_of("0123456789")!=std::string::npos)return false;
   s.size=static_cast<unsigned>(std::stoul(count));
   if(s.system!=system||!s.ready()||!saveLeaf(s.filename)||s.filename.size()<5||
       (s.filename.substr(s.filename.size()-4)!=".sav"&&s.filename.substr(s.filename.size()-4)!=".srm")||
       (s.url!="-"&&!ownerSaveURL(s.url)))return false;
   if(s.url=="-")s.url.clear();
   selected=std::move(s);
  }
  if(seen){out=std::move(selected);return true;}
 }else if(errno!=ENOENT)return false;
 // Existing signed-off 28.78 ZIP catalog remains compatible.
 const char* name=findSave(hash);if(!name)return false;
 const std::string n=name;
 const bool gb=n.rfind("sml",0)==0||n.rfind("smbdx",0)==0||n.rfind("wl1-",0)==0||
   n.rfind("wlre-",0)==0||n.rfind("wl2-",0)==0||n.rfind("wl3-",0)==0;
 if((gb?"gb":"gba")!=system)return false;
 for(const auto&m:Members)if(m.install&&std::string(m.path)=="banana/viewport-test/complete-saves/"+n){
  out={hash,m.sha,system,n,"",m.size,true};return out.ready();
 }
 return false;
}
inline bool readSeed(const std::string&folder,const std::string&leaf,const DownloadedSelection&s,
                     const SHA&sha,std::vector<uint8_t>&bytes){
 Fd d(open(folder.c_str(),O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW));char canonical[PATH_MAX];
 if(!d||!realpath(folder.c_str(),canonical)||folder!=canonical)return false;
 Fd f(openat(d.n,leaf.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));struct stat st;
 return f&&fstat(f.n,&st)==0&&S_ISREG(st.st_mode)&&st.st_size==s.size&&
   readBounded(f.n,bytes,s.size)&&bytes.size()==s.size&&sha.hash(bytes)==s.seed;
}
inline bool seedRoot(const std::string&root,int fd,dev_t dev,struct stat&id,bool physical,const std::string&mount){
 char real[PATH_MAX];return fd>=0&&fstat(fd,&id)==0&&dev&&onMount(fd,dev,physical)&&
  realpath(root.c_str(),real)&&root==real&&sameRoot(root,id)&&
  (!physical||(!mount.empty()&&mountToken(root)==mount&&mountTokenForFd(fd)==mount));
}
inline std::string downloadGameSave(const DownloadedSelection&s,const std::string&root,dev_t dev,Transfer&t,
                  bool physical,const std::string&mount,const std::string&bundle=SaveBundle){
 SHA sha;if(!sha.fn||!s.ready())return "No compatible save available.";
 Fd base(open(root.c_str(),O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW));struct stat id;
 if(!seedRoot(root,base.n,dev,id,physical,mount))return "Active data card changed or is unavailable.";
 auto present=[&](){return sameRoot(root,id)&&(!physical||mountToken(root)==mount);};
 if(t.stop->load())return "Cancelled; no save installed.";
 struct statvfs space;if(fstatvfs(base.n,&space)||(space.f_flag&ST_RDONLY))return "Active data card is read-only.";
 Fd banana=openDirs(base.n,"banana",dev);if(!banana)return "Unsafe data folder.";
 Fd lock(openat(banana.n,".test-data-pack.lock",O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600));struct stat ls;
 if(!lock||fstat(lock.n,&ls)||!S_ISREG(ls.st_mode)||ls.st_dev!=dev||flock(lock.n,LOCK_EX|LOCK_NB))return "Save download busy or storage unsafe.";
 Fd dir=openDirs(base.n,s.folder(),dev);if(!dir||!present())return "Unsafe save folder or card removed.";
 bool missing=false;
 auto current=existingHash(dir.n,s.leaf(),sha,missing);
 if(current==s.seed){std::vector<uint8_t> existing;if(readSeed(root+"/"+s.folder(),s.leaf(),s,sha,existing))return "Verified: save already downloaded. A plays an isolated copy."; return "Existing isolated save failed validation; nothing overwritten.";}
 if(!missing)return "Different file already exists in the isolated save folder; nothing overwritten.";
 if(uint64_t(space.f_bavail)*uint64_t(space.f_frsize)<s.size+65536u)return "Not enough free space for the save.";
 std::vector<uint8_t> bytes;
 if(!readSeed(bundle,s.filename,s,sha,bytes)){
  t.bytes.clear();
  std::string err;
  if(s.pinnedPack){
   err=download(PublicPackURL,t);
   if(!err.empty())return err;
   std::vector<Verified> files;err=verifyPack(t.bytes,sha,files);
   if(!err.empty())return err;
   bool found=false;
   for(auto &v:files)if(std::string(v.m->path)=="banana/viewport-test/complete-saves/"+s.filename){
    bytes=std::move(v.data);found=true;break;
   }
   if(!found)return "Save absent from verified data pack.";
  }else{
   if(!ownerSaveURL(s.url))return "No verified source for this save is available.";
   t.limit=s.size;err=download(s.url,t);
   if(!err.empty())return err;
   bytes=std::move(t.bytes);
  }
 }
 if(bytes.size()!=s.size||sha.hash(bytes)!=s.seed)return "Save length or SHA-256 mismatch; nothing installed.";
 if(t.stop->load())return "Cancelled; no save installed.";
 if(!present()||!onMount(dir.n,dev,false))return "Card removed; retry download.";
 // Staging is exclusive and rename is non-replacing; never write normal battery files.
 const auto temp=".save-"+std::to_string(getpid())+".partial";
 Fd staged(openat(dir.n,temp.c_str(),O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600));
 if(!staged)return "Unable to stage download; retry.";
 if(!writeAll(staged.n,bytes)||fsync(staged.n)||t.stop->load()||!present()){
  unlinkat(dir.n,temp.c_str(),0);return "Save download interrupted; nothing installed.";
 }
 if(!moveNoReplace(dir.n,temp.c_str(),s.leaf().c_str())){
  unlinkat(dir.n,temp.c_str(),0);return "Destination changed; no different save overwritten.";
 }
 if(existingHash(dir.n,s.leaf(),sha,missing)!=s.seed||syncfs(base.n)||!present())return "Card could not verify the save; retry.";
 t.progress->store(s.size);
 return "Verified: save downloaded. A plays an isolated copy.";
}
