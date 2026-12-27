# Gives a full-screen window a desktop of its own.

# Wayfire looks for lib<name>.so, so the name must match the plugin's
# name in metadata/fullscreen-desktops.xml.
shared_module(
    'fullscreen-desktops',
    ['fullscreen-desktops.cpp'],
    dependencies: [wayfire],
    cpp_args: wayfire_plugin_args,
    install: true,
    install_dir: wayfire_plugin_dir,
)
install_data('metadata/fullscreen-desktops.xml', install_dir: wayfire_metadata_dir)
