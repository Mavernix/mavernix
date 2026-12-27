# The Setups window: a Qt Quick window over the session's setups.py, which
# lists the setups and their features and writes what the user picks.

moc_sources = qt.compile_moc(
    headers: ['setups.hpp', 'programs.hpp'],
    dependencies: qt_quick,
)

qml_install_dir = mavernix_datadir / 'apps' / 'setups' / 'qml'
install_subdir('qml', install_dir: qml_install_dir, strip_directory: true)

executable(
    'mavernix-setups',
    ['main.cpp', 'setups.cpp', 'programs.cpp', 'icon-theme-names.cpp', 'installed-applications.cpp', moc_sources],
    dependencies: [qt_quick, qt_widgets, gio],
    cpp_args: [
        # Where the program finds its QML files and the session's scripts, as installed.
        '-DQML_DIRECTORY="' + (get_option('prefix') / qml_install_dir) + '"',
        '-DSESSION_DIRECTORY="' + (get_option('prefix') / mavernix_libdir / 'session') + '"',
    ],
    install: true,
    install_dir: mavernix_bindir,
)
