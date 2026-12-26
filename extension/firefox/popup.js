const dot = document.getElementById('dot');
const statusEl = document.getElementById('status');
const enabledEl = document.getElementById('enabled');
const hint = document.getElementById('hint');

chrome.storage.local.get({ enabled: true }).then((s) => { enabledEl.checked = s.enabled; });

enabledEl.addEventListener('change', () => {
  chrome.storage.local.set({ enabled: enabledEl.checked });
});

chrome.runtime.sendMessage({ action: 'ping' }, (resp) => {
  if (resp && resp.ok) {
    dot.className = 'dot ok';
    statusEl.textContent = 'Connected to Instant Download Manager';
  } else {
    dot.className = 'dot bad';
    statusEl.textContent = 'Not connected';
    hint.textContent = 'Run InstantDownloadManagerHost.exe --register, then reload the extension.';
  }
});

document.getElementById('dl').addEventListener('click', async () => {
  const [tab] = await chrome.tabs.query({ active: true, currentWindow: true });
  if (!tab || !tab.url) return;
  chrome.runtime.sendMessage({ action: 'download', url: tab.url, referrer: '' }, (resp) => {
    if (resp && resp.ok) statusEl.textContent = 'Sent to Instant Download Manager';
    else statusEl.textContent = 'Could not reach Instant Download Manager';
  });
});

document.getElementById('opts').addEventListener('click', (e) => {
  e.preventDefault();
  chrome.runtime.openOptionsPage();
});
