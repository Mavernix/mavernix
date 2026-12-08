// Adjusts screen brightness through systemd-logind's SetBrightness D-Bus
// method (no external tools or root permissions needed) and emits `changed`
// with the new 0..1 level for the on-screen display.

import QtQuick
import Quickshell.Io

Item {
    id: backlight

    signal changed(real level)

    function changeBy(step) {
        if (adjust.running) {
            return
        }
        adjust.step = step
        adjust.running = true
    }

    Process {
        id: adjust
        property real step: 0
        command: [
            "sh", "-c",
            'dev=""; for d in /sys/class/backlight/*; do [ -d "$d" ] && { dev="$d"; break; }; done; '
            + '[ -z "$dev" ] && exit 1; '
            + 'cur=$(cat "$dev/brightness"); max=$(cat "$dev/max_brightness"); '
            + 'step_val=$(awk -v m="$max" -v s="$1" "BEGIN { d = int(m * s + (s >= 0 ? 0.5 : -0.5)); if (d == 0) d = (s >= 0 ? 1 : -1); print d }"); '
            + 'nxt=$((cur + step_val)); '
            + '[ "$nxt" -lt 1 ] && nxt=1; [ "$nxt" -gt "$max" ] && nxt="$max"; '
            + 'gdbus call --system --dest org.freedesktop.login1 --object-path /org/freedesktop/login1/session/auto '
            + '--method org.freedesktop.login1.Session.SetBrightness backlight "$(basename "$dev")" "$nxt" >/dev/null && '
            + 'awk -v n="$nxt" -v m="$max" "BEGIN { printf \\"%.4f\\n\\", n / m }"',
            "sh", String(adjust.step)
        ]
        stdout: StdioCollector {
            onStreamFinished: {
                const level = parseFloat(text.trim())
                if (!Number.isNaN(level)) {
                    backlight.changed(Math.max(0, Math.min(1, level)))
                }
            }
        }
    }
}
