# macOS operations guide

[Português (Brasil)](operacao-macos.md)

This guide covers the original SDR++, the QO100 Bridge module and WSJT-X/JTDX. The build has been validated on Apple Silicon. Measuring RF power and spectrum requires suitable external equipment.

## Signal paths

```text
Receive
PlutoSDR → SDR++ Radio → QO100 RX Left → VB-Cable L → WSJT-X input Left

Transmit
WSJT-X output Right → VB-Cable R → QO100 Bridge → PlutoSky TX1 or TX2

Control
WSJT-X → Hamlib NET rigctl → 127.0.0.1:4533 → frequency and PTT
```

RX gain is automatic and independent of SDR++ volume. The target is −20 dBFS peak, with a −6 dBFS ceiling. The sink converts Radio audio to mono and sends it to the left cable channel. The transmitter reads the right channel only. Both applications must use the same stereo cable at 48 kHz. Channel selection depends on the installed WSJT-X/JTDX version.

## Step 1 — Install VB-CABLE first

**Install VB-CABLE for macOS before the QO100 Bridge.** Download `VBCable_MACDriver` from the [official VB-Audio page](https://vb-audio.com/Cable/). Open the ZIP and DMG and follow the manufacturer's installer instructions. Verify the device in Audio MIDI Setup and configure input and output at 48 kHz.

## Step 2 — Install the module

Download `qo100_bridge.dylib` from **Assets** on the [latest release](https://github.com/albertovm/QO100-Bridge-SDRplusplus/releases/latest). Follow the [README installation steps](../README.md#2-install-the-bridge) to register the module in the original SDR++ profile. The distributed build targets Apple Silicon and requires a compatible ABI.

macOS may request microphone and local network access. Microphone permission is used to read the virtual cable input. Grant permissions to the SDR++ application you are using.

## Configure SDR++

1. Open the original SDR++ and select PlutoSDR in **Source**. Choose the detected Pluto and start reception with the SDR++ Play button.
2. Open QO100 Bridge. **Pluto Source** shows the IPv4 address extracted from the description saved by the original source in the active profile. If the description has no IPv4 address, TX remains disarmed.
3. The module registers **QO100 RX Left** and selects it for the Radio stream on startup. Check the selection under **Sinks** and the RX sink status.
4. Check **RX left / TX right**. To change the cable or TX output, stop CAT, make the selection and press Start.
5. Check **Freq. TX** and **Gain Pluto**. CAT updates the frequency. Gain is applied on the next transmission.

SDR++ receive frequency is independent of the CAT transmit frequency. Set RX according to the station's intermediate frequency and converter.

## Step 3 — Configure WSJT-X or JTDX

Complete this step after installing VB-CABLE and creating the QO100 Bridge instance in SDR++. Menu names may vary by WSJT-X/JTDX version.

1. Start SDR++ with the original PlutoSDR Source. Check that the bridge shows the Pluto IP, `CAT ... listening` and `RX sink: Running`.
2. In **Settings / Preferences → Radio**, configure

   | Field | Value |
   | --- | --- |
   | Rig | Hamlib NET rigctl |
   | Network Server | 127.0.0.1:4533 |
   | PTT Method | CAT |
   | Mode | USB |
   | Split Operation | None |

   If the bridge uses a different CAT port, enter that port. Keep the original SDR++ Rigctl Server disabled when using the bridge. Never share the bridge port with another server.

3. Click **Test CAT**. The bridge should show a connected client. Leave **Test PTT**, **Tune** and **Enable Tx** off during this check.
4. In **Audio**, configure

   | Field | Device | Channel |
   | --- | --- | --- |
   | Input | VB-Cable | Left |
   | Output | VB-Cable | Right |

   Device names may include `VB-CABLE`, `CABLE Input` or `CABLE Output`. Select the installed virtual cable. Playback sends audio to CABLE Input and recording receives it from CABLE Output. Use 48 kHz for both on macOS.

5. Save the settings and check reception and decoding. In the bridge panel, `Cable input: RX left` should show a signal and `TX right` should remain low at idle.
6. Select a TX dial frequency within the bridge's accepted range, 2400.040–2400.077 MHz. Check **Freq. TX** in the panel. Tune SDR++ RX separately for the station's converter.

If the installed version does not offer Left/Right selection, verify channel mapping before using Mono or transmitting.

See the [official WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html) for radio and audio controls.

## Panel and status

| Indicator | Meaning |
| --- | --- |
| Pluto Source | Address of the Pluto selected in Source |
| CAT | Server address, port and state |
| Client | Whether a CAT client is connected |
| Freq. TX | CAT dial frequency in MHz |
| TX output | Selected physical output, TX1 or TX2 |
| Gain Pluto | Hardware gain applied to the selected output |
| Cable input | Peak levels of both virtual cable input channels, held for 1 second with an 18 dB/s decay |
| RX sink | Radio audio output state |
| Last TX event | Time and cause of the last stop or error |

Gain ranges from −89.75 to 0 dB in 0.25 dB steps. The default is −30 dB. Zero is the maximum gain reported by the device and has no direct wattage equivalent. WSJT-X Pwr changes the audio level, but DSP normalization can reduce its effect on RF amplitude. Use Gain Pluto to adjust hardware gain.

## PTT and transmission

With the module, CAT and Pluto available, the bridge arms automatically. TX starts when CAT supplies PTT and sufficient audio is detected on the right channel. PTT OFF ends transmission. Stopping CAT disarms the bridge.

Changing the Radio sink or stopping the stream requests bridge shutdown. The module releases PTT, disarms TX and closes the CAT server. To resume, select QO100 RX Left and press Start under CAT.

The bridge remembers the last Start/Stop state of CAT and restores it when SDR++ opens. Normal shutdown preserves the preference. Changing the Radio sink while SDR++ is running also stops the bridge and saves Stop.

The independent monitor requests powerdown over a separate IIO connection and cancels the buffer when it detects a stop condition. Transmission is limited to 20 seconds. The bridge also stops on prolonged silence, a frequency change or IIO failure. The accepted CAT range is 2400.040–2400.077 MHz.

IIO confirmation means the powerdown write was accepted. Verify actual RF shutdown with instrumentation. Before connecting the transmit chain, test with a suitable load, low gain and a power meter. The operator remains responsible for authorization and applicable operating limits.

## Troubleshooting

The active SDR++ profile contains `qo100_bridge.log` with timestamped events. To follow the log without modifying it

```sh
tail -f "/path/to/profile/qo100_bridge.log"
```

| Symptom | Checks |
| --- | --- |
| PlutoSky connection failed | Check Source, macOS local network permission and connectivity to the selected IP. The log records the IIO error when available. |
| Client: none | Check Hamlib NET rigctl, address and port in WSJT-X. Verify CAT is listening. |
| RX sink audio error | Check the selected cable, stereo 48 kHz configuration and macOS audio permission. |
| TX armed without transmitting | Check CAT PTT, WSJT-X audio output and right-channel level. |
| PTT OFF | The client released PTT. Check the WSJT-X sequence. |
| TX audio silence | The right channel stayed below the threshold. Check routing and output level. |
| TX time limit | The 20-second limit was reached. The current bridge does not support long WSPR cycles. |
| TX frequency changed | Frequency changed during TX. Release PTT before retrying. |
| TX powerdown unconfirmed | IIO confirmation failed. Stop the RF chain independently and inspect the equipment before resuming. |

CAT has no authentication. Keep it on loopback when WSJT-X and SDR++ run on the same Mac. Use only one PTT controller at a time.

## Simultaneous listening on the Mac

With **QO100 RX Left** selected in **Sinks → Radio**, enable **Listen to SDR audio** and choose **Listen output**. **Mac default** uses the macOS default output. A specific stereo device can also be selected.

Radio volume in SDR++ controls listening only. VB-Cable retains independent automatic gain. The module prevents selecting the digital cable as the listening output. Uncheck the option to stop listening.

These controls belong to QO100 Bridge. Original audio modules and SDR++ code remain unchanged.

## FT8 on QO-100

In WSJT-X Improved, select FT8 and keep **Monitor** active. Under **Decode**, enable **Full Duplex Mode** to continue decoding during TX. SDR++ and QO100 RX Left must continue delivering audio during PTT. Use only one CAT/PTT controller.

For normal operation, keep Auto Seq and Hold Tx Freq enabled. Under **Decode**, Enable AP helps with weak signals using expected QSO information. The `a2` and `a3` markers indicate prior information, while `?` indicates lower confidence. AP can produce false decodes. In WSJT-X Improved, **Reduce false decodes** filters unlikely results and may omit real, very weak messages. Filtered lines are not written to ALL.TXT. Leave **Hide AP information** off during diagnosis. Option names and availability vary by version.

### Frequency and return signal

The CAT dial frequency and TX audio frequency add in USB. For example, a 2400.060 MHz dial and 2130 Hz audio correspond to an initial tone near 2400.062130 MHz and a return at 10489.562130 MHz. Other FT8 tones occupy a small range above it. SDR++ RX tuning depends on the LNB LO and configured offset. Avoid applying the same offset twice.

Consult the [AMSAT-DL band plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) and choose a free frequency in the digital segment. Respect recommended levels relative to the beacons.

### Calls that do not advance

1. Check that the received message is addressed to your callsign. Observe `?` and AP markers before assuming the callsign is correct. Absence from QRZ.com alone does not establish an error.
2. Confirm Auto Seq selected the station and the TX report contains both callsigns. Look for the next response with `R-xx`, `RR73` or `73`.
3. Check CAT connection, Freq. TX and whether TX output matches the physical connector. WSJT-X ALL.TXT may show 0.000 when CAT has not provided a valid frequency.
4. Compare WSJT-X TX times with `Transmitting on TX1` or `TX2` in the bridge log. This confirms a software command and does not measure RF.
5. To verify the return, tune an [independent WebSDR](https://eshail.batc.org.uk/nb/) to the corresponding frequency and look for the signal in the same intervals. PSK Reporter shows the frequency reported by the receiving software and may not convert uplink to downlink.

Use an RF power meter suitable for 2.4 GHz. To evaluate the cable, disconnect both ends from the transmitter and antenna and measure S21 with a calibrated NanoVNA compatible with the frequency. Measure antenna SWR in S11 with TX off. Never connect an active RF output directly to a NanoVNA.
