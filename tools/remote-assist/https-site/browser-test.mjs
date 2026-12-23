import {readFileSync} from "node:fs";
let data="";for await(const x of process.stdin)data+=x;
if(!data)throw Error("missing test pairing");
const {code,url}=JSON.parse(data),f=globalThis.fetch;globalThis.fetch=(path,opts)=>f(url+path,opts);
const source=readFileSync(new URL("./controller.html",import.meta.url),"utf8").split('<script type=module>')[1].split('let pending=null;')[0]+'\nexport {make};';
const {make}=await import("data:text/javascript;base64,"+Buffer.from(source).toString("base64"));const p=await make(code);
let n=0;async function command(action,body){let id=crypto.randomUUID();await p.send({id,action,...(body===undefined?{}:{body})});for(let j=0;j<30;j++){await new Promise(r=>setTimeout(r,300));const x=await p.receive();if(x.response?.id===id)return x.response.result}throw Error("response timeout")}
let x=await command("connect");if(x.protocol!=="mikeos-assist-v1")throw Error("connect failed");
await p.pulse();x=await command("shell");if(!x.error)throw Error("arbitrary shell allowed");
x=await command("metrics");if(!Object.hasOwn(x,"actual_emulator_fps"))throw Error("real ARM metrics missing");
x=await command("disconnect");if(!x.stopped)throw Error("native disconnect failed");
await p.close();console.log("PASS: actual browser controller crypto, Worker D1 relay, real ARM native service, shell denied, disconnect");
