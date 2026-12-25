#include "ota.h"
#include <WiFi.h>
#include <WiFiClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <mdns.h>
#include <Update.h>
#include <time.h>
#include "../portal/portal.h"
#include "update_image.h"
#include "../wifi/device_name.h"
#include "../config/config_store.h"

namespace comfoair {
  
// Static members for log buffer
char OTA::logBuffer[LOG_BUFFER_SIZE][LOG_MESSAGE_MAX_LEN];
int OTA::logIndex = 0;
int OTA::logCount = 0;

// Add log message to circular buffer
void OTA::addLog(const char* message) {
  // Get current time
  time_t now;
  struct tm timeinfo;
  time(&now);
  localtime_r(&now, &timeinfo);
  
  // Format: HH:MM:SS - message
  // If time is not synced yet (year < 2020), fall back to milliseconds
  if (timeinfo.tm_year > (2020 - 1900)) {
    snprintf(logBuffer[logIndex], LOG_MESSAGE_MAX_LEN, "%02d:%02d:%02d - %s", 
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec, message);
  } else {
    // Fallback to milliseconds if time not synced yet
    snprintf(logBuffer[logIndex], LOG_MESSAGE_MAX_LEN, "%lums: %s", millis(), message);
  }
  
  logIndex = (logIndex + 1) % LOG_BUFFER_SIZE;
  if (logCount < LOG_BUFFER_SIZE) logCount++;
}

/*
 * Web log and firmware update page. Plain script, nothing loaded from
 * another host (it is also used on the setup Wi-Fi, without internet). Its
 * POSTs carry the header the device asks for (portal.h).
 *
 * Look of the setup page: the style values below are copies of the ones in
 * portal/web/index.html, change both. Unlike the setup page it is not a
 * narrow column: the cards, and with them the log, are as wide as the page
 * (owner's decision; the log is cyan on black, 400 px high).
 *
 * The page is the raw pieces R"HTML( ... )HTML" below, in their order;
 * portal/tools/mock_device.mjs reads them from this file. Keep the page in
 * such pieces only.
 */

static const char serverIndex[] PROGMEM =
R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ComfoSense Touch web log</title>
<link rel="icon" href="data:,">
<style>
:root {
  --bg: #000; --panel: #002138; --track: #0a3a5c; --line: #124a72;
  --cyan: #00c7ff; --text: #fff; --soft: #a3e0ff; --bad: #ff8a7a;
}
* { box-sizing: border-box; }
html { -webkit-text-size-adjust: 100%; }
body { margin: 0; background: var(--bg); color: var(--text);
  font: 16px/1.4 system-ui, -apple-system, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif; }
main { padding: 16px 12px 24px; }
header { display: flex; align-items: center; justify-content: space-between; gap: 8px 12px; flex-wrap: wrap; padding: 4px 8px 2px; }
/* The icon links to the device's other two pages, a round button each. No text: aria-label and title name them */
.nav { display: flex; flex: none; gap: 8px; margin-left: auto; }
.nav a { display: flex; width: 44px; height: 44px; border: 2px solid transparent; border-radius: 50%; background: var(--panel); color: var(--soft); }
.nav svg { width: 28px; height: 28px; margin: auto; fill: currentColor; }
/* The project's icon: thicker lines than the Material icons, so drawn a little smaller */
.nav .mark { width: 24px; height: 24px; }
h1 { flex: 1 1 10em; font-size: 20px; margin: 0; font-weight: 700; letter-spacing: .01em; }
h1 span { color: var(--soft); font-weight: 400; white-space: nowrap; }
.sub { color: var(--soft); font-size: 14px; margin: 2px 8px 0; }
.sub:empty { display: none; }
section { background: var(--panel); border-radius: 20px; padding: 14px 16px 16px; margin-top: 12px; }
h2 { font-size: 15px; font-weight: 400; text-transform: uppercase; letter-spacing: .03em; margin: 0 0 10px; }
button, .btn { min-height: 44px; padding: 8px 18px; border-radius: 22px; border: 2px solid transparent; font: inherit;
  background: var(--track); color: var(--text); cursor: pointer; text-decoration: none; display: inline-flex;
  align-items: center; justify-content: center; }
button.primary { background: var(--cyan); color: #00213a; font-weight: 700; }
button.danger { background: transparent; border-color: var(--line); color: var(--bad); }
button[aria-pressed=true] { border-color: var(--cyan); }
button:focus-visible, a:focus-visible, #logs:focus-visible {
  outline: none; border-color: var(--cyan); box-shadow: 0 0 0 2px var(--cyan); }
.links { display: flex; flex-wrap: wrap; gap: 10px; margin-top: 12px; }
#logs { background: #000; color: var(--cyan); border: 1px solid var(--line); border-radius: 12px; padding: 10px; height: 400px;
  overflow-y: scroll; font-family: monospace; font-size: 12px; line-height: normal; white-space: pre-wrap; word-break: break-all; }
