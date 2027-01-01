<img src="images/logo.svg" width="96" alt="">

# KaiHEN Reload

Ultrahand overlay that reloads [kaiHEN](https://github.com/ouncebrew/kaihen) on Switch 2, without
restarting the console: the "Reload kaiHEN" of
[kaihen-updater](https://github.com/ouncebrew/kaihen-updater), without opening hbmenu.

<p>
  <img src="images/menu.png" width="32%" alt="KaiHEN Reload in Ultrahand's list of overlays">
  <img src="images/overlay.png" width="32%" alt="The overlay: Reload kaiHEN, the installed version and the state">
  <img src="images/confirm.png" width="32%" alt="After the first press: Press A again">
</p>

Unofficial project: it is not made or supported by the kaiHEN team.

> [!WARNING]
> **A kaiHEN update breaks this overlay.** It needs a small change in kaiHEN that official versions
> do not have. Every update replaces the patched file, and the overlay then cannot reload any more
> until that version is patched too. The patch here is for kaiHEN **1.0.0** only: with any other
> version on the SD card, the overlay (from 0.2.0) says so and does not reload.
>
> I have asked the kaiHEN team to add this change:
> [ouncebrew/kaihen#109](https://github.com/ouncebrew/kaihen/pull/109). If they accept it, a new
> version of the overlay will work with official kaiHEN versions, without a patch.

It works on my console with kaiHEN 1.0.0. Use it at your own risk.

## It needs a patched kaiHEN

An overlay runs inside a kaiHEN plugin (nx-ovlloader). The reload closes all plugins, and the
official kaiHEN refuses the reload command from one. The patch in `patches/` adds a command that
plugins can use: kaiHEN accepts it, waits until no game or homebrew runs, and then does its usual
reload on its own. It also fixes reloads that fail for lack of memory (see below).

With an official kaiHEN the overlay opens, but says that it cannot reload. "Check for update" in
kaihen-updater installs an official one.

## Install

You need [Ultrahand](https://github.com/ppkantorski/Ultrahand-Overlay) and kaiHEN **1.0.0**, not
another version.

1. Download the zip from [Releases](https://github.com/stevSTANY/kaihen-reload-overlay/releases) and
   extract it to the root of the SD card. It replaces `/kaihen/bin/hen/main`.
2. Load the patched kaiHEN once: "Reload kaiHEN" in kaihen-updater, or restart the console and
   start kaiHEN.

To go back, delete `/kaihen/bin/hen/main` and rename `main.official`, next to it, to `main`. It is the
official 1.0.0 file.

## Use

Press A on **Reload kaiHEN**, and A again within 3 seconds.

- When a game or homebrew is open, the reload waits until you close it. Until then, A cancels it.
- The overlay closes during the reload, as all plugins do. Open it again to see the result.
- When a reload fails, `/kaihen/hen-reload.txt` says more.

**Check for an update**, at the bottom, looks for a newer overlay on GitHub, and A again installs it.
It checks the download and replaces only the overlay's own file, never kaiHEN. Then close the overlay
and open it again.

**Check for a kaiHEN update** looks for a newer official kaiHEN on
[its GitHub](https://github.com/ouncebrew/kaihen/releases). Before it installs one, it warns you: the
official files replace the patched one, so **this overlay can probably not reload kaiHEN any more**
until it has a version for that kaiHEN. Mods, plugins and settings stay, and so do hbmenu and the
apps. Restart the console afterwards, and do not use `main.official` any more: it is the old version's.

## "Reload failed in step 2 (result 0x75c)"

kaiHEN 1.0.0 starts the new HEN beside the old one while all plugins still run. They share their memory
with it, and some take tens of megabytes (nx-ovlloader takes what Ultrahand's memory setting says). When
too little is left, the new HEN ends at once and the reload fails, also from kaihen-updater.

From 0.3.0, the patched kaiHEN stops the plugins first when memory is short, and starts them again
after the reload. The overlay shows the **free system memory**: an official 1.0.0 needs about 9 MiB.

The overlay is in French when Ultrahand is, otherwise in English.

## Build

The overlay needs devkitPro with ounce-devkit, `switch-curl`, `switch-zlib` and `switch-mbedtls`:

```
make ounce
```

The patched kaiHEN, with libounce 20261127 as the official 1.0.0 has:

```
git clone https://github.com/ouncebrew/kaihen && cd kaihen
git checkout 1.0.0
git apply ../patches/kaihen-1.0.0-reload-from-plugins.patch
make hen        # hen/build/main
```

## Credits

- [kaiHEN](https://github.com/ouncebrew/kaihen) and
  [kaihen-updater](https://github.com/ouncebrew/kaihen-updater) by ouncebrew
  (its HTTPS client is used here)
- [Ultrahand and libultrahand](https://github.com/ppkantorski/libultrahand) by ppkantorski

## License

GPL-2.0. The licenses of the bundled libraries are in `lib/`.
