# Development setup (Apple Silicon Mac)

QNX SDP 8.0 has no macOS or ARM host tools. This project builds inside a
linux/amd64 Docker container and runs on a QNX 8.0 aarch64le guest in QEMU.

| Piece | Version / location |
|---|---|
| Host | Apple M5, macOS 26.6, 16 GB |
| QNX SDP | 8.0 Build 141 in `~/qnx800`, free non-commercial licence |
| Extra packages | `com.qnx.qnx800.host.linux.x86_64`, `com.qnx.qnx800.target.qemuvirt`, `com.qnx.qnx800.target.driver.virtio.devb` |
| QNX Software Center | 1.7 for macOS (QNX's archived folder; 2.0.x ships only for Linux/Windows) |
| Toolchain | `qcc -Vgcc_ntoaarch64le`, GCC 12.2.0, in Docker image `qnx800` from gitlab.com/qnx/projects/docker-mac at e2b8d0a (base patched to Ubuntu 22.04) |
| Emulator | Homebrew QEMU 11.1.3, `-machine virt -cpu cortex-a57 -accel tcg -smp 2 -m 1G` |
| Boot scripts | github.com/evaaliya/qnx-macos-qemu at 7d77d30 (Apache-2.0), cloned to `~/qnx-macos-qemu` |

## Container

Created by hand instead of the upstream `docker-create-container.sh`, which
runs `--privileged --net=host` and mounts all of `$HOME`. This container
mounts only:

- `~/qnx800`
- `~/.qnx` (the licence)
- `~/qnxprojects`
- `~/qnx-macos-qemu`
- this repository
- the public half of a dedicated SSH key (`~/.ssh/qnx_qemu_ed25519.pub`, as
  `id_ed25519.pub` inside)

## Commands

```bash
tools/qnx.sh up                  # boot QNX (about 15 s once built)
tools/qnx.sh build               # make qnx inside the container
tools/qnx.sh run build/qnx/hello # copy to the guest and run
tools/qnx.sh sh 'pidin'          # run a command on the guest
tools/qnx.sh down
make test                        # host unit tests
```

Checked on 2026-11-29: `tools/qnx.sh run build/qnx/hello` printed
`hello from battery-memory on QNX 8.0.0 QEMU_virt`.

## Adaptive partitioning: not available

QNX 8.0 ships no adaptive partitioning scheduler. There is no `aps` utility,
no `SCHED_APS` in the headers, and nothing in the docs. The protection
comparison in the design therefore uses thread priorities only. QEMU runs
with one CPU (`-smp 1`) for the proof runs, so the load really competes.
`tracelogger` is present on the guest.
