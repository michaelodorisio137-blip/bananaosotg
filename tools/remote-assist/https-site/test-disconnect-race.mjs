import {readFileSync} from "node:fs";
import assert from "node:assert/strict";
const nodes=new Map();
const node=()=>({value:"",textContent:"",hidden:false,disabled:false,append(){},removeAttribute(){},onclick:null});
globalThis.document={getElementById(id){if(!nodes.has(id))nodes.set(id,node());return nodes.get(id)},createElement(){return node()}};
globalThis.window={addEventListener(){}};
const source=readFileSync(new URL("./controller.html",import.meta.url),"utf8").split('<script type=module>')[1].split("</script>")[0]+
 '\nexport {refresh,poll};export function setup(s){session=s;lastSeen=Date.now();stopping=false;busy=false;}';
const ui=await import("data:text/javascript;base64,"+Buffer.from(source).toString("base64"));
let queue=[],sent=[],closed=false;
const mock={send:async(v)=>{sent.push(v.action);if(v.action==="disconnect")queue.push({response:{id:v.id,result:{stopped:true}}})},receive:async()=>queue.shift()||{},close:async()=>{closed=true}};
ui.setup(mock);
const refresh=ui.refresh();await new Promise(r=>setTimeout(r,50));
const timer=setInterval(()=>ui.poll(),40);
await nodes.get("stop").onclick();clearInterval(timer);await refresh;
assert.deepEqual(sent,["view","disconnect"]);
assert(closed);assert.equal(nodes.get("status").textContent,"Disconnected");
assert(nodes.get("active").hidden);
let closed2=false;ui.setup({send:async(v)=>{if(v.action==="disconnect")throw Error("network lost")},receive:async()=>({}),close:async()=>{closed2=true}});
await nodes.get("stop").onclick();
assert(closed2);assert.equal(nodes.get("status").textContent,"Disconnected");
console.log("PASS: pending view cannot prevent native disconnect + relay revoke; stale refresh status suppressed; relay revoked even if native disconnect failed")
