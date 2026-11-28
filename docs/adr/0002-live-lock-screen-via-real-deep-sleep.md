# Live Lock Screen keeps the X4 powered in deep sleep

On battery, the X4 normally "sleeps" by cutting its own power, which allows no timed wake and loses the clock. For the **Live Lock Screen** we keep the power latch held so the ESP32-C3 truly deep-sleeps. It wakes on a timer only at rollover and **Escalation** moments, and syncs the time over Wi-Fi once a day at rollover, correcting the internal RC clock's drift in between. We build on upstream PR #3820 (timer wake for deep sleep) rather than writing our own. The estimated cost is 1–2 mAh/day against a 650 mAh battery, but it is unmeasured on the X4, so the feature sits behind a setting and logs battery voltage at each wake to measure the real drain.

## Consequences

- Holding the latch may freeze the X4 when USB is plugged in during sleep (suspected in upstream PR #3082). This must be tested, and USB-detect (GPIO20) should be armed as a wake source.
- After a full power loss the time is unknown until the next Wi-Fi sync. Pages read meanwhile go to the **Reading Day** of that sync, and **Escalation** is suspended.
