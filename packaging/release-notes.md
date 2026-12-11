**Audio Kolektyw** (**V**irtual **I**nterface **R**outing **G**ateway for **I**nferno-based **L**ow-latency audio) is a free, open-source virtual soundcard for Dante® networks. It appears as a device that Dante-compatible routing software can route, and your audio apps see an ordinary soundcard (ASIO, Core Audio, ALSA). Network compatibility comes from [Inferno](https://github.com/teodly/inferno), an independent open-source project. See [CHANGELOG.md](https://github.com/beastieeboy/Virgil-Virtual-Soundcard/blob/HEAD/CHANGELOG.md) for what changed.

## Downloads

| You have | Download | Then |
|---|---|---|
| **Windows 10/11** | `AudioKolektyw-*-win64-setup.exe` | Run it. **Audio Kolektyw Controller** opens and stays in the notification area; pick your network interface in Settings. Choose *Audio Kolektyw* as the ASIO device in your DAW. |
| Windows, no install | `AudioKolektyw-*-windows-x64-portable.zip` | Unzip. Run `register-asio-driver.cmd` as administrator, then double-click `virgil-control.exe`. |
| **macOS 11+** (Apple silicon or Intel) | `AudioKolektyw-*-macos.pkg` | Open it and follow the installer. Pick *Audio Kolektyw Virtual Soundcard* in Audio MIDI Setup or your app. |
| macOS, no install | `AudioKolektyw-*-macos-portable.zip` | Unzip, run `install-driver.command`, then open **Audio Kolektyw Controller**. |
| **Debian 12+ / Ubuntu 22.04+** | `virgil_*_amd64.deb` | `sudo apt install ./virgil_*_amd64.deb`, then open **Audio Kolektyw Controller** from the applications menu (it also sits in the tray). Apps use the ALSA device `virgil`. |
| **Fedora / RHEL / openSUSE** | `virgil-*.x86_64.rpm` | `sudo dnf install ./virgil-*.x86_64.rpm` (or `zypper install`). |
| Linux, no install | `AudioKolektyw-*-linux-x86_64.tar.gz` | Unpack, run `./setup-alsa.sh`, then `./virgil-control`. See `START-HERE.txt`. |
| **Raspberry Pi** (64-bit Raspberry Pi OS 12+) | `AudioKolektyw-*-raspberry-pi-installer.sh` | Download it on the Pi, open **Terminal** (don't double-click the file; that opens it in a text editor) and run `bash ~/Downloads/AudioKolektyw-*-raspberry-pi-installer.sh`. It installs Audio Kolektyw, names the device `AudioKolektyw-<hostname>`, picks the wired network port, sets the CPU for low latency and starts the service, then tells you how to open the control panel. Use wired Ethernet. |
| Raspberry Pi, package only | `virgil_*_arm64.deb` | `sudo apt install ./virgil_*_arm64.deb` (no automatic setup). |
| Raspberry Pi / arm64, no install | `AudioKolektyw-*-linux-arm64.tar.gz` | As for the Linux tarball. |

Windows and the Raspberry Pi are in daily use, and macOS users run it too. The newest features are less proven: audio interface inputs and outputs (ASIO on Windows, Core Audio on macOS), desktop audio on macOS and Linux, the 0.5 ms mixing tick, the app windows that replace the browser pages, and the Wi-Fi settings (latencies up to 200 ms, the Wi-Fi clock filter; see *Dante over Wi-Fi* in the README) pass their automated tests but have seen little real-world use yet, so reports are welcome (Settings › Dropouts and diagnostics… › Save report…).

**Updating:** install the new version on every computer that runs Audio Kolektyw; its drivers and service must be the same version.

Then, in your routing software, subscribe Audio Kolektyw's receive channels to your transmitters (and other devices to Audio Kolektyw's transmit channels).

**Independent project, no warranty.** Audio Kolektyw is not affiliated with, authorized, endorsed or certified by Audinate. It contains no Audinate software, firmware or documentation. The installers are unsigned, so Windows SmartScreen and macOS Gatekeeper will ask you to confirm the first time you run them. Licensed under the GPLv3; see `NOTICE.md` for trademarks and third-party licences.

Dante® is a registered trademark of Audinate Pty Ltd. ASIO is a trademark and software of Steinberg Media Technologies GmbH.
