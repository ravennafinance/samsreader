# Reading Challenge (samsreader prototype)

A yearly reading challenge on the e-reader itself: **20 book pages a day on average**, tracked on the lock screen
with a cat that gets tired when you haven't read yet. Terms are defined in [GLOSSARY.md](../GLOSSARY.md);
decisions are recorded in [docs/adr/](adr/).

## What's in the prototype

![Approximate lock screen mockup (real fonts and spacing differ slightly)](challenge-screen-mockup.png)

| Feature | Where |
| --- | --- |
| Pages counted in **Standard Pages** (250 words each), only forward progress past the furthest point in a book, a page must stay on screen for 2 s | EPUB reader |
| **Lock Screen**, loud while today is open: the cat inside a progress ring, `8 / 20` pages today, nudge text, the last 7 days, the current book with streak and balance | Sleep screen mode "Reading Challenge" |
| **Lock Screen**, calm once today is done or covered: cat, today's pages, streak, balance, year total, book cover and the **Year Grid** (white = missed, grey = covered by credit, black = read, black with dot = read and credit refilled) | same |
| After 21:00 with today still open: the screen is inverted (black) | same |
| **Suggested Stop**: "Read to the end of the chapter (24 pages)" when the chapter ends within 1.5× the remaining pages | same |
| **Live Lock Screen**: the device wakes itself at 04:00 (new day + time sync), 17:00 and 21:00 (only if today is still open) to redraw | X4 on battery, experimental |
| **Reading Strip**: `Today 12/20` in front of the page counter in the status bar | Reader status bar |
| **Reading Challenge hub** on Home (first menu item; also in Settings → General): Year · Reading stats · Challenge settings · Sync clock | Home |
| **Year screen**: tabs Status (Year Grid), Pages (shades: 0 / 1–19 / 20–39 / 40+) and Books (Book Timeline); earlier years via Confirm or the side buttons | Hub → Year |
| **Stats Screen**: last 14 days as bars, year total, forecast, balance, streak (and best), books finished, reading time, speed | Hub → Reading stats |
| Web stats: year heatmap + CSV download | File Transfer → open `http://<device-ip>/challenge` |
| Settings: pages per day, words per page, credit cap (days), day start hour, evening and late nudge hours, live lock screen. Changes apply from today on; past days keep their outcome | Hub → Challenge settings (on/off stays in Settings → General) |

Not yet built: the Year Review screen on 1 January (the data is saved for it), and a "done for today" popup while reading
(the status bar shows `Today done!` instead).

## Updating from an earlier prototype

Your challenge data carries over. Before updating, copy `/.crosspoint/challenge/` off the SD card (File Transfer) as a backup: the new year file can't be read by older firmware, so going back to an older build would restart the year.

The Book Timeline only knows about reading from this version on.

## Flashing

### From your phone (no PC)

1. On your phone, download `samsreader-x4-<sha>.bin` from the repo's **Releases** page (the newest "samsreader prototype").
2. On the reader, start **File Transfer**. Open the address it shows in your phone's browser and upload the `.bin` file.
3. On the reader, go to **Settings → General → SD Card Firmware Update** and pick the file. The reader checks it, asks you to confirm, flashes it and restarts.
4. **Going back:** do the same with an official CrossPoint `.bin` from the CrossPoint releases page. Keep that file on the SD card before you start, just in case.
5. **If the new firmware doesn't start properly:** hold **UP + POWER** at boot for recovery mode, which opens the SD Card Firmware Update directly. If even that doesn't work, you need a PC with USB (see below).

### With a PC

1. Get the firmware:
   - **GitHub:** go to the repo's **Releases** page and download `samsreader-x4-<sha>.bin` from the newest "samsreader prototype" pre-release. You can also get it from the **Actions** tab, "samsreader prototype build" run, artifact.
   - **Local build:** `pio run -e default` builds `.pio/build/default/firmware.bin`.
2. Flash it the same way you installed CrossPoint:
   - **Web flasher** (crosspointreader.com): choose the local/custom firmware file option.
   - **USB:** `esptool.py --chip esp32c3 write_flash 0x10000 samsreader-x4-<sha>.bin`.
   - Your books, settings and progress on the SD card are kept.
3. **Going back:** flash a normal CrossPoint release the same way. The challenge files in `/.crosspoint/challenge/` are simply ignored.
4. **If it doesn't boot:** hold **UP + POWER** at boot for recovery mode, or flash over USB.

