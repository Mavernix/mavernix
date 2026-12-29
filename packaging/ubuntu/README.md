# Ubuntu packages

For **Ubuntu 26.04 LTS (Resolute Raccoon)**, `amd64`. Ubuntu 26.04 ships `wlroots` 0.19, `wf-config` 0.10, and `wayfire` 0.10, and does not package Quickshell or `libcpptrace-dev`, so `build-debs` builds all four dependencies along with Mavernix as `.deb` packages:

| Packages | What |
|---|---|
| `libwlroots-0.20`, `libwlroots-0.20-dev` | wlroots 0.20.3 (coexists alongside Ubuntu's `libwlroots-0.19`) |
| `libwf-config1`, `libwf-config-dev` | wf-config 0.11.0, with `packaging/fedora/wf-config-lock-test.patch` |
| `wayfire`, `wayfire-dev`, `libwf-utils0t64`, `libwf-utils-dev`, `libwf-touch-dev` | Wayfire 0.11.0, with the submodules pinned by its `v0.11.0` tag |
| `quickshell` | Quickshell 0.3.2 without the crash reporter (`-DCRASH_HANDLER=OFF`, since `libcpptrace-dev` is not in Ubuntu 26.04) |
| `mavernix` | Mavernix itself, built from this source tree |

The four dependency sets use Debian revision `0.1~mavernix1` so an official Ubuntu package of the same upstream version replaces them cleanly.

## Trusted sources only

No third-party PPAs are used.

- **System build & runtime dependencies:** exclusively from official Ubuntu `main`, `universe`, `updates`, and `security` repositories (`apt`).
- **Source tarballs:** downloaded over HTTPS (`--proto '=https' --tlsv1.2`) from their official upstream hosts and verified against [`sources.sha256`](sources.sha256) before unpacking:
  - `wlroots` 0.20.3 — `gitlab.freedesktop.org/wlroots/wlroots` (release tarball also GPG-signed by Simon Ser / `emersion`, fingerprint `34FF 9526 CFEF 0E97 A340 E2E4 0FDE 7BE0 E88F 5E48`)
  - `wf-config` 0.11.0, `wayfire` 0.11.0, `wf-json`, `wf-utils`, `wf-touch` — `github.com/WayfireWM/*`
  - `quickshell` 0.3.2 — `github.com/quickshell-mirror/quickshell` (official mirror listed by `quickshell.org`, commit `4f508be500dea6e5732cc3d50382a0048b17e7b1`)

## Building

`build-debs` builds all packages inside a clean Ubuntu 26.04 container (and runs the `wf-config`, `wayfire`, `quickshell`, and `mavernix` test suites):

```sh
podman run --rm -v "$PWD:/src:ro" -v "$PWD/debs:/out" \
    docker.io/library/ubuntu:26.04 /src/packaging/ubuntu/build-debs /out
```

The packages to install end up in `debs/`, and the `-dev` ones, which only building needs, in `debs/dev/`. Already-built dependencies in both are reused across runs; only `mavernix` is rebuilt.

To build and launch the desktop in a throwaway VNC window instead:

```sh
MAVERNIX_UBUNTU=26.04 dev/run-in-container
```

## Installing on Ubuntu 26.04

```sh
sudo apt install ./debs/*.deb
```

Then log out and choose **Mavernix** on the login screen.

Note that installing `wayfire`, `libwf-config1`, and `libwf-utils0t64` replaces Ubuntu's 0.10 builds if present. When Wayfire or Qt 6 moves to a new minor version (Ubuntu currently ships Qt `6.10.2`), rebuild `quickshell` and `mavernix` because both depend on private Qt headers and Wayfire plugins match the exact Wayfire version.

### Notes

- **Theme Installer sandbox:** Ubuntu 26.04 restricts unprivileged user namespaces (`kernel.apparmor_restrict_unprivileged_userns = 1`), but its `apparmor` package has a profile that lets `bubblewrap` use them (`/etc/apparmor.d/bwrap-userns-restrict`), so the sandbox works as installed. Without that profile, the Theme Installer says so and reads the installer without a sandbox.
- **Removing:** `sudo apt remove mavernix` removes Mavernix (and leaves or lets `apt autoremove` clean up the rest; restore Ubuntu's `wayfire`/`libwf-config1`/`libwf-utils0t64` if desired with `sudo apt install wayfire=0.10.0-1 ...` or downgrade via `apt`).
