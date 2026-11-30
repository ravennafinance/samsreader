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
The number of **Standard Pages** due on a **Reading Day** (20 by default). Changing it, the **Credit Cap** or the page size applies from that day on; past days keep the outcome they had.
_Avoid_: quota, goal

**Year Target**:
The sum of the **Daily Targets** of all days in the **Challenge Year** (7,300 for a full year at 20).

**Year Review**:
A one-time summary of a finished **Challenge Year**, shown after it ends. The **Balance** then resets to zero.

**Reading Day**:
A day of the challenge, running from the rollover time (04:00 by default) to the next rollover, so late-night reading counts for the evening before.
_Avoid_: day (unqualified), calendar day

**Balance**:
**Read Pages** minus pages due so far in the **Challenge Year**. Negative means behind (catching up is always allowed); positive means ahead, never more than the **Credit Cap**.
_Avoid_: score, surplus, deficit, streak freeze

**Credit Cap**:
The most a **Balance** can be ahead: two **Daily Targets** (40 **Standard Pages**) by default; **Read Pages** beyond it still count in stats but earn no credit.

**Covered**:
A **Reading Day** that falls short of its **Daily Target** but still ends with a **Balance** of zero or more; it counts as on track but looks different from done.

**Streak**:
The number of consecutive **Reading Days** that were either done (**Daily Target** read that day) or **Covered**.

## The lock screen

**Lock Screen**:
What the reader shows while asleep: the **Mascot** and today's progress. While today is open it is loud (big page count, nudges); once today is done or **Covered** it is calm (**Mascot**, current book's cover, **Year Grid**).
_Avoid_: Challenge Screen, sleep screen, homescreen

**Year Grid**:
The **Challenge Year** at a glance: one cell per **Reading Day**, days of the month as rows and months as columns. A cell is white when **Missed**, grey when **Covered**, black when done, and black with a dot when **Refilled**.
_Avoid_: heatmap, calendar

**Missed**:
A **Reading Day** that fell short of its **Daily Target** and ended with a negative **Balance**.

**Refilled**:
A done **Reading Day** that ends with the **Balance** at the **Credit Cap**: the most a day can achieve.

**Suggested Stop**:
Where the **Lock Screen** tells you to read up to tonight: the end of the current chapter if it's within 1.5× the remaining **Daily Target**, otherwise just the remaining pages. It only shapes the suggestion; credit is always the **Read Pages**.

**Mascot**:
The cat on the **Lock Screen** whose **Mood** reflects how the challenge is going.

**Mood**:
One of the **Mascot**'s five states: thriving, happy, waiting, tired, sad.

**Escalation**:
The **Lock Screen** getting more urgent over a **Reading Day** that is neither done nor **Covered**: calm, then tired in the evening, then urgent late at night, then sad once the day is missed.

**Live Lock Screen**:
The **Lock Screen** redrawing itself at **Escalation** moments and at rollover without a button press.

## Stats

**Stats Screen**:
The on-device overview of the challenge: recent days as bars, forecast, books finished, reading time and speed. A fuller version, including a year heatmap and CSV export, is on the web interface.
_Avoid_: dashboard

**Reading Strip**:
The challenge progress shown while reading (today's **Read Pages** against the **Daily Target**), with a brief notice when the target is reached.

## Home

**Home**:
CrossPoint's main menu with recent books and the menu buttons. Not the **Lock Screen**.
_Avoid_: homescreen

**Book Timeline**:
The **Challenge Year** per book: on which **Reading Days** each book earned **Read Pages**, shown as one bar per book.

**Challenge Hub**:
The **Home** entry "Reading Challenge", holding everything challenge-specific: the **Year Grid** in full, the **Stats Screen**, the challenge settings and the clock sync.
