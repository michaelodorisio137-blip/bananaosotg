#!/usr/bin/env python3
import json,os,pathlib,subprocess,threading,urllib.parse,urllib.request
import gi
gi.require_version("Gtk","3.0")
from gi.repository import Gtk,GLib
BASE="https://archive.org"
ROOTS=[pathlib.Path("/media/data/roms"),pathlib.Path("/media/usb/roms")]
def get_json(url):
    with urllib.request.urlopen(urllib.request.Request(url,headers={"User-Agent":"AzeezOS Archive Browser/1.0"}),timeout=30) as r:
        data=r.read(16*1024*1024+1)
    if len(data)>16*1024*1024:raise ValueError("Response too large")
    return json.loads(data)
def search(q):
    args=urllib.parse.urlencode([("q","("+q+") AND -access-restricted-item:true"),("fl[]","identifier"),("fl[]","title"),("rows",50),("page",1),("output","json")])
    return [(str(d.get("title",d["identifier"])),d["identifier"],"Item") for d in get_json(BASE+"/advancedsearch.php?"+args)["response"]["docs"]]
def files(ident):
    info=get_json(BASE+"/metadata/"+urllib.parse.quote(ident,safe=""))
    if str(info.get("is_dark","")).lower()=="true" or str(info.get("metadata",{}).get("access-restricted-item","")).lower()=="true":raise ValueError("Not publicly downloadable")
    rows=[]
    for f in info.get("files",[]):
        n=f.get("name","");p=pathlib.PurePosixPath(n)
        if not n or str(f.get("private","")).lower()=="true" or p.is_absolute() or ".." in p.parts or "\\" in n or any(ord(c)<32 for c in n):continue
        rows.append((n,str(f.get("size","")),str(f.get("format",""))))
    return rows
def destination(path):
    p=pathlib.Path(path).resolve(strict=True)
    if not p.is_dir() or not os.access(p,os.W_OK) or not any(r.is_dir() and p.is_relative_to(r.resolve()) for r in ROOTS):raise ValueError("Choose a writable folder under /media/data/roms or /media/usb/roms")
    return p
class App(Gtk.Window):
    def __init__(self):
        super().__init__(title="Internet Archive — AzeezOS");self.set_default_size(640,480);self.ident=None;self.proc=None;self.busy=False
        v=Gtk.Box(orientation=Gtk.Orientation.VERTICAL,spacing=5);v.set_border_width(6);self.add(v)
        row=Gtk.Box(spacing=4);v.pack_start(row,False,False,0);self.q=Gtk.Entry();self.q.set_placeholder_text("Search Internet Archive");row.pack_start(self.q,True,True,0)
        for label,cb in [("Search / Back",self.search),("Open",self.open)]:
            b=Gtk.Button(label=label);b.connect("clicked",cb);row.pack_start(b,False,False,0)
        self.q.connect("activate",self.search);self.store=Gtk.ListStore(str,str,str);self.view=Gtk.TreeView(model=self.store)
        for i,n in enumerate(["Title / file","ID / bytes","Format"]):
            c=Gtk.TreeViewColumn(n,Gtk.CellRendererText(),text=i);c.set_resizable(True);c.set_expand(i==0);self.view.append_column(c)
        self.view.connect("row-activated",self.open);scroll=Gtk.ScrolledWindow();scroll.add(self.view);v.pack_start(scroll,True,True,0)
        row=Gtk.Box(spacing=4);v.pack_start(row,False,False,0)
        for label,cb in [("Download selected",self.download),("Cancel download",self.cancel)]:
            b=Gtk.Button(label=label);b.connect("clicked",cb);row.pack_start(b,True,True,0)
        self.status=Gtk.Label(label="Select public media you have permission to download.");self.status.set_line_wrap(True);v.pack_start(self.status,False,False,0);self.connect("delete-event",self.close)
    def msg(self,s):self.status.set_text(s);return False
    def selected(self):
        m,i=self.view.get_selection().get_selected();return None if i is None else tuple(m[i])
    def work(self,fn,ident):
        if self.busy:return
        self.busy=True;self.msg("Loading…")
        def run():
            try:GLib.idle_add(self.show_rows,fn(),ident,None)
            except Exception as e:GLib.idle_add(self.show_rows,[],ident,str(e))
        threading.Thread(target=run,daemon=True).start()
    def show_rows(self,rows,ident,error):
        self.busy=False
        if error:self.msg(error);return False
        self.ident=ident;self.store.clear()
        for r in rows:self.store.append(r)
        self.msg(f"{len(rows)} results. "+("Select a file or torrent." if ident else "Open an item."))
        return False
    def search(self,*_):
        q=self.q.get_text().strip()
        if q:self.work(lambda:search(q),None)
    def open(self,*_):
        s=self.selected()
        if s and self.ident is None:self.work(lambda:files(s[1]),s[1])
    def download(self,*_):
        s=self.selected()
        if self.busy or not s or not self.ident:return
        n=s[0];dlg=Gtk.FileChooserDialog(title="Choose or create ROM destination",parent=self,action=Gtk.FileChooserAction.SELECT_FOLDER)
        dlg.add_buttons("Cancel",Gtk.ResponseType.CANCEL,"Choose",Gtk.ResponseType.OK);dlg.set_create_folders(True)
        for r in ROOTS:
            if r.is_dir():dlg.set_current_folder(str(r));break
        response=dlg.run();path=dlg.get_filename();dlg.destroy()
        if response!=Gtk.ResponseType.OK:return
        try:p=destination(path)
        except Exception as e:self.msg(str(e));return
        confirm=Gtk.MessageDialog(transient_for=self,modal=True,message_type=Gtk.MessageType.QUESTION,buttons=Gtk.ButtonsType.OK_CANCEL,text="Download selected file?")
        confirm.format_secondary_text(n+"\nTo: "+str(p));response=confirm.run();confirm.destroy()
        if response!=Gtk.ResponseType.OK:return
        url=BASE+"/download/"+urllib.parse.quote(self.ident,safe="")+"/"+urllib.parse.quote(n,safe="/")
        self.busy=True
        def run():
            try:
                args=["aria2c","--dir="+str(p),"--continue=true","--allow-overwrite=false","--auto-file-renaming=false","--seed-time=0","--enable-dht=false","--enable-dht6=false","--bt-enable-lpd=false","--check-certificate=true","--summary-interval=1","--follow-torrent="+("true" if n.lower().endswith(".torrent") else "false"),url]
                self.proc=subprocess.Popen(args,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
                for line in self.proc.stdout:
                    if line.strip():GLib.idle_add(self.msg,line.strip()[-180:])
                code=self.proc.wait();GLib.idle_add(self.done,code,None)
            except Exception as e:GLib.idle_add(self.done,1,str(e))
        threading.Thread(target=run,daemon=True).start()
    def done(self,code,error):
        self.proc=None;self.busy=False;self.msg(error or ("Download complete." if code==0 else f"Stopped or failed ({code}); partial data retained."));return False
    def cancel(self,*_):
        if self.proc:self.proc.terminate()
    def close(self,*_):self.cancel();Gtk.main_quit();return False
if __name__=="__main__":
    a=App();a.show_all();Gtk.main()
