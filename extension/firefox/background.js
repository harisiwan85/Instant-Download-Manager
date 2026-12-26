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

function isExcluded(url, excluded) {
  if (!excluded) return false;
  let path = url;
  try { path = new URL(url).pathname; } catch (e) {}
  const ext = (path.split('.').pop() || '').toLowerCase();
  return excluded.split(/[\s,]+/).map((x) => x.replace(/^\./, '').toLowerCase()).filter(Boolean).includes(ext);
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
  try {
    chrome.tabs.query({ url: ['*://*.youtube.com/*', '*://youtu.be/*'] }, (tabs) => {
      for (const t of tabs || []) {
        if (t && t.id != null) { try { chrome.tabs.reload(t.id); } catch (e) {} }
      }
    });
  } catch (e) {}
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

chrome.downloads.onCreated.addListener(async (item) => {
  const s = await getSettings();
  if (!s.enabled) return;
  if (!item.url || !/^https?:/i.test(item.url)) return;
  if (item.byExtensionId === chrome.runtime.id) return;
  if (isExcluded(item.url, s.excluded)) return;
  try { await chrome.downloads.cancel(item.id); } catch (e) {}
  const resp = await sendNative({ action: 'download', url: item.url, referrer: item.referrer || '', filename: item.filename || '' });
  if (resp && resp.ok) {
    try { await chrome.downloads.erase({ id: item.id }); } catch (e) {}
    chrome.action.setBadgeBackgroundColor({ color: '#1a7f37' });
    chrome.action.setBadgeText({ text: 'OK' });
    setTimeout(() => chrome.action.setBadgeText({ text: '' }), 2500);
  } else {
    try { chrome.downloads.download({ url: item.url, filename: item.filename || undefined }); } catch (e) {}
  }
});

chrome.runtime.onMessage.addListener((msg, sender, sendResponse) => {
  if (msg && msg.action === 'ping') {
    sendNative({ action: 'ping' }).then(sendResponse);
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
      const resp = await sendNative({ action: 'download', url, referrer: msg.referrer || '', filename });
      sendResponse(resp);
    })();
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
