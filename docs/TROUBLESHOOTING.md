# Troubleshooting

These are the problems found while bringing AirDeck up on the real hardware, and how each was fixed.

## Board doesn't show up as a COM port
Windows showed nothing at all, not even an unknown device. The cause was a **charge-only USB cable**. A data cable made it appear as `Silicon Labs CP210x USB to UART Bridge (COMx)`.

## Upload fails: "Wrong boot mode detected (0x13)"
This board doesn't switch into download mode by itself. **Hold BOOT for the whole upload.** Alternatively, hold BOOT, tap EN and release BOOT before starting the upload.

If you get `Cannot configure port ... OSError(22)`, or the connection drops mid-upload, use `upload_speed = 115200` (already set in `platformio.ini`) and make sure power is stable.

## Touch does nothing
SDA and touch T_CS were both on GPIO21. The touch chip never got selected: peak pressure was 14, where a real press reads ~2000. **Fix:** move the SCD41's SDA to GPIO27. See [WIRING.md](WIRING.md).

To check touch at any time, flash `diag/`. It runs three 20-second phases and prints touch and CO2 counts over serial at 115200 baud.

## Touch lands in the wrong place
The calibration was recorded while touch couldn't work. AirDeck uses its own calibration files and asks for a 4-corner calibration on first boot.

To recalibrate later, **keep a finger on the screen while the board starts**, or use Setup → Touch → Calibrate, or the admin page.

## Colours are inverted (green shows as magenta)
The ST7789 init in TFT_eSPI turns display inversion on, and this panel doesn't need it. AirDeck switches inversion off. If your panel looks wrong, toggle Setup → Display → **Invert colors**.

## White screen, flicker, constant restarts
The serial log shows `Brownout detector was triggered`, or the board restarts every few seconds right as WiFi starts. **USB can't supply enough current.** Power from a 5V supply on VIN. Lowering WiFi TX power (already done in firmware) isn't enough on its own. See [WIRING.md → Power](WIRING.md#power).

A white screen with no restarts usually means a loose display wire. Check CS, DC, RST, MOSI and SCK.

## VOC always 0
- **A0 stuck at 0 V and never moves**, even with alcohol nearby: the signal wire is loose or on the wrong pin (VP, VN and D35 sit next to D34). Make sure the wire comes from **A0**, not D0.
- **Reads 0 in clean air but jumps with alcohol or breath:** that's normal for this module. Its clean-air output is below the ESP32 ADC's floor. VOC is relative to the learned baseline.

To test, hold hand sanitizer 2–3 cm from the sensor and watch `mqRaw` at `http://airdeck.local/api/state`.

## Temperature reads high
The SCD41 picks up heat from the ESP32, display and MQ-135 heater. Compare with a reference thermometer and set **Temperature offset** in the admin page (Air quality).

## Printer shows "Access code rejected" or "Printer unreachable"
- **Access code rejected:** the code changes whenever LAN Only mode is toggled on the printer. Re-enter it from Settings → WLAN.
- **Unreachable:** check the IP. Printers on DHCP can change address, so a DHCP reservation in your router helps. To confirm from a PC, run `python tools/bambu_mqtt_test.py`.
- **Connects, then drops:** another local client, such as Home Assistant, may be using one of the printer's few connection slots.

## Can't open airdeck.local
Some Android phones don't resolve `.local` names. Use the IP address shown under Setup → System on the device. Your router's device list also shows it.
