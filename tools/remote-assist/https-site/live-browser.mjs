// Actual deployed page interaction; dummy code supplied over stdin, never logged.
import {chromium} from "playwright";
let data="";for await(const chunk of process.stdin)data+=chunk;
const {code,url}=JSON.parse(data);data="";
const browser=await chromium.launch({headless:true, args:["--no-sandbox"]});
try{
 const page=await browser.newPage();
 await page.goto(url,{waitUntil:"domcontentloaded",timeout:30000});
 await page.locator("#code").fill(code);
 await page.locator("#connect").click();
 await page.waitForFunction(()=>document.querySelector("#status")?.textContent==="Connected – private session",{},{timeout:25000});
 await page.waitForFunction(()=>document.querySelector("#metrics")?.textContent.includes("actual_emulator_fps"),{},{timeout:15000});
 await page.locator("#stop").click();
 await page.waitForFunction(()=>document.querySelector("#status")?.textContent==="Disconnected",{},{timeout:20000});
 console.log("PASS actual hosted browser UI: code entered, paired, real ARM metrics displayed, disconnect")
}finally{await browser.close()}
