#!/usr/bin/env python3
"""Local GAMEYE CSV -> Museum Mode exhibits. No upload of collection records."""
import argparse,csv,hashlib,html,json,re,time,urllib.parse,urllib.request,xml.etree.ElementTree as ET
from pathlib import Path
from collections import Counter
def clean(v):
    return " ".join(str(v or "").split()) if str(v or "") not in ("Missing Field","?") else ""
def safe(v):
    return re.sub(r"[^A-Za-z0-9._-]+","-",v).strip("-")[:70] or "item"
def request(url,limit):
    req=urllib.request.Request(url,headers={"User-Agent":"AzeezOS-Museum/1.0 (local personal collection importer)"})
    with urllib.request.urlopen(req,timeout=15) as r:
        out=r.read(limit+1)
    if len(out)>limit: raise ValueError("response too large")
    return out
def commons(title,platform):
    # Only download openly licensed references; conservative candidate matching.
    # Search title/platform only, never notes, prices or ownership data.
    q=title+" "+platform
    params=dict(action="query",generator="search",gsrsearch=q,gsrnamespace=6,gsrlimit=8,prop="imageinfo",iiprop="url|mime|extmetadata",iiurlwidth=1000,format="json")
    url="https://commons.wikimedia.org/w/api.php?"+urllib.parse.urlencode(params)
    pages=json.loads(request(url,2000000)).get("query",{}).get("pages",{})
    tokens=lambda s:set(re.findall(r"[a-z0-9]+",s.lower()))
    want=tokens(title)-{"the","a","an","for","with","and"}
    if not want:return None
    hits=[]
    for p in pages.values():
        inf=(p.get("imageinfo") or [{}])[0]; md=inf.get("extmetadata",{})
        license=md.get("LicenseShortName",{}).get("value","")
        if license not in {"CC0","Public domain","CC BY 2.0","CC BY 2.5","CC BY 3.0","CC BY 4.0","CC BY-SA 2.0","CC BY-SA 2.5","CC BY-SA 3.0","CC BY-SA 4.0"}:continue
        name=p.get("title","").rsplit(".",1)[0]
        if not want<=tokens(name):continue
        photo=inf.get("thumburl","")
        if urllib.parse.urlparse(photo).hostname!="upload.wikimedia.org":continue
        if inf.get("mime") not in ("image/jpeg","image/png"):continue
        artist=html.unescape(re.sub("<[^>]+>","",md.get("Artist",{}).get("value","")))
        if not artist and license not in ("CC0","Public domain"):continue
        hits.append((photo,license,clean(artist),inf.get("descriptionurl",""),p.get("title","")))
    # Unambiguous result only. Other records can receive manually approved photos.
    if len(hits)!=1:return None
    return hits[0]
def main():
    p=argparse.ArgumentParser()
    p.add_argument("csv",type=Path);p.add_argument("museum",type=Path)
    p.add_argument("--commons",action="store_true",help="query Commons for unambiguous free reference photos")
    p.add_argument("--limit",type=int,default=0,help="maximum online requests; zero means all")
    a=p.parse_args();root=a.museum;root.mkdir(parents=True,exist_ok=True)
    with a.csv.open(encoding="utf-8-sig",newline="") as f:rows=list(csv.DictReader(f))
    xml=ET.Element("gameList");seen=Counter();attempts=0;photos=0
    for row in rows:
        if row.get("UserRecordType","Owned")!="Owned":continue
        title=clean(row.get("Title"));platform=clean(row.get("Platform"));cat=clean(row.get("Category"))
        if not title:continue
        key="\0".join(clean(row.get(k)) for k in ("Platform","Title","Country","ReleaseType","Ownership","Category"))
        seen[key]+=1
        uid=hashlib.sha256((key+"\0"+str(seen[key])).encode()).hexdigest()[:20]
        stem=safe(title)+"-"+uid;manifest=root/(stem+".museum")
        folder=root/"photos"/uid;folder.mkdir(parents=True,exist_ok=True)
        attr=folder/"reference.json"
        if a.commons and not attr.exists() and cat.lower()!="games" and (not a.limit or attempts<a.limit):
            attempts+=1
            try:
                hit=commons(title,platform)
                if hit:
                    url,lic,artist,source,name=hit
                    data=request(url,8*1024*1024)
                    ext=".jpg" if data.startswith(b"\xff\xd8\xff") else ".png" if data.startswith(b"\x89PNG\r\n\x1a\n") else ""
                    if ext:
                        (folder/("reference"+ext)).write_bytes(data)
                        attr.write_text(json.dumps(dict(license=lic,artist=artist,source=source,title=name),ensure_ascii=False),encoding="utf-8")
                        photos+=1
            except Exception as e: print("Reference unavailable:",title,type(e).__name__)
            time.sleep(0.4)
        imgs=sorted(x for x in folder.iterdir() if x.is_file() and x.suffix.lower() in (".png",".jpg",".jpeg"))
        manifest.write_text("\n"+"\n".join(x.relative_to(root).as_posix() for x in imgs)+"\n",encoding="utf-8")
        def pair(k,l):return l+": "+(clean(row.get(k)) or "Unknown")
        info=[title,platform+" | "+cat,pair("Country","Region"),pair("ReleaseType","Edition"),pair("Publisher","Publisher"),pair("Ownership","Ownership"),pair("ItemCondition","Condition"),pair("YourPrice","Recorded value (USD)")]
        if attr.exists():
            meta=json.loads(attr.read_text(encoding="utf-8"))
            info+=["Reference: "+clean(meta.get("artist"))+" | "+clean(meta.get("license")), "Source: "+clean(meta.get("source"))]
        else:info+=["Photos: local gallery; no reference downloaded"]
        manifest.with_suffix(".museum.txt").write_text("\n".join(info)+"\n",encoding="utf-8")
        g=ET.SubElement(xml,"game")
        for k,v in {"path":"./"+manifest.name,"name":title,"genre":" / ".join(filter(None,[cat,platform,clean(row.get("Genre"))])),"developer":clean(row.get("Developer")),"publisher":clean(row.get("Publisher")),"region":clean(row.get("Country")),"desc":" | ".join(info)}.items():ET.SubElement(g,k).text=v
    ET.ElementTree(xml).write(root/"gamelist.xml",encoding="utf-8",xml_declaration=True)
    print("Museum manifests:",len(xml),"new reference photos:",photos,"requests:",attempts)
if __name__=="__main__": main()
