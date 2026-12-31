# KaiHEN Reload

Ultrahand overlay that reloads [kaiHEN](https://github.com/ouncebrew/kaihen) on Switch 2, without
restarting the console: the "Reload kaiHEN" of
[kaihen-updater](https://github.com/ouncebrew/kaihen-updater), without opening hbmenu.

Unofficial project: it is not made or supported by the kaiHEN team.

> [!WARNING]
> **A kaiHEN update breaks this overlay.** It needs a small change in kaiHEN that official versions
> do not have. Every update replaces the patched file, and the overlay then cannot reload any more
> until that version is patched too. The patch here is for kaiHEN **1.0.0** only.
>
> I have asked the kaiHEN team to add this change:
> [ouncebrew/kaihen#109](https://github.com/ouncebrew/kaihen/pull/109). If they accept it, a new
> version of the overlay will work with official kaiHEN versions, without a patch.

It works on my console with kaiHEN 1.0.0. Use it at your own risk.

## It needs a patched kaiHEN

An overlay runs inside a kaiHEN plugin (nx-ovlloader). The reload closes all plugins, and the
official kaiHEN refuses the reload command from one. The patch in `patches/` adds a command that
plugins can use: kaiHEN accepts it, waits until no game or homebrew runs, and then does its usual
reload on its own.

With an official kaiHEN the overlay opens, but says that it cannot reload. "Check for update" in
kaihen-updater installs an official one.

## Install

You need kaiHEN 1.0.0, [Ultrahand](https://github.com/ppkantorski/Ultrahand-Overlay), and the two
files from [Build](#build): `kaihen-reload.ovl` and the patched kaiHEN `main`.

1. Keep a copy of `/kaihen/bin/hen/main` from the SD card. If the console has a problem with the
   patched one, put it back.
2. Copy the patched `main` to `/kaihen/bin/hen/main`.
3. Copy `kaihen-reload.ovl` to `/switch/.overlays/`.
4. Load the patched kaiHEN once: "Reload kaiHEN" in kaihen-updater, or restart the console and
   start kaiHEN.

## Use

Press A on **Reload kaiHEN**, and A again within 3 seconds.

- When a game or homebrew is open, the reload waits until you close it. Until then, A cancels it.
- The overlay closes during the reload, as all plugins do. Open it again to see the result.
- When a reload fails, `/kaihen/hen-reload.txt` says more.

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
- [Ultrahand and libultrahand](https://github.com/ppkantorski/libultrahand) by ppkantorski
- [AudioSwitch](https://github.com/mrissaoussama/AudioSwitch) by mrissaoussama: the build setup

## License

GPL-2.0. The licenses of the bundled libraries are in `lib/`.
