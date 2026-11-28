# Reading Challenge

A yearly reading challenge tracked on the e-reader itself: read a set number of book pages per day on average, with progress shown on the lock screen.

## Measuring reading

**Standard Page**:
A fixed amount of text (250 words by default) that stands in for one printed book page, independent of font size or screen layout.
_Avoid_: page (unqualified), book page

**Screen Page**:
One screenful of text on the e-reader; its size in **Standard Pages** varies with font and layout.
_Avoid_: e-ink page, page (unqualified)

**Read Pages**:
**Standard Pages** credited by moving forward past the furthest point previously reached in a book; re-reading and jumps earn nothing. Only EPUB books earn **Read Pages**.
_Avoid_: pages turned, progress

## The challenge

**Challenge Year**:
One calendar year of the challenge, 1 January to 31 December. A year joined partway through has a proportionally smaller **Year Target**.
_Avoid_: challenge period, season

**Daily Target**:
The number of **Standard Pages** due per day (20 by default).
_Avoid_: quota, goal

**Year Target**:
The **Daily Target** times the number of days in the **Challenge Year** (7,300 for a full year).

**Year Review**:
A one-time summary of a finished **Challenge Year**, shown after it ends. The **Balance** then resets to zero.

**Reading Day**:
A day of the challenge, running from the rollover time (04:00 by default) to the next rollover, so late-night reading counts for the evening before.
_Avoid_: day (unqualified), calendar day

**Balance**:
**Read Pages** minus pages due so far in the **Challenge Year**. Negative means behind (catching up is always allowed); positive means ahead, never more than the **Credit Cap**.
_Avoid_: score, surplus, deficit, streak freeze

**Credit Cap**:
The most a **Balance** can be ahead: 40 **Standard Pages** (two **Daily Targets**) by default; **Read Pages** beyond it still count in stats but earn no credit.

**Covered**:
A **Reading Day** that falls short of its **Daily Target** but still ends with a **Balance** of zero or more; it counts as on track but looks different from done.

**Streak**:
The number of consecutive **Reading Days** that were either done (**Daily Target** read that day) or **Covered**.

## The lock screen

**Challenge Screen**:
The lock screen showing today's progress, **Balance**, **Streak** and the **Mascot**.
_Avoid_: sleep screen, home screen, dashboard

**Suggested Stop**:
Where the **Challenge Screen** tells you to read up to tonight: the end of the current chapter if it's within 1.5× the remaining **Daily Target**, otherwise just the remaining pages. It only shapes the suggestion; credit is always the **Read Pages**.

**Mascot**:
The cat on the **Challenge Screen** whose **Mood** reflects how the challenge is going.

**Mood**:
One of the **Mascot**'s five states: thriving, happy, waiting, tired, sad.

**Escalation**:
The **Challenge Screen** getting more urgent over a **Reading Day** that is neither done nor **Covered**: calm, then tired in the evening, then urgent late at night, then sad once the day is missed.

**Live Lock Screen**:
The **Challenge Screen** redrawing itself at **Escalation** moments and at rollover without a button press.

## Stats

**Stats Screen**:
The on-device overview of the challenge: recent days as bars, forecast, books finished, reading time and speed. A fuller version, including a year heatmap and CSV export, is on the web interface.
_Avoid_: dashboard

**Reading Strip**:
The challenge progress shown while reading (today's **Read Pages** against the **Daily Target**), with a brief notice when the target is reached.
