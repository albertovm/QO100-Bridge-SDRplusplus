# QO100 Bridge for SDR++ on macOS

[Português (Brasil)](README.pt-BR.md)

`qo100_bridge.dylib` connects SDR++ receive audio and a Pluto transmitter to a CAT-controlled digital-mode application. SDR++ and the original PlutoSDR Source remain unchanged. The distributed build targets Apple Silicon and requires a compatible SDR++ ABI.

## How it works

- The bridge registers **QO100 RX Left** and selects it for the Radio stream.
- RX is sent to the left channel of VB-Cable. The bridge automatically regulates the peak level toward −20 dBFS, with a −6 dBFS ceiling, independently of SDR++ volume.
- TX uses the right channel of VB-Cable. CAT supplies the frequency and PTT state.
- The bridge reads the Pluto IPv4 address from the device description saved by the original PlutoSDR Source in the active SDR++ profile. The source must be selected and its saved description must contain an IPv4 address.
- Optional listening uses a separate audio output and follows the Radio volume in SDR++.

If the source cannot discover the Pluto or does not save its IPv4 address, the bridge cannot reliably identify it and keeps TX disarmed. A CAT connection or a software TX indication does not confirm RF output.

## Download

1. Open the [latest release](https://github.com/albertovm/QO100-Bridge-SDRplusplus/releases/latest).
2. Under **Assets**, download [qo100_bridge.dylib](https://github.com/albertovm/QO100-Bridge-SDRplusplus/releases/latest/download/qo100_bridge.dylib). The build is for macOS Apple Silicon.
3. Use the accompanying `qo100_bridge.dylib.sha256` to verify the download. In the download directory, compare the output of `shasum -a 256 qo100_bridge.dylib` with the published checksum.

## 1. Install VB-CABLE first

**Install VB-CABLE for macOS before installing or using the bridge.** It carries audio between SDR++ and the digital-mode application.

1. Visit the [official VB-CABLE page](https://vb-audio.com/Cable/).
2. Download **VBCable_MACDriver** for macOS.
3. Open the ZIP and DMG and follow the manufacturer's installer instructions.
4. In macOS **Audio MIDI Setup**, verify that the cable is present and set its input and output to 48 kHz.

## 2. Install the bridge

Close SDR++ first. These steps use the default profile and preserve the application and other modules. For a custom profile, replace `sdrpp` with its actual profile directory.

1. Copy the downloaded module into the profile.

   ```sh
   mkdir -p "$HOME/Library/Application Support/sdrpp/modules"
   cp "$HOME/Downloads/qo100_bridge.dylib" "$HOME/Library/Application Support/sdrpp/modules/"
   ```

2. Back up and open the configuration.

   ```sh
   cp "$HOME/Library/Application Support/sdrpp/config.json" "$HOME/Library/Application Support/sdrpp/config.json.bak"
   nano "$HOME/Library/Application Support/sdrpp/config.json"
   ```

3. Add the absolute module path to the JSON `modules` array. Preserve existing entries and separate them with commas. Get the path with `echo "$HOME/Library/Application Support/sdrpp/modules/qo100_bridge.dylib"`. For example

   ```json
   "modules": [
       "/Users/YOUR_USER/Library/Application Support/sdrpp/modules/qo100_bridge.dylib"
   ]
   ```

   Do not put `~` or `$HOME` in JSON. In nano, save with Ctrl+O, Enter, then exit with Ctrl+X.

4. Open SDR++. In **Module Manager**, create a `qo100_bridge` instance named **QO100 Bridge**.
5. Select the original PlutoSDR Source and the stereo cable in the bridge panel. Grant macOS microphone and local network permissions if requested. Microphone permission is needed to read the virtual cable.

If the module does not appear, check the SDR++ log for loading errors and verify the SDR++ ABI and architecture. Restart SDR++ after replacing the library.

## 3. Configure WSJT-X or JTDX

After installation, open **Settings / Preferences → Radio** and select **Hamlib NET rigctl**, server `127.0.0.1:4533`, PTT method **CAT**, mode **USB**, and split **None**. In **Audio**, select VB-Cable input **Left** and output **Right**, at 48 kHz. Test CAT with transmission disabled. If the application lacks channel selection, verify routing before transmitting.

The [macOS operations guide](docs/macos-operations.md) covers setup, monitoring, troubleshooting and FT8. The [architecture notes](docs/architecture.md) describe the module boundary.

## Build and test

Requirements include Xcode Command Line Tools, CMake, Python 3 and a compatible SDR++ bundle with PortAudio and IIO libraries. The SDK revision is pinned in `scripts/prepare-sdk.sh`.

```sh
./scripts/prepare-sdk.sh
./scripts/build-macos.sh
./scripts/test-cat.sh
./scripts/test-audio-ring.sh
```

The output is `dist/Plugins/qo100_bridge.dylib`. The build does not install an alternative Pluto Source. To copy the module to an existing module directory, run `./scripts/install-module.sh /path/to/modules`.

## Safety and limitations

Use one CAT/PTT controller at a time. Keep CAT on loopback; it has no authentication. Verify the physical TX connector, use a suitable dummy load and low gain during initial tests, and confirm actual RF with appropriate instrumentation. The operator is responsible for authorization and band limits.
