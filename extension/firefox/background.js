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
});

chrome.contextMenus.onClicked.addListener(async (info, tab) => {
  const url = info.linkUrl || info.srcUrl || info.pageUrl;
  if (!url) return;
  const resp = await sendNative({ action: 'download', url, referrer: (tab && tab.url) || '' });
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
    sendNative({ action: 'download', url: msg.url, referrer: msg.referrer || '' }).then(sendResponse);
    return true;
  }
  if (msg && msg.action === 'getMedia') {
    const tabId = sender && sender.tab ? sender.tab.id : -1;
    const m = tabMedia.get(tabId);
    sendResponse(m ? { ok: true, url: m.url } : { ok: false });
    return false;
  }
  return false;
});
