#!/bin/sh
# Adds the Audio Kolektyw ALSA devices to ~/.asoundrc using the plugin in this folder.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
rc="$HOME/.asoundrc"
if [ -f "$rc" ] && grep -q "Audio Kolektyw portable" "$rc"; then
	# Replace a previous block (folder may have moved).
	sed -i '/# >>> Audio Kolektyw portable/,/# <<< Audio Kolektyw portable/d' "$rc"
fi
cat >> "$rc" <<CONF
# >>> Audio Kolektyw portable
pcm_type.virgil { lib "$here/libasound_module_pcm_virgil.so" }
pcm.virgil_hw { type virgil hint { show on description "Audio Kolektyw Virtual Soundcard (raw)" } }
pcm.virgil { type plug slave.pcm "virgil_hw" hint { show on description "Audio Kolektyw Virtual Soundcard" } }
# <<< Audio Kolektyw portable
CONF
echo "Added ALSA devices 'virgil' and 'virgil_hw' to $rc"
