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
 */

static const char serverIndex[] PROGMEM =
"<!DOCTYPE html><html><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>ComfoSense - web log and firmware update</title>"
"<style>"
"body { font-family: Arial; margin: 20px; }"
"#logs { background: #000; color: #0f0; padding: 10px; height: 400px; overflow-y: scroll; font-family: monospace; font-size: 12px; white-space: pre-wrap; word-break: break-all; }"
"button { margin: 10px 5px; padding: 10px 20px; font-size: 14px; }"
".restart-btn { background-color: #ff6b6b; color: white; border: none; cursor: pointer; }"
".restart-btn:hover { background-color: #ff5252; }"
"</style></head><body>"
"<h1>ComfoAir ESP32 - OTA Update & Debug</h1>"
"<p id='who' style='color:#555'></p>"
"<p><a href='/setup'>Settings (setup page)</a></p>"
"<h2>Serial Logs (Last 300 messages)</h2>"
"<div id='logs'>Loading logs...</div>"
"<button onclick='refreshLogs()'>Refresh Logs</button>"
"<button onclick='clearLogs()'>Clear Display</button>"
"<button onclick='autoRefresh()' id='autoBtn'>Auto-Refresh: OFF</button>"
"<button class='restart-btn' onclick='restartDevice()'>Restart Device</button>"
"<h2>Firmware Update</h2>"
"<p><a href='/setup#sec-fw'>Update with one press (setup page)</a></p>"
"<form method='POST' action='#' enctype='multipart/form-data' id='upload_form'>"
"<input type='file' name='update'>"
"<input type='submit' value='Update Firmware'>"
"</form>"
"<div id='prg'>progress: 0%</div>"
"<script>"
"var autoRefreshInterval = null;"
"var logs = document.getElementById('logs');"
"var HDR = {'X-Requested-With': 'ComfoSense'};"
"function refreshLogs() {"
"  fetch('/logs', {cache: 'no-store'}).then(function(r) { return r.text(); }).then(function(t) {"
"    logs.textContent = t;"
"    logs.scrollTop = logs.scrollHeight;"
"  }).catch(function() {});"
"}"
"function clearLogs() { logs.textContent = ''; }"
"function autoRefresh() {"
"  var b = document.getElementById('autoBtn');"
"  if (autoRefreshInterval) {"
"    clearInterval(autoRefreshInterval);"
"    autoRefreshInterval = null;"
"    b.textContent = 'Auto-Refresh: OFF';"
"  } else {"
"    autoRefreshInterval = setInterval(refreshLogs, 1000);"
"    b.textContent = 'Auto-Refresh: ON';"
"    refreshLogs();"
"  }"
"}"
"function restartDevice() {"
"  if (confirm('Are you sure you want to restart the device?')) {"
"    fetch('/restart', {method: 'POST', headers: HDR}).then(function(r) {"
"      if (!r.ok) { alert('The device refused the restart (' + r.status + ').'); return; }"
"      alert('Device is restarting... Page will reload in 10 seconds.');"
"      setTimeout(function() { location.reload(); }, 10000);"
"    }).catch(function() { alert('No answer from the device.'); });"
"  }"
"}"
"refreshLogs();"
// Which device this is (several on one network: bridge, remote clients)
"fetch('/api/state', {cache: 'no-store'}).then(function(r) { return r.json(); }).then(function(s) {"
"  var c = s.c || {}, parts = [c.mode === 'client' ? 'Remote client' : 'Bridge'];"
"  if (c.name) parts.push(c.name);"
"  if (s.host) parts.push(s.host);"
"  document.getElementById('who').textContent = parts.join(' \u00b7 ');"
"  if (c.name) document.title = c.name + ' - ' + document.title;"
"}).catch(function() {});"
"document.getElementById('upload_form').addEventListener('submit', function(e) {"
"  e.preventDefault();"
"  var prg = document.getElementById('prg');"
"  var xhr = new XMLHttpRequest();"
"  xhr.open('POST', '/update');"
"  xhr.setRequestHeader('X-Requested-With', 'ComfoSense');"
"  xhr.upload.addEventListener('progress', function(evt) {"
"    if (evt.lengthComputable) prg.textContent = 'progress: ' + Math.round(evt.loaded / evt.total * 100) + '%';"
"  });"
"  xhr.onload = function() {"
"    var t = xhr.responseText;"
"    if (xhr.status !== 200) prg.textContent = 'refused (' + xhr.status + ')';"
"    else if (t === 'OK') prg.textContent = 'progress: 100% - OK, restarting';"
"    else if (t === 'FAIL: not an update file') prg.textContent = 'This is not an update file. Use the file ending in -update.bin.';"
"    else prg.textContent = 'update failed (the device keeps the firmware it has)';"
"  };"
"  xhr.onerror = function() { prg.textContent = 'upload failed'; };"
"  xhr.send(new FormData(this));"
"});"
"</script>"
// Owner's rule: this credit line is never removed (CLAUDE.md, scripts/ci/repo_checks.sh)
"<p style='font-size:12px;color:#666'>ComfoSense Touch &middot; Vincent Verdet &middot; "
"<a href='https://comfosense-touch.verdet.me' target='_blank' rel='noopener'>comfosense-touch.verdet.me</a></p>"
"</body></html>";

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