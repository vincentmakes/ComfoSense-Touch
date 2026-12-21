/* ============================================================
   ComfoSense Touch - install page (install/index.html).
   The page as written shows the "not on this page" message. This
   script reads the manifest named by the first <esp-web-install-button>
   (../firmware/manifest.json, written by tools/fetch_firmware.py at
   build time) and then shows one of:
     ready      the two choices (ESP Web Tools), when the browser has
                Web Serial; ESP Web Tools is loaded only then:
                New device (that manifest: the factory image, the board
                is always erased) and Update or repair (the second
                button's manifest, ../firmware/manifest-update.json: the
                installer asks before erasing, the settings are kept);
                the second only when its manifest was read too and has
                the same version;
     no-serial  the sentence about the browser.
   Both manifest addresses are in the HTML only (manifest attribute).
   With the installer loaded, the emoji of its dialog are replaced by
   pictures in the site's look (DIALOG_ICONS, "Dialog pictures").
   With the manifest read, the page counts (see "Install counter"):
   a completed install (kind "install" from New device, "update" from
   Update or repair) and a click on the update file link ("update"), each
   one POST to /api/installed (functions/api/[[path]].js); the counter
   note is shown then.
   Without the manifest (or if it does not parse) nothing changes.
   Only one of the three messages is ever shown.
   ============================================================ */

// Vendored ESP Web Tools (js/vendor/esp-web-tools-<version>/README.txt).
// The folder name carries the version: change it here when updating.
const INSTALLER = './vendor/esp-web-tools-10.5.2/install-button.js';

const UPDATE_FILE = 'comfosense-touch-update.bin';
const VERSION = /^[0-9]+(\.[0-9]+)*$/;

// The ESP Web Tools dialog shows an emoji on its result pages. These are
// laid over with pictures in the site's look (screen cyan and yellow), see
// "Dialog pictures" below. Key = the emoji exactly as the vendored dialog
// has it (the warning sign with its variation selector), value = the
// picture. tools/check_site.py reads this table: keep it on one line.
const DIALOG_ICONS = { '🎉': 'done', '⚠️': 'warn' };

// The label of the dialog's page shown when the installation is complete
// (the same 🎉 is also on "Device connected to the network!", the Improv
// Wi-Fi page this firmware never reaches). tools/check_site.py checks that
// the vendored dialog still has this text.
const INSTALL_COMPLETE = 'Installation complete!';

const DIALOG_PICTURES = {
  done: '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">' +
    '<circle cx="32" cy="32" r="30" fill="#00c6ff"/>' +
    '<path d="M19 33.5l9 9 17-19" fill="none" stroke="#002138" stroke-width="5.5" ' +
    'stroke-linecap="round" stroke-linejoin="round"/></svg>',
  warn: '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">' +
    '<path d="M32 9 L58 54 H6 Z" fill="#ffc802" stroke="#ffc802" stroke-width="7" ' +
    'stroke-linejoin="round"/>' +
    '<path d="M32 25v15" fill="none" stroke="#002138" stroke-width="5.5" ' +
    'stroke-linecap="round"/>' +
    '<circle cx="32" cy="48.5" r="3.3" fill="#002138"/></svg>'
};

/* Install counter. One POST to /api/installed, absolute path (the function
   answers there only). Every failure is swallowed: the counter never
   breaks or slows the install and never writes to the console. Nothing
   about the visitor is sent: the kind and the firmware version only. */
function count(kind, version) {
  try {
    fetch('/api/installed', {
      method: 'POST',
      keepalive: true,
      headers: { 'Content-Type': 'application/json', 'X-Requested-With': 'ComfoSense' },
      body: JSON.stringify({ kind: kind, version: version })
    }).catch(function () {});
  } catch (e) { /* no count */ }
}

let firmwareVersion = null; // the manifest's version, once read

