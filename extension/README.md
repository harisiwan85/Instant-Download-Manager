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

- Downloads started in the browser (`chrome.downloads.onCreated`) are cancelled there and
  handed to Instant Download Manager, which opens its Add URL dialog with the address filled
  in (or starts the download when the app is already running).
- Right-click a link, video, audio or image: **Download with Instant Download Manager**.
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
