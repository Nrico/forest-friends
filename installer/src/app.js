"use strict";
const $ = id => document.getElementById(id);
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
const CHIP = "ESP32-S3", FLASH = "4MB", APP_AT = 0x10000;
const calm = matchMedia("(prefers-reduced-motion:reduce)").matches;

document.head.append(el("link", { rel: "icon", href: DATA.art.nut_acorn1 }));
for (const [k, name, what] of [["deer", "Deer", "Grazes by the lake, then stops to look around"], ["goat", "Goat", "Prances, butts heads, eats the bushes"], ["rabbit", "Rabbit", "Nibbles grass and leaps for joy"], ["squirrel", "Squirrel", "Always one nut away from happy"],
  ["bluebird", "Bluebird", "Sings, then goes bug hunting"], ["dove", "Dove", "Good company, rarely in a hurry"], ["raven", "Raven", "Keeps an eye on everything"], ["magpie", "Magpie", "Struts through the flowers"]])
  $("friends").append(el("li", {}, el("img", { src: DATA.art[k], alt: "" }), el("b", { textContent: name }), el("span", { textContent: what })));
for (const [k, text] of [["deer", "Lunch by the lake"], ["squirrel", "A very good nut"], ["butterfly", "A visitor"], ["gathering", "Everyone at once"], ["rain", "Caught in the rain"], ["night", "Asleep by the water"]])
  $("live").append(el("li", {}, el("img", { src: (calm ? DATA.still : DATA.live)[k], alt: "" }), el("span", { textContent: text })));

// ---- status -------------------------------------------------------------------
function say(head, text = "", buttons = []) {
  $("head").textContent = head; $("text").textContent = text;
  $("act").replaceChildren(...buttons.map(([label, f, quiet]) => el("button", { type: "button", onclick: f, className: quiet ? "quiet" : "", textContent: label })));
}
const NUTS = ["acorn1", "hazel", "chestnut", "acorn2", "almond", "walnut", "acorn3", "hazel2", "acorn1", "chestnut"];
function progress(pct) {                              // ten nuts, gathered one by one
  let n = $("nuts");
  if (!n) {
    n = el("div", { id: "nuts" }, ...NUTS.map(k => el("img", { src: DATA.art["nut_" + k], alt: "" })), el("b"));
    n.setAttribute("role", "progressbar"); n.setAttribute("aria-label", "Install progress"); $("act").replaceChildren(n);
  }
  n.setAttribute("aria-valuenow", pct); n.lastChild.textContent = pct + "%";
  [...n.children].slice(0, 10).forEach((im, i) => im.classList.toggle("got", pct >= (i + 1) * 10));
}
const installButton = (label = "Install") => [label, install];
let busy = false;
function idle() {
  if (!navigator.serial) return say("Open this page in Chrome or Edge on a computer", "This browser can’t talk to USB boards. Safari, Firefox and phones don’t support it. You can still enjoy the meadow.");
  say("Plug in the board", "Use a USB-C cable that carries data, then press Install.", [installButton()]);
}

// ---- installing ---------------------------------------------------------------
class Stop extends Error { constructor(head, text) { super(head); this.head = head; this.text = text; } }

// The firmware is one download, checked and then cut into its four parts.
async function fetchParts() {
  let all;
  try {
    const r = await fetch("firmware.bin.gz"); if (!r.ok) throw new Error(r.status);
    all = await new Response(r.body.pipeThrough(new DecompressionStream("gzip"))).arrayBuffer();
    const sum = [...new Uint8Array(await crypto.subtle.digest("SHA-256", all))].map(b => b.toString(16).padStart(2, "0")).join("");
    if (sum !== DATA.blob) throw new Error("wrong checksum");
  } catch (e) { console.error("download", e); throw new Stop("The download didn’t work", "Nothing was changed. Check your internet connection and reload this page."); }
  let at = 0;
  return DATA.parts.map(([address, size]) => ({ address, data: new Uint8Array(all.slice(at, at += size)) }));
}

// What is on the board now: "same", "older", "blank" or "other".
async function whatsThere(loader) {
  for (const [size, md5] of [[DATA.size, DATA.md5], ...DATA.older])
    if (await loader.flashMd5sum(APP_AT, size) === md5) return md5 === DATA.md5 ? "same" : "older";
  return (await loader.readFlash(APP_AT, 16)).every(b => b === 0xff) ? "blank" : "other";
}
const ask = (head, text, yes, no) => new Promise(done => say(head, text, [[yes, () => done(true)], [no, () => done(false), true]]));

