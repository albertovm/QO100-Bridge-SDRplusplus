# macOS architecture

[Português (Brasil)](desenvolvimento.md)

| Path | Responsibility |
| --- | --- |
| `src/module.cpp` | Panel, sink, RX gain and reading the IP saved by the original source |
| `src/cat.cpp` | CAT server |
| `src/engine.cpp` | IIO control, TX audio and PTT |
| `include/tx_dsp.h` | Audio-to-I/Q conversion |
| `scripts/` | Build, bridge installation and tests |

The bridge uses the SDR++ stream API to receive audio before the volume stage. For the IP address, it reads the `device` field from `plutosdr_source_config.json` in the active profile and checks `source` in `config.json`. The public API examined does not expose the selected address. Reading the saved description depends on the original source's configuration format and does not itself confirm an open device.

Only `qo100_bridge.dylib` is built and distributed for installation. Historical adapted source files and the copy installer are outside the current build.

Run `./scripts/test-cat.sh` and `./scripts/test-audio-ring.sh` for local tests. Verify L/R routing, audio levels and device selection on the installed system. RF validation requires external instrumentation.