#st, #prg { margin: 10px 0 0; font-size: 14px; }
#st:empty { display: none; }
#st.bad { color: var(--bad); }
input[type=file] { width: 100%; margin-top: 14px; font-size: 14px; color: var(--soft); }
input[type=file]::file-selector-button { min-height: 36px; margin-right: 10px; padding: 4px 14px; border: 0; border-radius: 18px;
  background: var(--track); color: var(--text); font: inherit; cursor: pointer; }
#dlg { position: fixed; inset: 0; background: rgba(0,0,0,.7); display: flex; align-items: center; justify-content: center; padding: 16px; }
#dlg > div { background: var(--panel); border: 2px solid var(--track); border-radius: 20px; padding: 18px; max-width: 420px; width: 100%; }
#dlg h3 { margin: 0 0 16px; font-size: 18px; }
#dlg .links { justify-content: flex-end; margin-top: 0; }
.credit { margin: 24px 8px 0; font-size: 12px; color: var(--soft); text-align: center; }
.credit a { color: inherit; white-space: nowrap; }
[hidden] { display: none !important; }
</style>
</head>
<body>
<main>
  <header>
    <h1>ComfoSense Touch <span>web log</span></h1>
    <nav class="nav">
      <a href="/app" id="app" aria-label="Web app" title="Web app" hidden><svg class="mark" viewBox="0 0 16 16" aria-hidden="true" focusable="false"><g fill="none" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M4 6.6L8.65 2.4Q9.25 1.9 9.85 2.4L14.1 6.25Q14.5 6.6 14.5 7.1V13.1Q14.5 14.1 13.5 14.1H5Q4 14.1 4 13.1" stroke="#ffffff"/><path d="M1 10.3H9.6A1.9 1.9 0 1 0 7.7 8.4" stroke="#00c8ff"/></g></svg></a>
      <a href="/setup" aria-label="Settings (setup page)" title="Settings (setup page)"><svg viewBox="0 0 24 24" aria-hidden="true" focusable="false"><path d="M19.43 12.98c.04-.32.07-.64.07-.98s-.03-.66-.07-.98l2.11-1.65c.19-.15.24-.42.12-.64l-2-3.46c-.09-.16-.26-.25-.44-.25-.06 0-.12.01-.17.03l-2.49 1c-.52-.4-1.08-.73-1.69-.98l-.38-2.65C14.46 2.18 14.25 2 14 2h-4c-.25 0-.46.18-.49.42l-.38 2.65c-.61.25-1.17.59-1.69.98l-2.49-1q-.09-.03-.18-.03c-.17 0-.34.09-.43.25l-2 3.46c-.13.22-.07.49.12.64l2.11 1.65c-.04.32-.07.65-.07.98s.03.66.07.98l-2.11 1.65c-.19.15-.24.42-.12.64l2 3.46c.09.16.26.25.44.25.06 0 .12-.01.17-.03l2.49-1c.52.4 1.08.73 1.69.98l.38 2.65c.03.24.24.42.49.42h4c.25 0 .46-.18.49-.42l.38-2.65c.61-.25 1.17-.59 1.69-.98l2.49 1q.09.03.18.03c.17 0 .34-.09.43-.25l2-3.46c.12-.22.07-.49-.12-.64zm-1.98-1.71c.04.31.05.52.05.73s-.02.43-.05.73l-.14 1.13.89.7 1.08.84-.7 1.21-1.27-.51-1.04-.42-.9.68c-.43.32-.84.56-1.25.73l-1.06.43-.16 1.13-.2 1.35h-1.4l-.19-1.35-.16-1.13-1.06-.43c-.43-.18-.83-.41-1.23-.71l-.91-.7-1.06.43-1.27.51-.7-1.21 1.08-.84.89-.7-.14-1.13c-.03-.31-.05-.54-.05-.74s.02-.43.05-.73l.14-1.13-.89-.7-1.08-.84.7-1.21 1.27.51 1.04.42.9-.68c.43-.32.84-.56 1.25-.73l1.06-.43.16-1.13.2-1.35h1.39l.19 1.35.16 1.13 1.06.43c.43.18.83.41 1.23.71l.91.7 1.06-.43 1.27-.51.7 1.21-1.07.85-.89.7zM12 8c-2.21 0-4 1.79-4 4s1.79 4 4 4 4-1.79 4-4-1.79-4-4-4m0 6c-1.1 0-2-.9-2-2s.9-2 2-2 2 .9 2 2-.9 2-2 2"/></svg></a>
    </nav>
  </header>
  <p class="sub" id="who"></p>

  <section>
    <h2 id="logs-h">Serial Logs (Last 300 messages)</h2>
    <div id="logs" tabindex="0" role="region" aria-labelledby="logs-h">Loading logs...</div>
    <div class="links">
      <button type="button" id="refresh">Refresh Logs</button>
      <button type="button" id="clear">Clear Display</button>
      <button type="button" id="autoBtn" aria-pressed="false">Auto-Refresh: OFF</button>
      <button type="button" class="danger" id="restart">Restart Device</button>
    </div>
    <p id="st" role="status" aria-live="polite"></p>
  </section>

  <section>
    <h2 id="fw-h">Firmware Update</h2>
    <a class="btn" href="/setup#sec-fw">Update with one press (setup page)</a>
    <form method="POST" action="#" enctype="multipart/form-data" id="upload_form">
      <input type="file" name="update" aria-labelledby="fw-h">
      <div class="links"><button type="submit">Update Firmware</button></div>
    </form>
    <p id="prg" role="status" aria-live="polite">progress: 0%</p>
  </section>
)HTML"
// Owner's rule: this credit line is never removed (CLAUDE.md, scripts/ci/repo_checks.sh)
R"HTML(
  <p class="credit">ComfoSense Touch &middot; Vincent Verdet &middot; <a href="https://comfosense-touch.verdet.me" target="_blank" rel="noopener">comfosense-touch.verdet.me</a></p>
