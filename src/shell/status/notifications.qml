// Status item: opens and closes the list of past notifications.

import QtQuick
import ".."

StatusItem {
    iconName: "preferences-system-notifications"
    // Faint while Do Not Disturb is on.
    opacity: panel.shell?.doNotDisturb ? 0.4 : 1
    onActivated: panel.shell.run("notification_list")
}