const box = document.getElementById('install-box');
// New device: the first button. Update or repair: the button in
// [data-install-choice="update"], shown only with its manifest read.
const installer = box ? box.querySelector('esp-web-install-button') : null;
const updateChoice = box ? box.querySelector('[data-install-choice="update"]') : null;
const updater = updateChoice ? updateChoice.querySelector('esp-web-install-button') : null;
let updateManifestUrl = null; // its manifest, once read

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

/* Dialog pictures. ESP Web Tools appends its dialog (<ewt-install-dialog>)
   to document.body. Its pages show <ewt-page-message>, whose shadow root has
   <div class="icon">{icon}</div>. For each page message whose icon property
   is a key of DIALOG_ICONS we set data-cs-icon="done|warn" on it; one shared
   style sheet, added to its shadow root, hides the emoji and shows the
   picture in the same 80 px box. Lit can re-use a page message and only
   change the text of its icon: so each page message's own shadow root is
   watched too (characterData). Anything missing or failing:
   nothing happens, the emoji stays. The vendored files are unchanged. */

let iconSheet = null;

function dialogIconSheet() {
  if (iconSheet) return iconSheet;
  let css = ':host([data-cs-icon]) .icon { font-size: 0; line-height: 0; height: 80px; ' +
    'background: center / 64px 64px no-repeat; }\n';
  Object.keys(DIALOG_PICTURES).forEach(function (name) {
    css += ':host([data-cs-icon="' + name + '"]) .icon { background-image: url("data:image/svg+xml,' +
      encodeURIComponent(DIALOG_PICTURES[name]) + '"); }\n';
  });
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(css);
  iconSheet = sheet;
  return sheet;
}

const dialogWatch = new Map(); // dialog -> its observers
// Dialogs that show the "Installation complete!" page now and were counted
// for it. Removed when the dialog shows another page, so a second install
// in the same dialog is counted again.
const countedDialogs = new WeakSet();

function isInstallComplete(message) {
  return message.icon === '🎉' &&
    (message.getAttribute('label') === INSTALL_COMPLETE || message.label === INSTALL_COMPLETE);
}

// Which button opened a dialog: ESP Web Tools gives the dialog the
// button's manifest attribute (manifestPath). Update or repair counts
// "update", anything else "install".
function dialogKind(dialog) {
  try {
    if (updateManifestUrl && typeof dialog.manifestPath === 'string' &&
        new URL(dialog.manifestPath, document.baseURI).href === updateManifestUrl.href) {
      return 'update';
    }
  } catch (e) { /* counted as an install */ }
  return 'install';
}

// One count per "Installation complete!" page shown, however often the
// observers run while it is shown.
function countIfComplete(dialog) {
  let complete = false;
  dialog.shadowRoot.querySelectorAll('ewt-page-message').forEach(function (message) {
    if (isInstallComplete(message)) complete = true;
  });
  if (!complete) {
    countedDialogs.delete(dialog);
  } else if (!countedDialogs.has(dialog)) {
    countedDialogs.add(dialog);
    if (firmwareVersion) count(dialogKind(dialog), firmwareVersion);
  }
}
const seenMessages = new WeakSet();

function markMessage(message) {
  const name = Object.prototype.hasOwnProperty.call(DIALOG_ICONS, message.icon)
    ? DIALOG_ICONS[message.icon] : null;
  if (name) {
    if (message.getAttribute('data-cs-icon') !== name) message.setAttribute('data-cs-icon', name);
  } else if (message.hasAttribute('data-cs-icon')) {
    message.removeAttribute('data-cs-icon');
  }
}