async function install() {
  if (busy) return;
  let port;
  try { port = await navigator.serial.requestPort({ filters: [{ usbVendorId: 0x303a }] }); }
  catch (e) {
    if (e.name === "NotFoundError") return say("No board chosen", "Press Install and pick “USB JTAG/serial debug unit” in the list. If the list is empty, see “If the board isn’t found” below.", [installButton()]);
    return say("The browser wouldn’t open the board list", e.message, [installButton("Try again")]);
  }
  busy = true;
  const transport = new esptool.Transport(port, false);
  let stage = "connect", loader, end;
  const log = [];
  try {
    say("Connecting to the board", "Keep it plugged in.");
    loader = new esptool.ESPLoader({ transport, baudrate: 115200, romBaudrate: 115200, terminal: { clean() {}, writeLine: s => log.push(s), write: s => log.push(s) } });
    await loader.main();
    stage = "check";
    if (loader.chip.CHIP_NAME !== CHIP) throw new Stop("This isn’t an S3 Mini Pro", `The board has an ${loader.chip.CHIP_NAME} chip and this needs an ${CHIP}. Nothing was changed.`);
    const size = await loader.detectFlashSize();
    if (size !== FLASH) throw new Stop("This isn’t an S3 Mini Pro", `It has the right chip but ${size || "an unknown amount"} of storage, where the S3 Mini Pro has ${FLASH}. Nothing was changed.`);
    say("Checking what’s on the board");
    const now = await whatsThere(loader);
    let go = true;
    if (now === "same") go = await ask("This board already has Forest Friends", "It’s the same version. Installing again is safe and keeps your screen choice.", "Install again", "Leave it");
    else if (now === "other") go = await ask("There’s something else on this board", "It could be another project, or an install that didn’t finish. Installing replaces it, and this page can’t bring it back.", "Replace it", "Leave it");
    if (!go) end = () => say("Nothing was changed", "The board is running what it had before.", [installButton()]);
    else {
      say("Fetching the animals", "The download is about 2 MB.");
      const fileArray = await fetchParts();
      stage = "write";
      say(now === "older" ? "Updating Forest Friends" : "Moving the animals in", "This takes about a minute. Don’t unplug the board or close this page."); progress(0);
      const sizes = fileArray.map(f => f.data.length), all = sizes.reduce((a, b) => a + b);
      // Every part is read back as a checksum by the board; a mismatch throws.
      await loader.writeFlash({ fileArray, flashMode: "keep", flashFreq: "keep", flashSize: "keep", eraseAll: false, compress: true,
        reportProgress: (i, done, total) => progress(Math.floor(100 * (sizes.slice(0, i).reduce((a, b) => a + b, 0) + sizes[i] * done / total) / all)) });
      stage = "done";
      end = () => { say("Now look at the board", "If it asks about clean edges, press any button on the board while the card has no strip of speckles. Then the animals arrive. If nothing appears, unplug it and plug it back in.", [installButton("Install on another board")]); document.querySelector("iframe").contentWindow.postMessage({ type: "cheer" }, location.origin); };
    }
  } catch (e) {
    console.error(stage, e, log.join("\n"));
    end = () => {
      const again = [installButton("Try again")];
      if (e instanceof Stop) say(e.head, e.text, again);
      else if (stage === "write") say("The install didn’t finish", "The board won’t start until it does. Check the cable, then press Try again.", again);
      else if (stage === "connect" && /open/i.test(e.message)) say("Another program is using the board", "Close any serial monitor or other tab that is connected to it, then try again.", again);
      else say("The board didn’t answer", "Nothing was changed. Unplug it, hold the left button while you plug it back in, then let go and try again.", again);
    };
  }
  if (loader && loader.chip) try { await loader.after("hard_reset"); } catch (e) { console.warn("reset", e); }
  try { await transport.disconnect(); } catch (e) { console.warn("close", e); }
  busy = false;
  end();
}
addEventListener("beforeunload", e => { if (busy) e.preventDefault(); });

idle();
