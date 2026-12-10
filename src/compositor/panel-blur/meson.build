# A separate blur instance for the menu bar, with independent options.
shared_module(
    'panel-dual-blur',
    ['blur.cpp', 'blur-base.cpp', 'box.cpp', 'gaussian.cpp', 'kawase.cpp', 'bokeh.cpp'],
    dependencies: [wayfire],
    cpp_args: wayfire_plugin_args,
    override_options: ['b_lundef=false'],
    install: true,
    install_dir: wayfire_plugin_dir,
)
install_data('panel-blur.xml', install_dir: wayfire_metadata_dir)
