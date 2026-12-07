# Adds macOS-like inertial scrolling after two-finger trackpad release for
# clients that do not implement Wayland axis_stop kinetic scrolling (such as Qt
# and XWayland applications).

shared_module(
    'scroll-momentum',
    ['scroll-momentum.cpp'],
    dependencies: [wayfire],
    cpp_args: wayfire_plugin_args,
    install: true,
    install_dir: wayfire_plugin_dir,
)
install_data('metadata/scroll-momentum.xml', install_dir: wayfire_metadata_dir)
