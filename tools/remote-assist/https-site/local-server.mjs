import https from "node:https";import {readFileSync} from "node:fs";import worker from "./dist/server/index.js";import {database} from "./d1-fixture.mjs";
const {db}=database();
https.createServer({cert:readFileSync(process.argv[3]),key:readFileSync(process.argv[4])},async(req,res)=>{
 try{let chunks=[],n=0;for await(let c of req){n+=c.length;if(n>404096)throw Error("size");chunks.push(c)}let body=Buffer.concat(chunks);let r=await worker.fetch(new Request("https://localhost"+req.url,{method:req.method,headers:req.headers,body:req.method==="GET"?undefined:body}),{DB:db});res.writeHead(r.status,Object.fromEntries(r.headers));res.end(Buffer.from(await r.arrayBuffer()));}catch{res.writeHead(400);res.end()}
}).listen(Number(process.argv[2]),"127.0.0.1");
