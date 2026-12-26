const enabledEl = document.getElementById('enabled');
const mediaPanelEl = document.getElementById('mediaPanel');
const bypassEl = document.getElementById('bypass');
const excludedEl = document.getElementById('excluded');
const savedEl = document.getElementById('saved');
const testResult = document.getElementById('testResult');

chrome.storage.local.get({ enabled: true, mediaPanel: true, bypassKey: 'Alt', excluded: '' }).then((s) => {
  enabledEl.checked = s.enabled;
  mediaPanelEl.checked = s.mediaPanel;
  bypassEl.value = s.bypassKey;
  excludedEl.value = s.excluded;
});

document.getElementById('save').addEventListener('click', async () => {
  await chrome.storage.local.set({
    enabled: enabledEl.checked,
    mediaPanel: mediaPanelEl.checked,
    bypassKey: bypassEl.value,
    excluded: excludedEl.value,
  });
  savedEl.textContent = 'Saved';
  setTimeout(() => { savedEl.textContent = ''; }, 2000);
});

document.getElementById('test').addEventListener('click', () => {
  testResult.textContent = 'Checking...';
  chrome.runtime.sendMessage({ action: 'ping' }, (resp) => {
    testResult.textContent = resp && resp.ok ? 'Connected to Instant Download Manager' : 'Not connected - run InstantDownloadManagerHost.exe --register';
  });
});
