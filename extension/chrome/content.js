const DOWNLOAD_EXTS = new Set((
  'zip rar 7z tar gz bz2 xz iso img dmg exe msi msix apk deb rpm appimage ' +
  'pdf doc docx xls xlsx ppt pptx odt ods odp rtf txt csv epub mobi ' +
  'mp3 wav flac aac ogg m4a wma mp4 mkv avi mov wmv flv webm m4v mpg mpeg 3gp ts ' +
  'jpg jpeg png gif bmp webp svg tif tiff psd ai eps ' +
  'torrent bin dat cab msu jar war nupkg whl crx xpi'
).split(' '));

let enabled = true;
let bypassKey = 'Alt';
let excluded = '';
let deleteHeld = false;

function loadSettings() {
  try {
    chrome.storage.local.get({ enabled: true, bypassKey: 'Alt', excluded: '' }, (s) => {
      enabled = s.enabled !== false;
      bypassKey = s.bypassKey || 'Alt';
      excluded = s.excluded || '';
    });
  } catch (e) {}
}
loadSettings();
try { chrome.storage.onChanged.addListener(loadSettings); } catch (e) {}

document.addEventListener('keydown', (e) => { if (e.key === 'Delete') deleteHeld = true; }, true);
document.addEventListener('keyup', (e) => { if (e.key === 'Delete') deleteHeld = false; }, true);

function bypassed(e) {
  if (bypassKey === 'Alt' && e.altKey) return true;
  if (bypassKey === 'Ctrl' && e.ctrlKey) return true;
  if (bypassKey === 'Shift' && e.shiftKey) return true;
  if (bypassKey === 'Delete' && deleteHeld) return true;
  return false;
}

function isExcluded(ext) {
  if (!excluded) return false;
  return excluded.split(/[\s,]+/).map((x) => x.replace(/^\./, '').toLowerCase()).filter(Boolean).includes(ext);
}

document.addEventListener('click', (e) => {
  if (!enabled || e.defaultPrevented || e.button !== 0 || e.ctrlKey || e.shiftKey || e.altKey || e.metaKey) return;
  if (bypassed(e)) return;
  const a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
  if (!a) return;
  const href = a.href;
  if (!/^https?:/i.test(href)) return;
  let ext = '';
  try { ext = (new URL(href).pathname.split('.').pop() || '').toLowerCase(); } catch (err) { return; }
  const hasDownload = a.hasAttribute('download');
  if (!hasDownload && !DOWNLOAD_EXTS.has(ext)) return;
  if (ext && isExcluded(ext)) return;
  e.preventDefault();
  e.stopPropagation();
  chrome.runtime.sendMessage({ action: 'download', url: href, referrer: location.href });
}, true);
