#!/usr/bin/env python3
"""Design mock of the NETWORK screen: writes network.html (480 x 480, the
device's colours, Montserrat 16 / 18 px as on the screen). State and language
come from the URL hash: #state=idle|portal|first|off|dialog|client&lang=en.
"""
import json
import os
import segno

HERE = os.path.dirname(os.path.abspath(__file__))
texts = json.load(open(os.path.join(HERE, "texts.json"), encoding="utf-8"))

AP_SSID = "ComfoSense-A1B2"
AP_PASS = "7KQ4-MXWP"
qr = segno.make("WIFI:T:WPA;S:%s;P:%s;;" % (AP_SSID, AP_PASS), error="m")
rows = [[1 if cell else 0 for cell in row] for row in qr.matrix]

html = r"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>NETWORK screen mock</title>
<style>
@font-face { font-family: "Mont"; font-weight: 400; src: url("../fonts/montserrat-latin-400.woff") format("woff"); }
@font-face { font-family: "Mont"; font-weight: 700; src: url("../fonts/montserrat-latin-700.woff") format("woff"); }
html, body { margin: 0; background: #000; }
#s { position: relative; width: 480px; height: 480px; overflow: hidden; background: #000;
     font: 400 16px/19px "Mont"; color: #fff; }
#s * { position: absolute; white-space: nowrap; box-sizing: border-box; }
.b { font: 700 18px/21px "Mont"; }
.sec { color: rgb(163,224,255); }
.panel { left: 9px; width: 462px; border-radius: 20px; background: rgb(0,33,56); }
.dot { top: 22px; width: 8px; height: 8px; border-radius: 4px; background: #fff; opacity: .35; }
.dot.on { opacity: 1; }
.pill { height: 32px; border-radius: 16px; background: rgb(10,58,92); text-align: center; line-height: 32px; }
.sw { width: 56px; height: 30px; border-radius: 15px; background: rgb(10,58,92); }
.sw i { top: 3px; left: 3px; width: 24px; height: 24px; border-radius: 12px; background: #fff; }
.sw.on { background: rgb(0,199,255); }
.sw.on i { left: 29px; }
.wrap { white-space: normal !important; }
#qr { background: #fff; border-radius: 6px; }
#shade { left: 0; top: 0; width: 480px; height: 480px; background: rgba(0,0,0,.6); }
#dlg { left: 30px; top: 100px; width: 420px; height: 280px; border-radius: 20px; background: rgb(0,33,56);
       border: 2px solid rgb(10,58,92); }
.btn { height: 48px; border-radius: 24px; text-align: center; font: 700 18px/48px "Mont"; }
</style></head><body><div id="s"></div>
<script>
const T = __TEXTS__, LANGS = __LANGS__, QR = __QR__;
const AP_SSID = "__SSID__", AP_PASS = "__PASS__";
const q = Object.fromEntries(location.hash.slice(1).split("&").map(p => p.split("=")));
const lang = Math.max(0, LANGS.indexOf(q.lang || "en")), state = q.state || "idle";
const t = (k) => T[k][lang];
const s = document.getElementById("s");
function el(parent, cls, x, y, text, w) {
  const e = document.createElement("div");
  e.className = cls; e.style.left = x + "px"; e.style.top = y + "px";
  if (w) e.style.width = w + "px";
  if (text !== undefined) e.textContent = text;
  parent.appendChild(e); return e;
}
function panel(y, h) { const p = el(s, "panel", 9, y); p.style.height = h + "px"; return p; }
function row(p, y, caption, value) { el(p, "sec", 20, y, caption); el(p, "", 150, y, value); }

const client = state.startsWith("client"), wifiOn = state !== "off" && state !== "dialog-done";
const first = state === "first", portal = state === "portal" || first;

// Header: title and four page dots, the last one lit
el(s, "b", 20, 16, t("NETWORK"));
for (let i = 0; i < 4; i++) el(s, "dot" + (i === 3 ? " on" : ""), 460 - 56 + 16 * i, 22);

// WI-FI
let p = panel(52, 108);
el(p, "", 20, 14, t("WIFI_TITLE"));
const sw = el(p, "sw" + (wifiOn ? " on" : ""), 386, 9); el(sw, "", 0, 0).outerHTML = "<i></i>";
if (client) sw.style.opacity = .4;
row(p, 44, t("NET_NAME"), first ? t("NOT_SET") : "MyHome");
row(p, 70, t("STATUS"), !wifiOn ? t("WIFI_OFF") : first ? t("NOT_CONNECTED") : t("CONNECTED"));

// SETUP
p = panel(173, 174);
el(p, "", 20, 14, t("SETUP"));
const pill = el(p, "pill", 462 - 20 - 150, 7, portal ? t("STOP") : t("START"), 150);
if (first) pill.style.display = "none";      // nothing to go back to before the first setup
if (!portal) {
  const h1 = el(p, "wrap", 20, 52, t("SETUP_HINT"), 422); h1.id = "h1";
  const hint = el(p, "wrap sec", 20, 104, "", 422); hint.id = "h2";
  const parts = t("SETUP_HINT2").split("%s");
  hint.textContent = parts[0] + AP_SSID + parts[1];
} else {
  el(p, "b", 20, 46, "1");
  el(p, "sec", 42, 47, t("JOIN"));
  el(p, "b", 42, 70, AP_SSID);
  el(p, "sec", 42, 97, t("PASSWORD"));
  const pw = el(p, "b", 42, 96, AP_PASS); pw.id = "pw";
  el(p, "b", 20, 122, "2");
  el(p, "sec", 42, 123, t("OPEN"));
  const ad = el(p, "b", 42, 122, "192.168.4.1"); ad.id = "ad";
  if (!first) el(p, "sec", 42, 148, t("CLOSES_IN").replace("%d", "9"));
  // QR code 120 x 120 with a white margin
  const n = QR.length, cell = Math.floor(112 / n), size = cell * n, off = Math.floor((120 - size) / 2);
  const qr = el(p, "", 322, 44); qr.id = "qr"; qr.style.width = "120px"; qr.style.height = "120px";
  let rects = "";
  for (let y = 0; y < n; y++) for (let x = 0; x < n; x++)
    if (QR[y][x]) rects += `<rect x="${off + x * cell}" y="${off + y * cell}" width="${cell}" height="${cell}"/>`;
  qr.innerHTML = `<svg width="120" height="120" style="position:absolute;left:0;top:0" shape-rendering="crispEdges">${rects}</svg>`;
}

// OPERATION
p = panel(360, 111);
el(p, "", 20, 14, t("OPERATION"));
row(p, 44, t("MODE_ROW"), client ? t("MODE_CLIENT") : t("MODE_BRIDGE"));
row(p, 70, t("TIME_ROW"), !wifiOn ? t("TIME_UNIT") : first ? t("TIME_UNIT") : t("TIME_INTERNET"));

// Message over the screen
if (state === "dialog" || state === "client-dialog") {
  el(s, "", 0, 0).id = "shade";
  const d = el(s, "", 30, 100); d.id = "dlg";
  const isOff = state === "dialog";
  el(d, "b", 22, 20, t(isOff ? "OFF_TITLE" : "CLIENT_TITLE"));
  const body = el(d, "wrap", 22, 56, t(isOff ? "OFF_BODY" : "CLIENT_BODY"), 372);
  body.style.lineHeight = "22px"; body.id = "body";
  if (isOff) {
    const c = el(d, "btn", 22, 208, t("CANCEL"), 178); c.style.background = "rgb(10,58,92)";
    const o = el(d, "btn", 216, 208, t("TURN_OFF"), 178); o.style.background = "rgb(0,199,255)";
  } else {
    const o = el(d, "btn", 119, 208, t("OK"), 178); o.style.background = "rgb(0,199,255)";
  }
}

// The value after a caption on the same line starts 8 px after the caption
document.fonts.ready.then(() => {
  for (const id of ["pw", "ad"]) {
    const v = document.getElementById(id); if (!v) continue;
    const cap = v.previousSibling; v.style.left = (cap.offsetLeft + cap.offsetWidth + 8) + "px";
  }
  const h1 = document.getElementById("h1"), h2 = document.getElementById("h2");
  if (h1) h2.style.top = (h1.offsetTop + h1.offsetHeight + 10) + "px";
  // Fit report for the render script: anything wider than its slot
  const over = [];
  for (const e of s.querySelectorAll("div")) {
    if (e.id === "shade" || e.id === "s") continue;
    const par = e.parentElement, limit = par.id === "s" ? 480 : par.clientWidth - 20;
    if (!e.classList.contains("wrap") && !e.classList.contains("pill") && !e.classList.contains("btn") &&
        e.textContent && e.offsetLeft + e.offsetWidth > limit) over.push(e.textContent + " ends " + (e.offsetLeft + e.offsetWidth) + " > " + limit);
    if ((e.classList.contains("pill") || e.classList.contains("btn")) && e.scrollWidth > e.clientWidth) over.push("button: " + e.textContent);
  }
  const b = document.getElementById("body");
  if (b && b.offsetTop + b.offsetHeight > 200) over.push("message body ends " + (b.offsetTop + b.offsetHeight));
  if (h2 && h2.offsetTop + h2.offsetHeight > 162) over.push("setup hint ends " + (h2.offsetTop + h2.offsetHeight));
  const qr = document.getElementById("qr");
  if (qr) for (const e of qr.parentElement.querySelectorAll("div")) {
    if (e !== qr && !e.classList.contains("pill") && e.offsetLeft + e.offsetWidth > 314) over.push("runs into the QR code: " + e.textContent);
  }
  window.__over = over; window.__ready = true;
});
</script></body></html>
"""
html = (html.replace("__TEXTS__", json.dumps(texts["texts"], ensure_ascii=False))
            .replace("__LANGS__", json.dumps(texts["langs"]))
            .replace("__QR__", json.dumps(rows))
            .replace("__SSID__", AP_SSID).replace("__PASS__", AP_PASS))
open(os.path.join(HERE, "network.html"), "w", encoding="utf-8").write(html)
print("wrote network.html, QR", len(rows), "modules")
