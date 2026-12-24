---
title: Drive Writer
description: Write system images to USB drives and memory cards.
---

## Write an image

1. Choose an `.iso` or `.img` file, or drop it on the window. Images compressed with xz, gzip or Zstandard work as they are. Extract ZIP and bzip2 archives first.
2. Select one or more drives.
3. Choose **Write to Drive** and confirm.

> Writing erases everything on the selected drives. Check their name and size before you confirm.

With **Several Drives** you can write them **At Once** or **One by One**.

## Check the image

Websites publish a checksum next to their images. Paste it, or choose the SHA256SUMS file, and choose **Check Now**. If the values differ, download the image again.

**Check the Drive After Writing** reads everything back and compares it with the image. It takes longer and finds faulty drives.

## Use the drive for files again

A drive with an image on it looks small or empty. Choose **Restore a Drive**, pick a format and a name, and choose **Format**.
