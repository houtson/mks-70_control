// Run against the local webmidi HTTP server with Playwright installed.
// Supply PLAYWRIGHT_MODULE if Playwright isn't in the normal Node path.
import assert from "node:assert/strict";
import { createRequire } from "node:module";
import { recall, edit, attributesOnly, forChannel } from "./display_echo_fixtures.mjs";
const require = createRequire(import.meta.url);
const { chromium } = require(process.env.PLAYWRIGHT_MODULE || "playwright");
const base = process.env.PANEL_URL || "http://127.0.0.1:8765/";
const browser = await chromium.launch({ channel: "chrome", headless: true, args: ["--no-sandbox"] });
try {
  for (const [query,width] of [["",1440],["?engine=shared",1024],["?theme=charcoal",375]]) {
    const page=await browser.newPage({viewport:{width,height:900}});
    const errors=[];
    page.on("pageerror",error=>errors.push(error.message));
    await page.addInitScript(()=>{
      window.tx=[];
      window.rackInput={id:"rack-in",state:"connected",name:"Test MIDI In"};
      window.otherInput={id:"other-in",state:"connected",name:"Other MIDI In"};
      const output={id:"rack-out",state:"connected",name:"Test MIDI Out",send(bytes){window.tx.push([...bytes]);}};
      window.midiAccess={sysexEnabled:true,inputs:new Map([[rackInput.id,rackInput],[otherInput.id,otherInput]]),
        outputs:new Map([[output.id,output]]),addEventListener(name,callback){if(name==="statechange")this.change=callback;}};
      Object.defineProperty(navigator,"requestMIDIAccess",{value:async()=>window.midiAccess});
    });
    await page.goto(base+query);
    const $=s=>page.locator(s);
    const text=()=>$("#remote-display-screen").textContent();
    const state=()=>$("#remote-display-status").textContent();
    const tx=()=>page.evaluate(()=>window.tx);
    const receive=(frame,source="rackInput")=>page.evaluate(({bytes,source})=>{
      const port=window[source]; port.onmidimessage?.({data:new Uint8Array(bytes),currentTarget:port});
    },{bytes:Array.from(frame),source});
    await $("#connect").click();
    await $("#channel").selectOption("3");
    await $("#midi-out").selectOption("rack-out");
    await $("#midi-in").selectOption("rack-in");
    assert.equal(await state(),"Waiting for display");
    assert.equal(await $(".remote-display-cell").count(),32);
    assert.equal(await tx().then(a=>a.length),0);
    const target=()=>$("#target input:checked").inputValue();
    await $('#target input[value="2"]').evaluate(e=>e.click());
    await receive([0xf0,0x41,0x34,2,0x24,0x20,1,0,0,0xf7]);
    assert.equal(await target(),"2");
    await receive([0xf0,0x41,0x34,2,0x24,0x30,1,0,0,0xf7]);
    assert.equal(await target(),"1");
    assert.equal(await $("#display-target").textContent(),"TONE A");
    const before=await $("#display-values").textContent();

    await receive(forChannel(recall,3));
    assert.equal(await text(),"I-A1 ALPHA PRESET          2   1");
    assert.equal(await state(),"Received");
    assert.equal(await $("#display-values").textContent(),before);
    assert.equal(await $(".remote-display-cell").last().getAttribute("data-attribute"),"2");
    assert.doesNotMatch(await $("#log").textContent(),/7D 4D 4B 53/);
    await receive(forChannel(attributesOnly,3));
    assert.equal(await text(),"I-A1 ALPHA PRESET          2   1");
    assert.equal(await $(".remote-display-cell").last().getAttribute("data-attribute"),"3");
    await receive(edit); // other channel
    const invalid=forChannel(edit,3); invalid[5]=2;
    await receive(invalid);
    assert.equal(await text(),"I-A1 ALPHA PRESET          2   1");
    // Native IPR still reaches both control engines.
    await receive([0xf0,0x41,0x36,2,0x24,0x20,1,0x22,42,0xf7]);
    assert.match(await $("#display-values").textContent(),/42 · Rack/);
    assert.equal(await text(),"I-A1 ALPHA PRESET          2   1");
    await receive(forChannel(edit,3));
    assert.equal(await text(),"I-A1 TONE-A  1  52 VCF FREQ   17");
    assert.match(await $("#display-values").textContent(),/42 · Rack/);
    await $("#log-display").check();
    await receive(forChannel(edit,3));
    assert.match(await $("#log").textContent(),/duplicate display snapshot/);
    await $("#channel").selectOption("4");
    assert.equal(await state(),"Waiting for display");
    assert.equal(await text()," ".repeat(32));
    await receive(forChannel(recall,3));
    assert.equal(await state(),"Waiting for display");
    await receive(forChannel(recall,4));
    assert.equal(await state(),"Received");
    // Unrelated MIDI statechange must not clear a valid snapshot.
    await page.evaluate(()=>midiAccess.change());
    assert.equal(await state(),"Received");
    await $("#midi-in").selectOption("other-in");
    assert.equal(await state(),"Waiting for display");
    await receive(forChannel(edit,4));
    assert.equal(await state(),"Waiting for display");
    await receive(forChannel(edit,4),"otherInput");
    assert.equal(await state(),"Received");
    await page.evaluate(()=>{otherInput.state="disconnected";midiAccess.change();});
    assert.equal(await state(),"Disconnected");
    assert.equal(await text()," ".repeat(32));
    assert.deepEqual(await tx(),[]);
    // 32 cells fit the display strip even on the narrow charcoal variant.
    assert.equal(await $("#remote-display-screen").evaluate(e=>e.scrollWidth<=e.clientWidth),true);
    await $('#target input[value="both"]').evaluate(e=>e.click());
    assert.equal(await target(),"both");
    await $("#recall-patch").evaluate(e=>e.click());
    assert.equal(await target(),"1");
    assert.deepEqual(await tx(),[[0xc3,0]]);
    assert.deepEqual(errors,[]);
    console.log(`PASS ${query||"JavaScript panel"} (${width}px): actual frames, native IPR, input/channel reset, log and Patch target reset`);
    await page.close();
  }
} finally { await browser.close(); }
