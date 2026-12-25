# Development

*[Leer en español](desarrollo.md) · Back to the [README](../README.md)*

## Building

```
make -C port          # the core: port/gmr.bin, which goes in /cores/ on the card
make && make test     # the headless PC runner and its tests
```

The core needs Arm's GCC (`arm-none-eabi-gcc`); the retro-go external-core
SDK is vendored in `port/sdk`. The PC runner needs only `gcc` and `make`. How
to use it to try a game (frames to PNG, scripted keys, sound to WAV):
[engine.md](engine.md#build-and-run).

## CI and releases

`.github/workflows/build.yml`, on every push and pull request: the PC
runner built and tested (`make`, `make test`), and the console core
(`make -C port`, Arm's GCC 15.2) built; `port/gmr.bin`, its ELF and map, and
`gmrunner-tools-<ref>.zip` (`gmr_prep.py` and the modules it uses, with
`tools/requirements.txt`) kept as the run's artifacts. A tag `vX.Y.Z`
also makes a release of `gmr.bin`, the tools zip and the licences
(`LICENSES.txt` and `COPYING`, also inside the zip) -- as a **draft**,
which only the repository's owner sees until it is published by hand; the
core shows the tag's version in the pause menu's Info (`port/VERSION`
otherwise). No game data goes in either.

## Technical documentation

- [engine.md](engine.md): how a `data.win` is read and played, what was
  measured on the PC, the pack format and the tools in `tools/`.
- [port/README.md](../port/README.md): the console core: memory, screen,
  sound, buttons, saves, testing under gwemu, and speed.
