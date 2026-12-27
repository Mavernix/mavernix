// Makes the chosen setup the one that runs.

ThemedButton {
    isDefault: !window.chosenRuns
    enabled: !window.chosenRuns && !setups.busy && window.chosen !== null
    text: window.chosenRuns ? window.word("in_use", "In Use") : window.word("use", "Use This Setup")
    onClicked: setups.use(window.desktopOf(window.chosen))
}
