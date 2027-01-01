# muchq-plugins

Installs, updates and removes MuchQ plug-ins and [MuchQ Studio](../studio/README.md) on Linux, from a terminal. It is for x86_64, from
Ubuntu 22.04 or Debian 12 on, and needs Python 3.10, which their desktops already have.

```sh
mkdir -p ~/.local/bin
wget -nv -O ~/.local/bin/muchq-plugins https://raw.githubusercontent.com/muchq/MoonBase/main/domains/media/apps/installer_linux/muchq-plugins
chmod +x ~/.local/bin/muchq-plugins
```

If your terminal can't find it, log out and in again. To update it, download it again.

```sh
muchq-plugins                        # what there is, and what is installed
muchq-plugins install moono trucks
muchq-plugins install studio
muchq-plugins install --all          # every plug-in, but not Studio
muchq-plugins update                 # everything installed
muchq-plugins remove moono           # but not its presets
```

Add `--beta` to any but the last for betas. Without it, an installed beta stays until a stable version catches up.
Rescan in your DAW after a change. Studio is offered as a beta to everyone until it has a stable version.

For a machine that is never online, one [offline download](https://github.com/muchq/MoonBase/releases?q=offline&expanded=true) has every
plug-in and this script, which then installs from the files beside it.

- **The list is GitHub Releases,** as for [MuchQ Installer](../installer_mac/README.md): each release
  with a Linux file and its checksum. A new plug-in is listed without a change here,
  but `ABOUT` needs a line to say what it is. It is an instrument if its newest release has an app.
- **Plug-ins go in `~/.vst3`,** for you alone. A failed or interrupted update leaves the old one.
- **Studio goes in `~/.local/share/MuchQ-Studio`,** and among your desktop's apps. It is left alone while it is open.
  Removing it leaves your songs and settings.
- **It touches only what it installed,** which it knows by a version and a digest it leaves in each bundle. Another
  maker's plug-in with the same name is left alone, and so is one of ours that was unpacked by hand, even over one it
  installed. To have it look after that one, delete it and install it again. Your presets stay.
- **Nothing is signed.** The checksum comes from the same release, so it catches a damaged download and not a
  tampered release.
- **Players run this file from `main`,** so a change is live once it merges.

```sh
./test_muchq_plugins.py              # against a stand-in for GitHub
scripts/try-linux-plugin FILE        # a plug-in's or Studio's Linux file, on a bare Ubuntu 22.04; needs Docker
```
