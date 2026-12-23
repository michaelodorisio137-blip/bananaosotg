// Actual deployed page interaction; dummy code supplied over stdin, never logged.
import {chromium} from "playwright";
let data="";for await(const chunk of process.stdin)data+=chunk;
const {code,url}=JSON.parse(data);data="";
let stage="launch",browser;
try{
 browser=await chromium.launch({headless:true,args:["--no-sandbox"]});console.log("Browser launch OK");stage="page";
 const page=await browser.newPage();
 const resp=await page.goto(url,{waitUntil:"domcontentloaded",timeout:30000});console.log("Page status",resp?.status());stage="code field";
 await page.locator("#code").fill(code);console.log("Code field exists");stage="connect click";
 await page.locator("#connect").click();stage="paired status";
 await page.waitForFunction(()=>document.querySelector("#status")?.textContent==="Connected – private session",{},{timeout:25000});
 console.log("Connected status OK");stage="metrics";
 await page.waitForFunction(()=>document.querySelector("#metrics")?.textContent.includes("actual_emulator_fps"),{},{timeout:15000});
 console.log("Metrics DOM OK");stage="stop click";
 await page.locator("#stop").click();stage="disconnect status";
 await page.waitForFunction(()=>document.querySelector("#status")?.textContent==="Disconnected",{},{timeout:20000});
 console.log("PASS actual hosted browser UI: code entered, paired, real ARM metrics displayed, disconnect")
}catch(e){let m=String(e?.message||"");let category=m.match(/net::ERR_[A-Z_]+|Timeout\s+\d+ms\s+exceeded|strict mode violation|Target page.*closed|Executable doesn.t exist|Evaluation failed|TypeError|ERR_MODULE_NOT_FOUND/);console.log("Browser stage failed:",stage,e?.name||"error",category?.[0]||"unclassified");process.exitCode=1}finally{if(browser)await browser.close()}
