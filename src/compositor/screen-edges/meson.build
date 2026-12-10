# Paints the pixels at a screen's edges that a fractional scale leaves out.

# Wayfire looks for lib<name>.so, so the name must match the plugin's
# name in metadata/screen-edges.xml.
shared_module(
    'screen-edges',
    ['screen-edges.cpp'],
    dependencies: [wayfire],
    cpp_args: wayfire_plugin_args,
    install: true,
    install_dir: wayfire_plugin_dir,
)
install_data('metadata/screen-edges.xml', install_dir: wayfire_metadata_dir)