## First-time setup (important on the X4)

The X4 has no clock chip, so the challenge needs the time from the internet once:

1. **Settings → General → Clock**: set your timezone (Europe/Amsterdam), then **Sync**. This connects to Wi-Fi.
   Any later Wi-Fi use (file transfer, sync) also refreshes the clock.
2. **Settings → Display → Sleep screen**: choose **Reading Challenge**. Existing settings keep your old sleep screen, so you have to switch it once.
3. Check **Reading Challenge → Challenge settings**: 20 pages, 250 words/page, credit 2 days, day starts at 4, nudges at 17 and 21, live lock screen on.

The challenge starts on the first day it has a clock. The year target is prorated, so starting on 29 November means 33 days × 20 = 660 pages.

## Test checklist

Use a USB serial monitor (115200) if you can: log tags `CHL` (challenge), `LLS` (live lock screen), `CLK` (clock).

**Basics**
- [ ] After the clock sync, put the device to sleep. The lock screen shows the cat, `0 / 20` and today's date.
- [ ] Read a few pages forward (≥ 2 s each). The status bar shows `Today 1/20`, `2/20`, … About 1 Standard Page is credited per 250 words, so a screen page is usually less than a book page.
- [ ] Page back, then forward again: re-read pages add nothing.
- [ ] Jump via the table of contents: the jump itself adds nothing. Reading forward from the new spot counts.
- [ ] Reach 20: the status bar shows `Today done!`. Sleep: the cover appears with a strip at the bottom.
- [ ] **Reading Challenge → Reading stats** shows the bars and figures; **Year** shows the grid, the Pages shades and the Books timeline.
- [ ] With File Transfer running, `http://<ip>/challenge` shows the heatmap, and the CSV downloads.

**Escalation** (quick test: change the nudge hours to the current hour and the next one)
- [ ] Evening nudge hour reached with today open: tired cat, "… pages to go tonight".
- [ ] Late nudge hour: inverted (black) screen, "Still … pages to go!".
- [ ] After a missed day: sad cat, "Behind by … pages".

**Live Lock Screen** (X4 on battery)
- [ ] Sleep with live lock screen on. The serial log shows `Timer wake armed in N min`.
- [ ] Set the evening nudge to a few minutes from now: the screen redraws by itself at that time, without the home screen showing.
- [ ] The power button still wakes it normally, also while it is redrawing.
- [ ] **Freeze test:** while it sleeps with a timer armed, plug in USB, then unplug it. The next timer wake must still happen and the power button must still work. If it freezes, unplug and hold power for about 10 s, then report it.
- [ ] Leave it overnight: the 04:00 wake syncs the time (`Time sync ok`), and the day turns over.
- [ ] Battery: after a few days, copy `/.crosspoint/challenge/battery.csv` from the SD card (one line per timer wake: `epoch,live,millivolts,percent,wakeMinutesArmed`). Expected drain is roughly 0.2–0.3 %/day on top of normal use. That is an estimate, nobody has measured it yet.
- [ ] Turning **Challenge: live lock screen** off restores the stock power-off sleep.

## Files on the SD card

| Path | Content |
| --- | --- |
| `/.crosspoint/challenge/year.bin` | This Challenge Year: words per day, books finished, reading time |
| `/.crosspoint/challenge/books/<hash>.bin` | Per-book high-water mark (furthest point read) and finished flag |
| `/.crosspoint/challenge/context.bin` | Last book title and chapter estimate for the Suggested Stop |
| `/.crosspoint/challenge/review.bin` | Last year's data for the Year Review (after 1 January) |
| `/.crosspoint/challenge/battery.csv` | Live Lock Screen battery log |

Deleting `/.crosspoint/challenge/` resets the challenge.

## Known limitations

- **The X4 clock after a power-off:** if the battery runs empty, the date is wrong until the next Wi-Fi sync. The screen then shows "(clock ?)", and pages read before the sync count for the last known day.
- **Words per screen page** are counted from the laid-out text. Pages with images count as few words.
- **Changing the font size** changes the page boundaries. Credit always uses the position in the text, so nothing is counted twice, but a page can be partly re-read without credit.
- **The cat** is drawn in black and white and only in portrait orientation (the lock screen is always portrait).
