# Tools for working on Mavernix

| File | What it is for |
|---|---|
| `run-in-container` | Builds the desktop in a throwaway Podman container and opens it in a VNC window, without installing anything. `dev/run-in-container stop` ends it. |
| `Containerfile`, `container-session.sh` | The container's image, and what runs inside it: build, install, start the session. |
| `Containerfile.fedora` | The image for `MAVERNIX_FEDORA=44 dev/run-in-container` (or 45): it builds the Fedora packages from `packaging/fedora` and runs the desktop from them. |
| `MAVERNIX_THEMES=1`, `MAVERNIX_KEEP=1` | Set for `dev/run-in-container`: lends the container the themes you imported, and keeps its home folder in `dev/out/home/`. |
| `Containerfile.ubuntu` | The image for `MAVERNIX_UBUNTU=26.04 dev/run-in-container`: it builds the Ubuntu `.deb` packages from `packaging/ubuntu` and runs the desktop from them. |

What the container writes (logs, the session's state, the VNC socket) goes into `dev/out/`, which git ignores.
