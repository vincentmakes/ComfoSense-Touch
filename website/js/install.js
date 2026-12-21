/* ============================================================
   ComfoSense Touch - install page (install/index.html).
   The page as written shows the "not on this page" message. This
   script reads the manifest named by <esp-web-install-button>
   (../firmware/manifest.json, written by tools/fetch_firmware.py at
   build time) and then shows one of:
     ready      the install button (ESP Web Tools), when the browser
                has Web Serial; ESP Web Tools is loaded only then;
     no-serial  the sentence about the browser.
   Without the manifest (or if it does not parse) nothing changes.
   Only one of the three messages is ever shown.
   ============================================================ */

// Vendored ESP Web Tools (js/vendor/esp-web-tools-<version>/README.txt).
// The folder name carries the version: change it here when updating.
const INSTALLER = './vendor/esp-web-tools-10.5.2/install-button.js';

const UPDATE_FILE = 'comfosense-touch-update.bin';
const VERSION = /^[0-9]+(\.[0-9]+)*$/;

const box = document.getElementById('install-box');
const installer = box ? box.querySelector('esp-web-install-button') : null;

function show(state) {
  box.querySelectorAll('[data-install-state]').forEach(function (el) {
    el.hidden = el.getAttribute('data-install-state') !== state;
  });
}

async function readManifest(url) {
  const answer = await fetch(url);
  if (!answer.ok) throw new Error('HTTP ' + answer.status);
  const manifest = await answer.json();
  if (!manifest || typeof manifest.version !== 'string' || !VERSION.test(manifest.version)) {
    throw new Error('no version');
  }
  return manifest;
}

// The update file sits next to the manifest: link to it with its version.
function showUpdateLink(manifestUrl, version) {
  const link = document.getElementById('update-link');
  if (!link) return;
  const arrow = link.querySelector('svg');
  link.href = new URL(UPDATE_FILE, manifestUrl).href;
  link.setAttribute('download', UPDATE_FILE);
  link.removeAttribute('target');
  link.removeAttribute('rel');
  link.textContent = UPDATE_FILE + ' (' + version + ') ';
  if (arrow) link.appendChild(arrow);
}

async function start() {
  if (!box || !installer) return;
  const manifestUrl = new URL(installer.getAttribute('manifest'), document.baseURI);

  let manifest;
  try {
    manifest = await readManifest(manifestUrl);
  } catch (e) {
    return; // no firmware on the site: the page stays as written
  }

  box.querySelectorAll('[data-install-version]').forEach(function (el) {
    el.textContent = manifest.version;
  });
  showUpdateLink(manifestUrl, manifest.version);

  // Web Serial exists only in a secure context (HTTPS or localhost).
  if (!('serial' in navigator) || !window.isSecureContext) {
    show('no-serial');
    return;
  }

  try {
    await import(INSTALLER);
    await customElements.whenDefined('esp-web-install-button');
  } catch (e) {
    return; // installer did not load: keep the manual way
  }
  // ESP Web Tools marks the element when it cannot work in this browser;
  // its own messages are kept out by the empty slots in the page.
  show(installer.hasAttribute('install-unsupported') ? 'no-serial' : 'ready');
}

start();
