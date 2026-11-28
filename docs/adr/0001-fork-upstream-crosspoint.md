# Fork upstream CrossPoint as a small, rebasable change set

The challenge lives in a fork of upstream CrossPoint Reader (crosspoint-reader/crosspoint-reader), not in a plugin and not in the Razor-Crest fork. Upstream's SCOPE.md leaves stats to forks, so this will never be merged upstream. Plugins can't draw on the device; they could only download a server-rendered `sleep.bmp` over Wi-Fi at each sleep, which ties the feature to a server and to Wi-Fi coverage. We keep the fork as a thin layer (a lock-screen mode, a page counter, a challenge file on the SD card) so the very active upstream stays easy to merge.

## Considered Options

- **Plugin + server**: no firmware changes, but it needs a server and Wi-Fi at every sleep.
- **Razor-Crest fork**: has stats already, but it's a second-order fork with its own merge burden.
