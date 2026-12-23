const CUTOFF=Date.UTC(2027,1,1),MAX=400000,MAXROOMS=2;
const HEX=(s,n)=>typeof s==="string"&&s.length===n&&/^[0-9a-f]+$/.test(s);
const chFor={device:["response","metrics"],controller:["command","pulse"]};
const readFor={device:["command","pulse"],controller:["response","metrics"]};
const te=new TextEncoder();
const sha=async s=>Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256",te.encode(s))),x=>x.toString(16).padStart(2,"0")).join("");
const json=(code,data)=>new Response(JSON.stringify(data),{status:code,headers:{"Content-Type":"application/json","Cache-Control":"no-store","Referrer-Policy":"no-referrer","X-Content-Type-Options":"nosniff"}});
const fail=(status,error)=>({status,body:{error}});
const ok=(body)=>({status:200,body});
const alive=(r,n)=>r&&n-r.last_device<=20&&((r.last_controller===0&&n-r.created<=180)||(r.last_controller>0&&n-r.last_controller<=20))&&n-r.created<=12*3600;
async function operate(db,action,b,token,nowMs=Date.now()){
 if(nowMs>=CUTOFF)return fail(410,"Free hosting window ended");
 const n=Math.floor(nowMs/1000),role=b?.role,room=b?.room;
 if(!HEX(room,32)||!(role==="device"||role==="controller")||!HEX(token,64))return fail(401,"Unauthorized");
 const h=await sha(token);
 // Opportunistic bounded deletion of expired opaque slots and associated sessions. No routine logs.
 const expired="SELECT room FROM sessions WHERE last_device<? OR (last_controller=0 AND created<?) OR (last_controller>0 AND last_controller<?) OR created<? ORDER BY room LIMIT 2";
 const limits=[n-20,n-180,n-20,n-43200];
 await db.batch([db.prepare("DELETE FROM slots WHERE room IN ("+expired+")").bind(...limits),db.prepare("DELETE FROM sessions WHERE room IN ("+expired+")").bind(...limits)]);
 if(action==="register"){
  if(role!=="device"||!HEX(b.device_hash,64)||!HEX(b.controller_hash,64)||h!==b.device_hash||b.device_hash===b.controller_hash)return fail(401,"Unauthorized");
  // Global registration budget: no per-IP personal data retained. Max 4 attempts per minute
  // for this single-owner relay, and only two concurrent live rooms.
  const minute=Math.floor(n/60);
  const quota=await db.prepare("INSERT INTO registration_budget(id,minute,count) VALUES(1,?,1) ON CONFLICT(id) DO UPDATE SET minute=excluded.minute,count=CASE WHEN registration_budget.minute=excluded.minute THEN registration_budget.count+1 ELSE 1 END WHERE registration_budget.minute!=excluded.minute OR registration_budget.count<4").bind(minute).run();
  if(quota.meta.changes!==1)return fail(429,"Registration rate limit");
  const r=await db.prepare("INSERT OR IGNORE INTO sessions(room,device_hash,controller_hash,created,last_device,last_controller) SELECT ?,?,?,?,?,0 WHERE (SELECT COUNT(*) FROM sessions)<"+MAXROOMS).bind(room,b.device_hash,b.controller_hash,n,n).run();
  return r.meta.changes===1?ok({registered:true}):fail(409,"Relay capacity or session exists");
 }
 const r=await db.prepare("SELECT * FROM sessions WHERE room=?").bind(room).first();
 if(!alive(r,n)||h!==r[role+"_hash"])return fail(401,"Session expired or unauthorized");
 if(action==="disconnect"){
  await db.batch([db.prepare("DELETE FROM slots WHERE room=?").bind(room),db.prepare("DELETE FROM sessions WHERE room=?").bind(room)]);
  return ok({closed:true})
 }
 if(action!=="send"&&action!=="receive")return fail(404,"Unsupported request");
 // Limit heartbeat writes to once per 3 seconds; separate peer liveness.
 const field=role==="device"?"last_device":"last_controller";
 if(n-r[field]>=3||r[field]===0)await db.prepare("UPDATE sessions SET "+field+"=? WHERE room=? AND "+field+"<?").bind(n,room,n-2).run();
 if(action==="receive"){
  const slots=await db.prepare("SELECT channel,seq,cipher FROM slots WHERE room=? AND channel IN (?,?)").bind(room,...(readFor[role].length===1?[readFor[role][0],"none"]:readFor[role])).all();
  return ok({slots:slots.results||[],paired:r.last_controller>0||role==="controller"})
 }
 const channel=b.channel,seq=b.seq,cipher=b.cipher;
 if(!chFor[role].includes(channel)||!Number.isSafeInteger(seq)||seq<1||seq>2**48||typeof cipher!=="string"||cipher.length<24||cipher.length>MAX||!/^([A-Za-z0-9+/]*={0,2})$/.test(cipher))return fail(400,"Invalid encrypted envelope");
 // One overwrite-only ciphertext per channel. Prevent concurrent replay and limit writes.
 const prior=await db.prepare("SELECT seq,changed FROM slots WHERE room=? AND channel=?").bind(room,channel).first();
 if(prior&&(seq<=prior.seq||nowMs-prior.changed<(channel==="metrics"?850:channel==="pulse"?2500:300)))return fail(409,"Replay or rate limit");
 const upd=await db.prepare("INSERT INTO slots(room,channel,seq,cipher,changed) SELECT ?,?,?,?,? WHERE EXISTS(SELECT 1 FROM sessions WHERE room=?) ON CONFLICT(room,channel) DO UPDATE SET seq=excluded.seq,cipher=excluded.cipher,changed=excluded.changed WHERE excluded.seq>slots.seq AND excluded.changed-slots.changed>=?").bind(room,channel,seq,cipher,nowMs,room,channel==="metrics"?850:channel==="pulse"?2500:300).run();
 return upd.meta.changes===1?ok({accepted:true}):fail(409,"Replay or rate limit")
}
async function bounded(req){
 const len=Number(req.headers.get("content-length")||0);if(len>MAX+4096)throw Error("size");
 const reader=req.body?.getReader();if(!reader)return {};
 let chunks=[],n=0;while(true){const x=await reader.read();if(x.done)break;n+=x.value.length;if(n>MAX+4096){await reader.cancel();throw Error("size")}chunks.push(x.value)}
 const b=new Uint8Array(n);let i=0;for(const x of chunks){b.set(x,i);i+=x.length}
 return JSON.parse(new TextDecoder().decode(b))
}
const schema={type:"object",required:["room","auth"],properties:{room:{type:"string",description:"Opaque session id"},auth:{type:"string",description:"Temporary scoped controller token"},channel:{type:"string",enum:["command","pulse"]},seq:{type:"integer"},cipher:{type:"string",description:"Authenticated ciphertext; never plaintext"}}};
const tools=[{name:"relay_receive",description:"Fetch only encrypted response/metrics slots for the authorized temporary session.",inputSchema:schema},{name:"relay_send",description:"Post a single encrypted command envelope to the authorized temporary session.",inputSchema:{...schema,required:["room","auth","channel","seq","cipher"]}},{name:"relay_disconnect",description:"Revoke the temporary relay session (local device still owns native disconnect).",inputSchema:schema}];
async function mcp(req,db){
 try{
  const x=await bounded(req);let result;
  if(x.method==="server/discover")result={supportedVersions:["2026-07-28"],capabilities:{tools:{}}};
  else if(x.method==="tools/list")result={tools};
  else if(x.method==="tools/call"){
   if(!req.headers.get("oai-authenticated-user-id"))return json(401,{error:"Sign in required"});
   const a=x.params?.arguments||{},name=x.params?.name,op={relay_receive:"receive",relay_send:"send",relay_disconnect:"disconnect"}[name];
   const y=op?await operate(db,op,{...a,role:"controller"},a.auth):fail(404,"Unknown tool");
   result={content:[{type:"text",text:JSON.stringify(y.body)}],isError:y.status!==200};
  }else return json(400,{error:"Invalid method"});
  return json(200,{jsonrpc:"2.0",id:x.id??null,result})
 }catch{return json(400,{error:"Invalid request"})}
}
const PAGE="<!doctype html><meta charset=utf-8><meta name=viewport content=\"width=device-width,initial-scale=1\"><title>MikeOS private assistance</title>\n<style>body{margin:0;padding:24px;background:#101822;color:#edf3fa;font:16px system-ui;max-width:880px;margin:auto}h1{font-size:24px}input,button{font:inherit;border:1px solid #73849a;border-radius:8px;padding:10px;margin:4px;background:#192b40;color:#fff}button:disabled{opacity:.4}#screens{display:grid;grid-template-columns:repeat(auto-fit,minmax(270px,1fr));gap:12px}img{width:100%;aspect-ratio:4/3;background:#06080b;border:1px solid #41556f;border-radius:8px;object-fit:contain}pre{white-space:pre-wrap;max-height:180px;overflow:auto}legend{padding:6px}.small{color:#b6c6d8;font-size:14px}</style>\n<h1>Private RG DS assistance</h1><p class=small>Enter the one-time code from the handheld. Both screens and controller messages remain end-to-end encrypted. The service expires February 1, 2027 UTC.</p>\n<input id=code type=password autocomplete=off placeholder=\"One-time connection code\" maxlength=30><button id=connect>Connect</button><button id=stop disabled>Disconnect</button><p role=status id=status>Disconnected</p>\n<section id=active hidden><div id=screens><div><b>Top screen</b><img id=top alt=\"Top screen: request image\"></div><div><b>Bottom screen</b><img id=bottom alt=\"Bottom screen: request image\"></div></div><button id=view>Refresh both screens</button><button id=live>Live view (slower)</button><fieldset><legend>Controller</legend><div id=pad></div><input id=text type=password autocomplete=off placeholder=\"Type into active entry\" maxlength=128><button id=type>Type</button><button id=release>Release all</button></fieldset><h2>Latest numeric metrics</h2><pre id=metrics>Waiting...</pre></section>\n<script type=module>\nconst $=id=>document.getElementById(id),te=new TextEncoder(),td=new TextDecoder();\nconst hex=b=>Array.from(new Uint8Array(b),x=>x.toString(16).padStart(2,\"0\")).join(\"\");\nconst b64=b=>{let a=new Uint8Array(b),s=\"\";for(let i=0;i<a.length;i+=8192)s+=String.fromCharCode(...a.subarray(i,i+8192));return btoa(s)};\nconst un64=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0));\nconst nonce=n=>{let a=new Uint8Array(12);new DataView(a.buffer).setBigUint64(4,BigInt(n),false);return a};\nlet session=null,timer=null,pulseTimer=null,live=null,busy=false,lastSeen=0;\nasync function derive(k,label,n=256){return crypto.subtle.deriveBits({name:\"HKDF\",hash:\"SHA-256\",salt:te.encode(\"mikeos-assist-https-v1\"),info:te.encode(label)},k,n)}\nasync function make(code){\n let secret=un64(code.replace(/-/g,\"+\").replace(/_/g,\"/\")+\"==\");if(secret.length!==16)throw Error(\"Invalid code\");\n const k=await crypto.subtle.importKey(\"raw\",secret,\"HKDF\",false,[\"deriveBits\"]);secret.fill(0);\n const room=hex(await derive(k,\"room\",128)),auth=hex(await derive(k,\"controller-auth\"));\n const keys={},seq={},seen={};for(const c of [\"command\",\"pulse\",\"response\",\"metrics\"]){keys[c]=await crypto.subtle.importKey(\"raw\",await derive(k,c+\"-enc\"),\"AES-GCM\",false,(c===\"command\"||c===\"pulse\")?[\"encrypt\"]:[\"decrypt\"]);seq[c]=0;seen[c]=0}\n async function call(path,b){let r=await fetch(\"/api/v1/\"+path,{method:\"POST\",headers:{\"Content-Type\":\"application/json\",\"Authorization\":\"Bearer \"+auth},body:JSON.stringify({...b,role:\"controller\",room}),cache:\"no-store\"});if(!r.ok)throw Error(\"Relay session \"+r.status);return r.json()}\n const send=async(c,v)=>{let n=++seq[c],bytes=await crypto.subtle.encrypt({name:\"AES-GCM\",iv:nonce(n),additionalData:te.encode(c+\":\"+room+\":\"+n)},keys[c],te.encode(JSON.stringify(v)));return call(\"send\",{channel:c,seq:n,cipher:b64(bytes)})};\n return {send:v=>send(\"command\",v),pulse:()=>send(\"pulse\",{heartbeat:true}),\n receive:async()=>{let a=await call(\"receive\",{}),out={};for(let x of a.slots){let c=x.channel,n=x.seq;if(!keys[c]||n<=seen[c])continue;let data=await crypto.subtle.decrypt({name:\"AES-GCM\",iv:nonce(n),additionalData:te.encode(c+\":\"+room+\":\"+n)},keys[c],un64(x.cipher));seen[c]=n;out[c]=JSON.parse(td.decode(data))}return out},close:()=>call(\"disconnect\",{})}\n}\nlet pending=null;\nasync function poll(){if(!session||busy)return;busy=true;try{let r=await session.receive();if(r.metrics){$(\"metrics\").textContent=JSON.stringify(r.metrics,null,2);lastSeen=Date.now()}if(r.response&&pending&&r.response.id===pending.id){let p=pending;pending=null;p.resolve(r.response.result)}if(Date.now()-lastSeen>20000)throw Error(\"Device not responding\");}catch(e){reset(\"Disconnected: relay or device unavailable\")}finally{busy=false}}\nfunction reset(msg){session=null;clearInterval(timer);clearInterval(pulseTimer);clearInterval(live);live=null;busy=false;if(pending){pending.reject(Error(msg));pending=null}$(\"code\").value=\"\";$(\"text\").value=\"\";$(\"top\").removeAttribute(\"src\");$(\"bottom\").removeAttribute(\"src\");$(\"metrics\").textContent=\"\";$(\"active\").hidden=true;$(\"connect\").disabled=false;$(\"stop\").disabled=true;$(\"status\").textContent=msg}\nasync function cmd(action,body){if(!session||pending)throw Error(\"Wait for previous command\");const id=crypto.randomUUID();let ret=new Promise((resolve,reject)=>{pending={id,resolve,reject}});try{await session.send({id,action,...(body===undefined?{}:{body})});return await Promise.race([ret,new Promise((_,reject)=>setTimeout(()=>reject(Error(\"Command timeout\")),10000))])}finally{if(pending?.id===id)pending=null}}\n$(\"connect\").onclick=async()=>{try{$(\"connect\").disabled=true;let c=$(\"code\").value.trim();$(\"code\").value=\"\";session=await make(c);c=\"\";lastSeen=Date.now();timer=setInterval(poll,750);pulseTimer=setInterval(()=>session?.pulse().catch(()=>{}),4000);let r=await cmd(\"connect\");if(!r||r.protocol!==\"mikeos-assist-v1\")throw Error(\"Pairing unavailable\");$(\"active\").hidden=false;$(\"stop\").disabled=false;$(\"status\").textContent=\"Connected \u2013 private session\"}catch{reset(\"Connection failed; check code and handheld\")}};\n$(\"stop\").onclick=async()=>{try{if(session){await cmd(\"disconnect\");await session.close()}}catch{}finally{reset(\"Disconnected\")}};\nasync function refresh(){if(!session||pending)return;try{await cmd(\"view\");await new Promise(r=>setTimeout(r,300));for(let name of [\"top\",\"bottom\"]){let r=await cmd(name);if(r?.image)$(name).src=\"data:image/jpeg;base64,\"+r.image;await new Promise(r=>setTimeout(r,350))}}catch{$(\"status\").textContent=\"Connected \u2013 screen sample unavailable\"}}\n$(\"view\").onclick=refresh;$(\"live\").onclick=()=>{if(live){clearInterval(live);live=null;$(\"live\").textContent=\"Live view (slower)\"}else{refresh();live=setInterval(refresh,3500);$(\"live\").textContent=\"Stop live view\"}};\nfor(let k of [\"PAD_UP\",\"PAD_LEFT\",\"PAD_DOWN\",\"PAD_RIGHT\",\"PAD_A\",\"PAD_B\",\"PAD_X\",\"PAD_Y\",\"PAD_L\",\"PAD_R\",\"PAD_SELECT\",\"PAD_START\"]){let b=document.createElement(\"button\");b.textContent=k.slice(4);b.onclick=async()=>{try{await cmd(\"input\",{action:\"key\",key:k,down:true});await new Promise(r=>setTimeout(r,350));await cmd(\"input\",{action:\"key\",key:k,down:false})}catch{try{await cmd(\"input\",{action:\"release\"})}catch{}}};$(\"pad\").append(b)}\n$(\"type\").onclick=async()=>{let t=$(\"text\").value;$(\"text\").value=\"\";try{await cmd(\"input\",{action:\"type\",text:t})}catch{}};\n$(\"release\").onclick=async()=>{try{await cmd(\"input\",{action:\"release\"})}catch{}};\nwindow.addEventListener(\"pagehide\",()=>{if(session)session.close().catch(()=>{})});\n</script>\n";
export {operate};
export default {async fetch(req,env){
 const p=new URL(req.url).pathname;
 if(req.method==="GET"&&p==="/")return new Response(PAGE,{headers:{"Content-Type":"text/html;charset=utf-8","Cache-Control":"no-store","Referrer-Policy":"no-referrer","X-Content-Type-Options":"nosniff","Content-Security-Policy":"default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; img-src data: blob:; base-uri 'none'; frame-ancestors 'none'"}});
 if(req.method!=="POST")return json(405,{error:"Method not allowed"});
 if(p==="/mcp")return mcp(req,env.DB);
 const action={"/api/v1/register":"register","/api/v1/send":"send","/api/v1/receive":"receive","/api/v1/disconnect":"disconnect"}[p];
 if(!action)return json(404,{error:"Not found"});
 try{const b=await bounded(req);const token=(req.headers.get("Authorization")||"").replace(/^Bearer /,"");const r=await operate(env.DB,action,b,token);return json(r.status,r.body)}
 catch{return json(400,{error:"Invalid request"})}
}};