function prepareMessage(dialog, message, observers) {
  if (seenMessages.has(message)) return true;
  const root = message.shadowRoot;
  if (!root || !('adoptedStyleSheets' in root)) return false;
  const sheet = dialogIconSheet();
  if (root.adoptedStyleSheets.indexOf(sheet) < 0) {
    root.adoptedStyleSheets = root.adoptedStyleSheets.concat([sheet]);
  }
  const watch = new MutationObserver(function () {
    try { markMessage(message); } catch (e) { /* keep the emoji */ }
    try { countIfComplete(dialog); } catch (e) { /* no count */ }
  });
  watch.observe(root, { childList: true, subtree: true, characterData: true });
  observers.push(watch);
  seenMessages.add(message);
  return true;
}

function scanDialog(dialog, observers) {
  dialog.shadowRoot.querySelectorAll('ewt-page-message').forEach(function (message) {
    if (prepareMessage(dialog, message, observers)) markMessage(message);
  });
  try { countIfComplete(dialog); } catch (e) { /* no count */ }
}

function watchDialog(dialog) {
  if (dialogWatch.has(dialog)) return;
  const root = dialog.shadowRoot;
  if (!root) {
    // Not upgraded yet: try again once the element is defined.
    customElements.whenDefined('ewt-install-dialog').then(function () {
      try { if (dialog.shadowRoot && dialog.isConnected) watchDialog(dialog); } catch (e) { /* keep the emoji */ }
    });
    return;
  }
  const observers = [];
  const watch = new MutationObserver(function () {
    try { scanDialog(dialog, observers); } catch (e) { /* keep the emoji */ }
  });
  watch.observe(root, { childList: true, subtree: true });
  observers.push(watch);
  dialogWatch.set(dialog, observers);
  scanDialog(dialog, observers);
}

function forgetDialog(dialog) {
  const observers = dialogWatch.get(dialog);
  if (!observers) return;
  observers.forEach(function (watch) { watch.disconnect(); });
  dialogWatch.delete(dialog);
}

function watchDialogs() {
  if (typeof MutationObserver !== 'function' || typeof CSSStyleSheet !== 'function' ||
      !('replaceSync' in CSSStyleSheet.prototype)) return;
  dialogIconSheet();
  const isDialog = function (node) {
    return node.nodeType === 1 && node.localName === 'ewt-install-dialog';
  };
  new MutationObserver(function (changes) {
    changes.forEach(function (change) {
      change.addedNodes.forEach(function (node) {
        try { if (isDialog(node)) watchDialog(node); } catch (e) { /* keep the emoji */ }
      });
      change.removedNodes.forEach(function (node) {
        try { if (isDialog(node) && !node.isConnected) forgetDialog(node); } catch (e) { /* ignore */ }
      });
    });
  }).observe(document.body, { childList: true });
  document.body.querySelectorAll('ewt-install-dialog').forEach(function (dialog) {
    try { watchDialog(dialog); } catch (e) { /* keep the emoji */ }
  });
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
  firmwareVersion = manifest.version;
  const updateLink = document.getElementById('update-link');
  if (updateLink) {
    updateLink.addEventListener('click', function () { count('update', manifest.version); });
  }
  const countNote = document.getElementById('count-note');
  if (countNote) countNote.hidden = false;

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
  if (installer.hasAttribute('install-unsupported')) {
    show('no-serial');
    return;
  }
  try {
    watchDialogs();
  } catch (e) {
    // no pictures: the dialog keeps its emoji
  }
  await showUpdateChoice(manifest.version);
  show('ready');
}

// Update or repair: shown when its manifest can be read and has the same
// version; otherwise only New device shows (as before this choice).
async function showUpdateChoice(version) {
  if (!updateChoice || !updater) return;
  try {
    const url = new URL(updater.getAttribute('manifest'), document.baseURI);
    const manifest = await readManifest(url);
    if (manifest.version !== version) return;
    updateManifestUrl = url;
  } catch (e) {
    return;
  }
  updateChoice.hidden = false;
  // "Over USB" in the update section: straight to this choice
  document.querySelectorAll('a[href="#install"][data-usb-update]').forEach(function (link) {
    link.setAttribute('href', '#update-usb');
  });
}

start();
