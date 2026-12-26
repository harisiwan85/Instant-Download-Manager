# Instant Download Manager - Chrome extension

This folder holds the Chrome (Manifest V3) extension that hands downloads started in the
browser to Instant Download Manager.

## Install

1. Register the native messaging host (once):

   ```
   build\InstantDownloadManagerHost.exe --register
   ```

   This writes `%APPDATA%\InstantDownloadManager\nmhost\com.instantdownloadmanager.host.json`
   and the registry entries Chrome, Edge, Brave and Chromium read.

2. Open `chrome://extensions`, turn on **Developer mode**, click **Load unpacked** and pick
   this `extension/chrome` folder.

3. Open the extension's popup: it should say **Connected to Instant Download Manager**.

## What it does

- Download links are intercepted before the browser starts downloading them (a content
  script cancels clicks on links to downloadable files and on `download` links), so the
  browser's own download manager never shows them. Downloads that still reach
  `chrome.downloads.onCreated` (for example `Content-Disposition` responses) are cancelled
  immediately and handed over as well.
- Instant Download Manager shows only its Add URL dialog on top of other windows (the main
  window stays hidden in the tray), with the address filled in; the progress window and the
  Download complete window appear on their own without opening the main window.
- Right-click a link, video, audio or image: **Download with Instant Download Manager**.
- Videos and audio on pages get a small **Download video** / **Download audio** button over
  their top-right corner when you hover them (including inside iframes); clicking it hands the
  media URL to Instant Download Manager. Can be turned off in the extension options
  (**Show a download button over videos and audio**).
- The popup has a **Download this tab's address** button and a capture on/off switch.
- Options: capture on/off, the key to hold to let the browser download (Alt/Ctrl/Shift/Delete),
  and file types the browser keeps (for example `exe msi`).

## Files

- `manifest.json` - extension manifest (includes the public key that fixes the extension ID
  `ljjkpaalcgingaojgedpfmoacaljifgc`, which the host manifest allows).
- `background.js` - download interception, context menu, native messaging.
- `popup.html` / `popup.js` - toolbar popup.
- `options.html` / `options.js` - extension options.
- `icons/` - toolbar and store icons.

## Uninstall the host

```
build\InstantDownloadManagerHost.exe --unregister
```
