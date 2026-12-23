import {DatabaseSync} from "node:sqlite";
import {readFileSync} from "node:fs";
export function database(){
 const sql=new DatabaseSync(":memory:");
 sql.exec("PRAGMA foreign_keys=ON");
 sql.exec(readFileSync(new URL("./drizzle/0000_relay.sql",import.meta.url),"utf8"));
 const db={
  prepare:(s)=>({bind:(...params)=>{
    const st=sql.prepare(s);
    return {
      run:async()=>({meta:st.run(...params)}),
      first:async()=>st.get(...params),
      all:async()=>({results:st.all(...params)})
    }
  }}),
  batch:async(a)=>{
    sql.exec("BEGIN");
    try{let r=[];for(const s of a)r.push(await s.run());sql.exec("COMMIT");return r}
    catch(e){sql.exec("ROLLBACK");throw e}
  }
 };
 return {db,sql}
}
