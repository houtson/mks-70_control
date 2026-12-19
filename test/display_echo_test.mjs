import { decodeDisplay, displayGlyph, createDisplayReceiver, attachRemoteDisplay } from "../webmidi/display-echo.mjs";
import { recall, edit, attributesOnly, forChannel } from "./display_echo_fixtures.mjs";
import { decodeFeedback } from "../webmidi/tone.mjs";
let assertions=0;
function assert(ok, message) {
  assertions++;
  if (!ok) throw new Error(message);
}
function equal(actual, expected, message) {
  assert(JSON.stringify(actual) === JSON.stringify(expected),
    `${message}: expected ${JSON.stringify(expected)}, got ${JSON.stringify(actual)}`);
}
const a=decodeDisplay(recall);
equal(a.channel,1,"channel conversion");
equal(a.text,"I-A1 ALPHA PRESET          2   1","raw glyph mapping and spacing");
equal(a.characters.length,32,"32 raw characters");
equal(a.attributes.join(""),"20000000000000000000000000000002","all attribute positions");
equal(decodeDisplay(edit).text,"I-A1 TONE-A  1  52 VCF FREQ   17","actual edit screen");
equal(decodeDisplay(attributesOnly).attributes.join(""),"20000000000000000000000001110113","attribute-only update");
equal(displayGlyph(0),"0","native digit zero");
equal(displayGlyph(0x1f),"·","unknown glyph placeholder");
equal(displayGlyph(0x7f),"·","DEL placeholder");
for (let [index,value] of [[0,0xf1],[1,0x41],[2,0x4e],[5,2],[6,16],[7,2],[12,128],[40,64],[50,16],[51,0xf8]]) {
  const invalid=recall.slice(); invalid[index]=value;
  equal(decodeDisplay(invalid),null,`reject invalid index ${index}`);
}
equal(decodeDisplay(recall.slice(0,-1)),null,"reject truncated frame");
equal(decodeDisplay([...recall,0]),null,"reject trailing data");
equal(decodeDisplay([...recall.slice(0,10),-1,...recall.slice(11)]),null,"reject negative data");

const changed=[];
const portA={}, portB={};
const receiver=createDisplayReceiver(state=>changed.push(state),()=>new Date(0));
receiver.setSource(null,1);
equal(changed.at(-1).status,"Disconnected","offline");
receiver.setSource(portA,1);
equal(changed.at(-1).status,"Waiting for display","await first snapshot");
equal(receiver.receive(recall,portA),"display snapshot","receive actual snapshot");
equal(changed.at(-1).snapshot.text,a.text,"receive actual value");
let count=changed.length;
equal(receiver.receive(recall,portA),"duplicate display snapshot","deduplication");
equal(changed.length,count,"no unnecessary paint");
equal(receiver.receive(forChannel(edit,3),portA),"display on other channel","wrong channel filtered");
equal(receiver.receive(edit,portB),"display from unselected input","wrong source filtered");
const malformed=edit.slice(); malformed[5]=2;
equal(receiver.receive(malformed,portA),"invalid display snapshot","private malformed consumed");
equal(changed.length,count,"rejected messages preserve state");
const native=[0xf0,0x41,0x36,0,0x24,0x20,1,0x22,42,0xf7];
equal(receiver.receive(native,portA),null,"native IPR handled elsewhere");
equal(decodeFeedback(native,1).edits,[[0x22,42]],"native decoder unaffected");
equal(receiver.receive([0x90,60,100],portA),null,"normal note ignored by display");
receiver.setSource(portA,1);
equal(changed.length,count,"same port refresh does not clear");
equal(receiver.receive(attributesOnly,portA),"display snapshot","attributes-only change repaints");
equal(receiver.receive(edit,portA),"display snapshot","edit update accepted");
receiver.setSource(portA,3);
equal(changed.at(-1).snapshot,null,"channel change clears old screen");
equal(receiver.receive(edit,portA),"display on other channel","old channel rejected");
equal(receiver.receive(forChannel(edit,3),portA),"display snapshot","new channel accepted");
receiver.setSource(portB,3);
equal(changed.at(-1).snapshot,null,"port change clears old screen");
receiver.setSource(null,3);
equal(changed.at(-1).status,"Disconnected","unplug clears");

function element() {
  return {dataset:{}, attributes:{}, setAttribute(key,value){this.attributes[key]=value;},
    replaceChildren(...cells){this.cells=cells;}};
}
const screen=element(), status=element(), channelLabel=element(), updated=element();
screen.ownerDocument={createElement:element};
const ui=attachRemoteDisplay({screen,status,channelLabel,updated});
ui.setSource(portA,1);
ui.receive(recall,portA);
equal(screen.cells.length,32,"fixed character cells");
equal(screen.cells.map(c=>c.textContent).join(""),a.text,"actual screen text");
equal(screen.cells[31].dataset.attribute,"2","raw two-bit attribute exposed");
equal(screen.cells[31].dataset.glyph,"01","retains raw numeric code");
equal(status.dataset.state,"received","received indicator");
ui.setSource(null,1);
equal(screen.cells.map(c=>c.textContent).join("")," ".repeat(32),"clear screen");
assert(screen.cells.every(c=>!Object.hasOwn(c.dataset,"attribute")),"clear raw attributes");
(typeof print==="function"?print:console.log)(`PASS: ${assertions} display protocol, routing and rendering assertions`);
