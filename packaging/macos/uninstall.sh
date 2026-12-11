#!/bin/sh
# Remove the Audio Kolektyw virtual soundcard. Run with sudo:
#   sudo "/Library/Application Support/AudioKolektyw/uninstall.sh"
# Pass --purge to also delete the configuration and logs.
set -e
if [ "$(id -u)" != 0 ]; then
	echo "run with sudo" >&2
	exit 1
fi
launchctl bootout system/pl.audiokolektyw.virgild 2>/dev/null || \
	launchctl unload /Library/LaunchDaemons/pl.audiokolektyw.virgild.plist 2>/dev/null || true
rm -f /Library/LaunchDaemons/pl.audiokolektyw.virgild.plist
# Drop the application firewall entry the installer added (if any).
if [ -x /usr/libexec/ApplicationFirewall/socketfilterfw ]; then
	/usr/libexec/ApplicationFirewall/socketfilterfw --remove "/Library/Application Support/AudioKolektyw/virgild" >/dev/null 2>&1 || true
	/usr/libexec/ApplicationFirewall/socketfilterfw --remove /usr/local/bin/virgild >/dev/null 2>&1 || true
fi
rm -f "/Library/Application Support/AudioKolektyw/virgild" /usr/local/bin/virgild /usr/local/bin/virgil-latency-probe
rm -rf /Library/Audio/Plug-Ins/HAL/AudioKolektyw.driver
rm -rf "/Applications/Audio Kolektyw Controller.app"
# Per-user "start at login" entries made by Audio Kolektyw Controller.
for home in /Users/*; do
	rm -f "$home/Library/LaunchAgents/pl.audiokolektyw.control.plist" 2>/dev/null || true
done
rm -f "/Library/Application Support/AudioKolektyw/virgil.conf.default" \
	"/Library/Application Support/AudioKolektyw/virgil.conf.example" \
	"/Library/Application Support/AudioKolektyw/README.md" \
	"/Library/Application Support/AudioKolektyw/LICENSE" \
	"/Library/Application Support/AudioKolektyw/NOTICE.md"
if [ "${1:-}" = "--purge" ]; then
	rm -rf "/Library/Application Support/AudioKolektyw" /Library/Logs/AudioKolektyw
fi
pkgutil --forget pl.audiokolektyw.soundcard >/dev/null 2>&1 || true
killall coreaudiod 2>/dev/null || true
# macOS can leave AirPlayXPCHelper re-registering its driver with the new
# coreaudiod in a loop (thousands of times a minute), which keeps coreaudiod
# and every audio client busy and makes apps hang when they open audio.
# Restarting it (launchd relaunches it) breaks the loop.
sleep 2
killall AirPlayXPCHelper 2>/dev/null || true
if [ "${1:-}" = "--purge" ]; then
	echo "Audio Kolektyw removed. Configuration and logs purged."
else
	echo "Audio Kolektyw removed. The configuration in /Library/Application Support/AudioKolektyw was kept."
fi
[ "${1:-}" = "--purge" ] || rm -f "/Library/Application Support/AudioKolektyw/uninstall.sh"
