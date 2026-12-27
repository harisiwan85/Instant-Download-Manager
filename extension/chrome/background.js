const HOST = 'com.instantdownloadmanager.host';

const tabMedia = new Map();

function cleanMediaUrl(u) {
  try {
    const url = new URL(u);
    if (/(^|\.)googlevideo\.com$/i.test(url.hostname)) {
      url.searchParams.delete('range');
      url.searchParams.delete('rn');
      url.searchParams.delete('rbuf');
      return url.toString();
    }
  } catch (e) {}
  return u;
}

function rememberMedia(tabId, url) {
  if (tabId == null || tabId < 0) return;
  if (!/^https?:/i.test(url)) return;
  tabMedia.set(tabId, { url: cleanMediaUrl(url), ts: Date.now() });
}

chrome.webRequest.onHeadersReceived.addListener((d) => {
  if (d.tabId < 0) return;
  const h = d.responseHeaders || [];
  let ct = '';
  for (const x of h) if ((x.name || '').toLowerCase() === 'content-type') ct = x.value || '';
  if (/^(video|audio)\//i.test((ct || '').trim())) rememberMedia(d.tabId, d.url);
}, { urls: ['<all_urls>'] }, ['responseHeaders']);

chrome.webRequest.onBeforeRequest.addListener((d) => {
  if (d.tabId < 0) return;
  if (d.type !== 'media' && d.type !== 'xmlhttprequest' && d.type !== 'other') return;
  const u = d.url || '';
  if (/(^|\.)googlevideo\.com\//i.test(u) || /(^|\.)fbcdn\.net\//i.test(u) || /(^|\.)video\.twimg\.com\//i.test(u)) {
    rememberMedia(d.tabId, u);
  }
}, { urls: ['<all_urls>'] });

chrome.tabs.onRemoved.addListener((id) => tabMedia.delete(id));
chrome.tabs.onUpdated.addListener((id, info) => { if (info.status === 'loading') tabMedia.delete(id); });

function askTabResolve(tabId) {
  return new Promise((resolve) => {
    if (tabId == null || tabId < 0) { resolve(null); return; }
    try {
      chrome.tabs.sendMessage(tabId, { action: 'resolveYoutube' }, (resp) => {
        if (chrome.runtime.lastError) { resolve(null); return; }
        resolve(resp && resp.ok && resp.url ? resp : null);
      });
    } catch (e) { resolve(null); }
  });
}

function isYouTubeMedia(url, referrer) {
  if (/googlevideo\.com\//i.test(url || '')) return true;
  if (/^blob:/i.test(url || '')) return true;
  return /(^|\.)youtube\.com\//i.test(referrer || '');
}

function sendNative(msg) {
  return new Promise((resolve) => {
    try {
      chrome.runtime.sendNativeMessage(HOST, msg, (resp) => {
        if (chrome.runtime.lastError) resolve({ ok: false, error: chrome.runtime.lastError.message });
        else resolve(resp || { ok: false });
      });
    } catch (e) {
      resolve({ ok: false, error: String(e) });
    }
  });
}

async function getSettings() {
  return chrome.storage.local.get({ enabled: true, bypassKey: 'Alt', captureOpened: false, excluded: '' });
}

function isExcluded(url, excluded, ext) {
  if (!excluded) return false;
  const list = excluded.split(/[\s,]+/).map((x) => x.replace(/^\./, '').toLowerCase()).filter(Boolean);
  if (ext && list.includes(String(ext).toLowerCase())) return true;
  let path = url;
  try { path = new URL(url).pathname; } catch (e) {}
  const uext = (path.split('.').pop() || '').toLowerCase();
  return list.includes(uext);
}

function extFromName(name) {
  if (!name) return '';
  let base = String(name).split(/[\\/]/).pop() || '';
  base = base.split(/[?#]/)[0];
  const dot = base.lastIndexOf('.');
  if (dot <= 0 || dot === base.length - 1) return '';
  return base.slice(dot + 1).toLowerCase();
}

const TLD_LIKE = new Set(('com net org edu gov mil int info biz name pro app dev io co ai id web site online store shop tech cloud xyz me tv us uk ca au de fr jp cn in sg my ru br nl eu asia mobi travel news blog page live link email design space world today life group team digital studio agency software systems solutions network media health finance money market watch video music photo host hosting domain website click wiki work zone top vip club art run chat fun help lol icu buzz monster quest rest cam win bid loan date review trade science party racing cricket fyi one two plus moe best new now so ee to cc').split(' '));

function extFromUrl(url, allowTld) {
  try {
    const u = new URL(url);
    if (!/^https?:$/i.test(u.protocol)) return '';
    const e = extFromName(u.pathname);
    if (!allowTld && TLD_LIKE.has(e)) return '';
    return e;
  } catch (e) { return ''; }
}

const MIME_EXT = {
  'application/pdf': 'pdf',
  'application/epub+zip': 'epub',
  'application/x-mobipocket-ebook': 'mobi',
  'application/zip': 'zip',
  'application/x-zip-compressed': 'zip',
  'application/x-rar-compressed': 'rar',
  'application/vnd.rar': 'rar',
  'application/x-7z-compressed': '7z',
  'application/x-tar': 'tar',
  'application/gzip': 'gz',
  'application/x-gzip': 'gz',
  'application/x-bzip2': 'bz2',
  'application/x-xz': 'xz',
  'application/zstd': 'zst',
  'application/vnd.ms-cab-compressed': 'cab',
  'application/x-iso9660-image': 'iso',
  'application/msword': 'doc',
  'application/vnd.openxmlformats-officedocument.wordprocessingml.document': 'docx',
  'application/vnd.ms-excel': 'xls',
  'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet': 'xlsx',
  'application/vnd.ms-powerpoint': 'ppt',
  'application/vnd.openxmlformats-officedocument.presentationml.presentation': 'pptx',
  'application/rtf': 'rtf',
  'text/rtf': 'rtf',
  'application/vnd.oasis.opendocument.text': 'odt',
  'application/vnd.oasis.opendocument.spreadsheet': 'ods',
  'application/vnd.oasis.opendocument.presentation': 'odp',
  'text/csv': 'csv',
  'text/plain': 'txt',
  'text/markdown': 'md',
  'application/json': 'json',
  'application/xml': 'xml',
  'text/xml': 'xml',
  'application/x-msdownload': 'exe',
  'application/vnd.microsoft.portable-executable': 'exe',
  'application/x-msi': 'msi',
  'application/vnd.android.package-archive': 'apk',
  'application/java-archive': 'jar',
  'application/x-debian-package': 'deb',
  'application/x-rpm': 'rpm',
  'application/x-apple-diskimage': 'dmg',
  'application/x-bittorrent': 'torrent',
  'audio/mpeg': 'mp3',
  'audio/mp3': 'mp3',
  'audio/wav': 'wav',
  'audio/x-wav': 'wav',
  'audio/flac': 'flac',
  'audio/x-flac': 'flac',
  'audio/aac': 'aac',
  'audio/ogg': 'ogg',
  'audio/webm': 'webm',
  'audio/mp4': 'm4a',
  'audio/x-m4a': 'm4a',
  'audio/opus': 'opus',
  'audio/midi': 'mid',
  'audio/x-midi': 'mid',
  'audio/aiff': 'aiff',
  'video/mp4': 'mp4',
  'video/x-matroska': 'mkv',
  'video/x-msvideo': 'avi',
  'video/quicktime': 'mov',
  'video/x-ms-wmv': 'wmv',
  'video/x-flv': 'flv',
  'video/webm': 'webm',
  'video/x-m4v': 'm4v',
  'video/mpeg': 'mpeg',
  'video/3gpp': '3gp',
  'video/mp2t': 'ts',
};

function extFromMime(mime) {
  if (!mime) return '';
  const m = String(mime).split(';')[0].trim().toLowerCase();
  if (MIME_EXT[m]) return MIME_EXT[m];
  if (m === 'application/octet-stream') return '';
  const sub = m.split('/')[1] || '';
  if (/^(video|audio)\//.test(m) && sub) return sub.replace(/^x-/, '');
  return '';
}

let rulesCache = { ts: 0, set: null };

async function getAllowedTypes() {
  const now = Date.now();
  if (rulesCache.set && now - rulesCache.ts < 1000) return rulesCache.set;
  const resp = await sendNative({ action: 'rules' });
  if (!resp || !resp.ok) { rulesCache = { ts: 0, set: null }; return null; }
  const set = new Set();
  for (const t of String(resp.types || '').split(/[\s,]+/)) {
    const e = t.replace(/^\./, '').toLowerCase().trim();
    if (e) set.add(e);
  }
  rulesCache = { ts: now, set };
  return set;
}

async function isTypeAllowed(ext) {
  if (!ext) return false;
  const allowed = await getAllowedTypes();
  if (!allowed) return false;
  return allowed.has(ext);
}

chrome.runtime.onInstalled.addListener(() => {
  chrome.contextMenus.removeAll(() => {
    chrome.contextMenus.create({
      id: 'idm-download-link',
      title: 'Download with Instant Download Manager',
      contexts: ['link'],
    });
    chrome.contextMenus.create({
      id: 'idm-download-media',
      title: 'Download with Instant Download Manager',
      contexts: ['video', 'audio', 'image'],
    });
  });
});

chrome.contextMenus.onClicked.addListener(async (info, tab) => {
  let url = info.linkUrl || info.srcUrl || info.pageUrl;
  if (!url) return;
  let filename = '';
  if (tab && tab.id != null && isYouTubeMedia(url, tab.url)) {
    const yt = await askTabResolve(tab.id);
    if (yt) { url = yt.url; filename = yt.filename || ''; }
  }
  const resp = await sendNative({ action: 'download', url, referrer: (tab && tab.url) || '', filename });
  if (resp && resp.ok) {
    chrome.action.setBadgeBackgroundColor({ color: '#1a7f37' });
    chrome.action.setBadgeText({ text: 'OK' });
    setTimeout(() => chrome.action.setBadgeText({ text: '' }), 2500);
  }
});

const handledIds = new Map();

function markHandled(id) {
  handledIds.set(id, Date.now());
  if (handledIds.size > 500) {
    const cutoff = Date.now() - 60000;
    for (const [k, ts] of handledIds) if (ts < cutoff) handledIds.delete(k);
  }
}

function baseName(name) {
  if (!name) return '';
  const s = String(name);
  const i = Math.max(s.lastIndexOf('/'), s.lastIndexOf('\\'));
  return i >= 0 ? s.slice(i + 1) : s;
}

function itemExt(item) {
  return extFromName(item.filename) || extFromUrl(item.url, true) || extFromMime(item.mime);
}

async function captureDownload(item, name, suggest) {
  if (handledIds.has(item.id)) { if (suggest) { try { suggest(); } catch (e) {} } return; }
  markHandled(item.id);
  try { await chrome.downloads.cancel(item.id); } catch (e) {}
  if (suggest) { try { suggest(); } catch (e) {} }
  const resp = await sendNative({ action: 'download', url: item.url, referrer: item.referrer || '', filename: name || '' });
  if (resp && resp.ok) {
    try { await chrome.downloads.erase({ id: item.id }); } catch (e) {}
    chrome.action.setBadgeBackgroundColor({ color: '#1a7f37' });
    chrome.action.setBadgeText({ text: 'OK' });
    setTimeout(() => chrome.action.setBadgeText({ text: '' }), 2500);
  } else {
    try { chrome.downloads.download({ url: item.url, filename: baseName(item.filename) || undefined }); } catch (e) {}
  }
}

chrome.downloads.onCreated.addListener(async (item) => {
  const s = await getSettings();
  if (!s.enabled) return;
  if (!item.url || !/^https?:/i.test(item.url)) return;
  if (item.byExtensionId === chrome.runtime.id) return;
  const ext = itemExt(item);
  if (isExcluded(item.url, s.excluded, ext)) return;
  if (!ext) return;
  if (!(await isTypeAllowed(ext))) return;
  await captureDownload(item, extFromName(item.filename) ? baseName(item.filename) : '');
});

chrome.downloads.onDeterminingFilename.addListener((item, suggest) => {
  if (handledIds.has(item.id)) { suggest(); return; }
  if (!item.url || !/^https?:/i.test(item.url)) { suggest(); return; }
  if (item.byExtensionId === chrome.runtime.id) { suggest(); return; }
  const ext = itemExt(item);
  if (!ext) { suggest(); return; }
  (async () => {
    const s = await getSettings();
    if (!s.enabled || isExcluded(item.url, s.excluded, ext)) { suggest(); return; }
    if (!(await isTypeAllowed(ext))) { suggest(); return; }
    const name = extFromName(item.filename) ? baseName(item.filename) : '';
    await captureDownload(item, name, suggest);
  })();
  return true;
});

chrome.runtime.onMessage.addListener((msg, sender, sendResponse) => {
  if (msg && msg.action === 'ping') {
    sendNative({ action: 'ping' }).then(sendResponse);
    return true;
  }
  if (msg && msg.action === 'rules') {
    getAllowedTypes().then((set) => {
      if (!set) { sendResponse({ ok: false }); return; }
      sendResponse({ ok: true, types: Array.from(set).join(',') });
    });
    return true;
  }
  if (msg && msg.action === 'download') {
    (async () => {
      let url = msg.url || '';
      let filename = msg.filename || '';
      const tabId = sender && sender.tab ? sender.tab.id : -1;
      if (!filename && isYouTubeMedia(url, msg.referrer || '')) {
        const yt = await askTabResolve(tabId);
        if (yt) { url = yt.url; filename = yt.filename || ''; }
      }
      if (msg.fromMedia) {
        const ext = extFromName(filename) || extFromUrl(url);
        if (ext && !(await isTypeAllowed(ext))) { sendResponse({ ok: false, error: 'File type not enabled' }); return; }
      }
      const resp = await sendNative({ action: 'download', url, referrer: msg.referrer || '', filename });
      sendResponse(resp);
    })();
    return true;
  }
  if (msg && msg.action === 'diag') {
    sendNative({ action: 'diag', data: JSON.stringify(msg.data || {}) }).then(sendResponse);
    return true;
  }
  if (msg && msg.action === 'getMedia') {
    (async () => {
      const tabId = sender && sender.tab ? sender.tab.id : -1;
      const yt = await askTabResolve(tabId);
      if (yt) { sendResponse({ ok: true, url: yt.url, filename: yt.filename || '' }); return; }
      const m = tabMedia.get(tabId);
      sendResponse(m ? { ok: true, url: m.url } : { ok: false });
    })();
    return true;
  }
  return false;
});
