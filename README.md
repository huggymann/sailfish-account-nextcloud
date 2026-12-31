# Sailfish Account NextCloud with camera upload

> **Unofficial build.** This fork adds automatic upload of camera photos and videos to the
> Nextcloud account of Sailfish OS. The feature is meant for
> [the original repository](https://github.com/sailfishos/sailfish-account-nextcloud), see
> [issue #7](https://github.com/sailfishos/sailfish-account-nextcloud/issues/7). Until it is part of
> Sailfish OS, you can install it from here. Jolla does not support these packages.

## Installing

The packages are built for Sailfish OS 5.1. They **replace Jolla's Nextcloud packages** on the phone.
Your Nextcloud account is kept.

You need developer mode (Settings > Developer tools). The first installation is done in the Terminal,
later updates can come through Harpoon.

1. Run `uname -m` in the Terminal to see which packages your phone needs: `aarch64` for `aarch64`,
   `armv7hl` for `armv7l`.
2. Download **all 9** packages for it from the [latest release](../../releases/latest) into an empty
   folder, for example `~/Downloads/nextcloud`. They only work together.
3. Install them:

   ```sh
   cd ~/Downloads/nextcloud
   devel-su rpm -Uvh *.rpm
   ```

4. Open Settings > Accounts > Nextcloud, turn on **Camera upload** and choose how often to sync.

Photos and videos taken after the first sync are uploaded to `Photos/SailfishOS/Camera`, over WLAN
only.

### Options

At the bottom of the account's settings page you can

- leave out videos,
- allow uploads over mobile data,
- upload the photos and videos that already exist,
- sort the uploads into folders by year and month.

To use another folder, for example `InstantUpload`, pull down on that page, open **Advanced settings**
and set the camera upload path.

### Updating from 1.1.3.1

Photos taken while version 1.1.3.1 was uploading may be missing on the server. Turn on **Upload existing
photos and videos** once to add them. Files that are already in the upload folder are not uploaded again.

### Updates with Harpoon

[Harpoon](https://github.com/JuhaniLehtimaeki/Harpoon) installs apps from GitHub releases. Scan this
code with it, or add `https://github.com/huggymann/sailfish-account-nextcloud`, to get new versions of
these packages.

![Add to Harpoon](add-to-harpoon.png)

Harpoon cannot do the first installation: it does not let a repository replace packages that came
from someone else, here Jolla. Do the steps above once, then it can update them.

### Sailfish OS updates

A Sailfish OS update with a newer version of the Nextcloud packages replaces these. Camera upload is
gone then, until you install a newer release from here.

## About the Nextcloud account

The Nextcloud account consists of a variety of components
- Accounts & SSO plugin files (.provider/.service)
- Settings Accounts ui plugin files (.qml)
- Gallery application plugin to display Nextcloud content
- EventsView extension plugin to display Nextcloud notifications
- Buteo sync plugins specific to Nextcloud
  - gallery image downsync
  - camera photo/video upsync
  - backups upsync + downsync
  - event feed posts/notifications downsync
- Transfer engine sharing plugin

## Issue reporting

Please report issues to [Issue Tracker](https://github.com/sailfishos/issue-tracker/issues) repository and
label issues with nextcloud. You can also filter by [label](https://github.com/sailfishos/issue-tracker/issues?q=state%3Aopen%20label%3Anextcloud).

Worth noting that GitHub Issues provides a bug report template when creating a new issue.

Find more information from [Issue Tracker](https://github.com/sailfishos/issue-tracker).

Happy hacking.
