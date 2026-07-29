# Display and Power

## Appearance

The System → Display tab contains a persistent Dark Mode switch:

- Dark Mode: dark backgrounds and light text
- Bright Mode: light backgrounds and dark text

The ST7789 panel is initialized in IPS mode so colors are not physically
inverted.

## Brightness

Available brightness levels:

- 25%
- 50%
- 75%
- 100%

## Energy saving

When Energy Saving is enabled:

1. The backlight dims after half the selected timeout.
2. The backlight turns off after the full timeout.
3. Trackball, keyboard, or touch input restores normal brightness.

Available screen-off times:

- 30 seconds
- 1 minute
- 2 minutes
- 5 minutes

LoRaWAN, Class C reception, GPS, Wi-Fi, logging, and the web server continue to
run while the backlight is off. This avoids losing sessions and downlinks.

The feature controls the display backlight; it is not ESP32 deep sleep.
