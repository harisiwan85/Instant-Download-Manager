const HOST = 'com.instantdownloadmanager.host';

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
  return false;
});