</main>
<div id="dlg" hidden role="dialog" aria-modal="true" aria-labelledby="dlg-t"><div><h3 id="dlg-t">Are you sure you want to restart the device?</h3><div class="links"><button type="button" id="dlg-no">Cancel</button><button type="button" class="primary" id="dlg-yes">Restart Device</button></div></div></div>
)HTML"
R"HTML(<script>
var $ = function (id) { return document.getElementById(id); };
var autoRefreshInterval = null;
var logs = $('logs');
var HDR = {'X-Requested-With': 'ComfoSense'};
function refreshLogs() {
  fetch('/logs', {cache: 'no-store'}).then(function (r) { return r.text(); }).then(function (t) {
    logs.textContent = t;
    logs.scrollTop = logs.scrollHeight;
  }).catch(function () {});
}
function say(text, bad) {
  $('st').textContent = text;
  $('st').className = bad ? 'bad' : '';
}
$('refresh').addEventListener('click', refreshLogs);
$('clear').addEventListener('click', function () { logs.textContent = ''; });
$('autoBtn').addEventListener('click', function () {
  var b = $('autoBtn');
  if (autoRefreshInterval) {
    clearInterval(autoRefreshInterval);
    autoRefreshInterval = null;
    b.textContent = 'Auto-Refresh: OFF';
  } else {
    autoRefreshInterval = setInterval(refreshLogs, 1000);
    b.textContent = 'Auto-Refresh: ON';
    refreshLogs();
  }
  b.setAttribute('aria-pressed', autoRefreshInterval ? 'true' : 'false');
});
// The question before a restart, as on the setup page: Cancel has the focus,
// Tab stays on the two buttons, Escape is Cancel, the focus goes back
function askRestart(yes) {
  var d = $('dlg'), from = document.activeElement;
  function close(go) {
    d.hidden = true;
    d.onkeydown = null;
    if (from && from.focus) from.focus();
    if (go) yes();
  }
  $('dlg-yes').onclick = function () { close(true); };
  $('dlg-no').onclick = function () { close(false); };
  d.onkeydown = function (e) {
    if (e.key === 'Escape') { e.preventDefault(); close(false); }
    else if (e.key === 'Tab') {
      e.preventDefault();
      (document.activeElement === $('dlg-no') ? $('dlg-yes') : $('dlg-no')).focus();
    }
  };
  d.hidden = false;
  $('dlg-no').focus();
}
$('restart').addEventListener('click', function () {
  askRestart(function () {
    fetch('/restart', {method: 'POST', headers: HDR}).then(function (r) {
      if (!r.ok) { say('The device refused the restart (' + r.status + ').', true); return; }
      say('Device is restarting... Page will reload in 10 seconds.');
      setTimeout(function () { location.reload(); }, 10000);
    }).catch(function () { say('No answer from the device.', true); });
  });
});
refreshLogs();
// Which device this is (several on one network: bridge, remote clients)
fetch('/api/state', {cache: 'no-store'}).then(function (r) { return r.json(); }).then(function (s) {
  var c = s.c || {}, parts = [c.mode === 'client' ? 'Remote client' : c.bridge_off ? 'Bridge (disabled)' : 'Bridge'];
  if (c.name) parts.push(c.name);
  if (s.host) parts.push(s.host);
  $('app').hidden = c.mode !== 'bridge' || !!c.bridge_off;   // only a running bridge serves /app
  $('who').textContent = parts.join(' \u00b7 ');
  if (c.name) document.title = c.name + ' - ' + document.title;
}).catch(function () {});
$('upload_form').addEventListener('submit', function (e) {
  e.preventDefault();
  var prg = $('prg');
  var xhr = new XMLHttpRequest();
  xhr.open('POST', '/update');
  xhr.setRequestHeader('X-Requested-With', 'ComfoSense');
  xhr.upload.addEventListener('progress', function (evt) {
    if (evt.lengthComputable) prg.textContent = 'progress: ' + Math.round(evt.loaded / evt.total * 100) + '%';
  });
  xhr.onload = function () {
    var t = xhr.responseText;
    if (xhr.status !== 200) prg.textContent = 'refused (' + xhr.status + ')';
    else if (t === 'OK') prg.textContent = 'progress: 100% - OK, restarting';
    else if (t === 'FAIL: not an update file') prg.textContent = 'This is not an update file. Use the file ending in -update.bin.';
    else prg.textContent = 'update failed (the device keeps the firmware it has)';
  };
  xhr.onerror = function () { prg.textContent = 'upload failed'; };
  xhr.send(new FormData(this));
});
</script>
</body>
</html>
)HTML";

  WebServer server(80);
  static Portal* g_portal = nullptr;
  static bool update_refused = false;   // the running upload was refused at its start
  static bool update_ok = false;        // the last upload ended with Update.end() OK
  static bool update_checked = false;   // the first bytes of the running upload were checked
  static bool update_not_app = false;   // ... and they are not an application image

  // The name of every device before 2.1.0. The bridge still answers it, with
  // its station address (a delegated mDNS host): old links and bookmarks work.
  static const char OLD_MDNS_HOST[] = "comfoesp32";
  static bool mdns_up = false;
  static uint32_t old_name_ip = 0;          // address the old name answers with, 0 = not delegated
  static unsigned long old_name_checked = 0;
  static bool old_name_failed_logged = false;

  // Bridge only, from loop() (OTA::loop()), once a second: the old name
  // follows the station address. The mDNS calls only queue an action for
  // the mDNS task (no waiting); remove first, then add with the new address
  // (an add of a name already delegated is dropped by the mDNS task, so the
  // address could not change otherwise). A refused call (its queue full) is
  // tried again a second later; nothing is left allocated by a refusal.
  static void keepOldName() {
    if (!mdns_up || clientMode()) return;
    unsigned long now = millis();
    if (now - old_name_checked < 1000) return;
    old_name_checked = now;
    uint32_t ip = ::WiFi.isConnected() ? (uint32_t)::WiFi.localIP() : 0;
    if (ip == old_name_ip) return;
    if (old_name_ip) {
      if (mdns_delegate_hostname_remove(OLD_MDNS_HOST) != ESP_OK) return;   // again in a second
      old_name_ip = 0;
    }
    if (!ip) return;
    mdns_ip_addr_t addr;
    memset(&addr, 0, sizeof(addr));
    addr.addr.type = ESP_IPADDR_TYPE_V4;
    addr.addr.u_addr.ip4.addr = ip;   // IPAddress and lwIP: both network byte order
    addr.next = NULL;
    esp_err_t err = mdns_delegate_hostname_add(OLD_MDNS_HOST, &addr);
    if (err == ESP_OK) {
      old_name_ip = ip;
      old_name_failed_logged = false;
      Serial.printf("mDNS: old name %s.local answered with %s\n", OLD_MDNS_HOST, ::WiFi.localIP().toString().c_str());
    } else if (!old_name_failed_logged) {
      old_name_failed_logged = true;
      Serial.printf("mDNS: old name %s.local not set up (error %d), trying again\n", OLD_MDNS_HOST, (int)err);
    }
  }

  void OTA::setup(Portal* portal) {
    g_portal = portal;
    // mDNS name: comfosense-bridge.local / comfosense-<code>.local (device_name.h)
    mdns_up = MDNS.begin(deviceHostName());
    if (mdns_up) {
      Serial.printf("mDNS: %s\n", deviceMdnsName());
    } else {
      Serial.println("Error setting up MDNS responder!");
    }

    // Setup portal first: header collection, /setup, /api/..., captive answer
    if (g_portal) g_portal->setup(server);

    // Main page with logs and OTA
    server.on("/", HTTP_GET, []() {
      // On the setup Wi-Fi (a foreign name, a phone's probe, or the access
      // point's address without ?log): the setup page
      if (g_portal && g_portal->captiveRedirect()) return;
      server.sendHeader("Connection", "close");
      server.send_P(200, "text/html; charset=utf-8", serverIndex);
    });
    
    // Logs endpoint - returns last N log messages
    // Host checked (portal.h): the log shows Wi-Fi names, addresses and MQTT
    // traffic, a DNS-rebinding page must not read it
    server.on("/logs", HTTP_GET, []() {
      if (g_portal && !g_portal->allow(false)) return;
      String response = "";
      response.reserve(LOG_BUFFER_SIZE * 128);  // Pre-allocate approximate size
      int start = (logCount < LOG_BUFFER_SIZE) ? 0 : logIndex;
      for (int i = 0; i < logCount; i++) {
        int idx = (start + i) % LOG_BUFFER_SIZE;
        response += logBuffer[idx];
        response += "\n";
      }
      server.sendHeader("Cache-Control", "no-store");
      server.send(200, "text/plain; charset=utf-8", response);
    });
    
    // Restart endpoint - soft reset the device, after the answer is out
    // (Portal::loop(), no delay() in a handler)
    server.on("/restart", HTTP_POST, []() {
      if (g_portal && !g_portal->allow(true)) return;
      server.send(200, "text/plain", "Restarting...");
      if (g_portal) g_portal->restartSoon(false);
      else ESP.restart();
    });
    
    /*handling uploading firmware file */
    server.on("/update", HTTP_POST, []() {
      // Refused uploads were not written (upload callback below)
      if (g_portal && !g_portal->allow(true)) return;
      // Restart only after a written and verified image (Update.end() OK);
      // a failed update keeps the running firmware, no restart
      bool ok = update_ok && !update_not_app && !Update.hasError();
      server.sendHeader("Connection", "close");
      server.send(200, "text/plain",
                  ok ? "OK" : (update_not_app ? "FAIL: not an update file" : "FAIL"));
      if (!ok) {
        Serial.println("Update: failed - no restart");
        return;
      }
      if (g_portal) g_portal->restartSoon(false);
      else ESP.restart();
    }, []() {
      HTTPUpload& upload = server.upload();
      if (upload.status == UPLOAD_FILE_START) {
        update_ok = false;
        update_checked = false;
        update_not_app = false;
        // The request headers are read before the body: decide once
        update_refused = g_portal && !g_portal->allowed(true);
        if (update_refused) {
          Serial.println("Update: refused (not from the device's own page)");
          return;
        }
        // One left running by an upload that ended without UPLOAD_FILE_ABORTED
        // would make begin() refuse ("already running")
        if (Update.isRunning()) Update.abort();
        Serial.printf("Update: %s\n", upload.filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) { //start with max available size
          Update.printError(Serial);
        }
      } else if (update_refused) {
        return;   // never began: Update is untouched
      } else if (update_not_app) {
        // Not an application image: nothing of this file is written,
        // Update was aborted at the first chunk
        if (upload.status == UPLOAD_FILE_ABORTED) Serial.println("Update: upload aborted");
        return;
      } else if (upload.status == UPLOAD_FILE_WRITE) {
        // First chunk: an application image? (update_image.h; a factory
        // image starts with the bootloader, the device would not start it).
        // The core's parser calls this with a full buffer (HTTP_UPLOAD_BUFLEN,
        // 1436 bytes) or, for a shorter file, the whole file: a file of 36
        // bytes or more is decided on its first chunk.
        if (!update_checked) {
          update_checked = true;
          if (!updateImageIsApp(upload.buf, upload.currentSize)) {
            update_not_app = true;
            Update.abort();
            Serial.println("Update: not an update file (first bytes are not an application image) - nothing written");
            return;
          }
        }
        /* flashing firmware to ESP*/
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
          Update.printError(Serial);
        }
      } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) { //true to set the size to the current progress
          update_ok = true;
          Serial.printf("Update Success: %u\nRebooting...\n", upload.totalSize);
        } else {
          Update.printError(Serial);
        }
      } else if (upload.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        Serial.println("Update: upload aborted");
      }
    });
    server.begin();
  }

  void OTA::loop() {
    server.handleClient();
    keepOldName();
  }
}