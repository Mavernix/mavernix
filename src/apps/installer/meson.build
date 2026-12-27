moc_sources = qt.compile_moc(
    headers: ['installer-window.hpp'],
    dependencies: qt_widgets,
)

executable(
    'mavernix-installer',
    [
        'main.cpp',
        'installer-window.cpp',
        moc_sources,
    ],
    dependencies: [qt_widgets],
    install: true,
    install_dir: mavernix_bindir,
)

install_data(
    'mavernix-installer.desktop',
    install_dir: get_option('datadir') / 'applications',
)
