---
name: bomb2k5
description: The laboratory of Smart Bomb's main menu, with a bomb open on the bench
colors:
  bronze-wall: "#443a30"
  bench: "#1f1f20"
  bench-raised: "#302f2e"
  well: "#171717"
  drawer: "#322a22"
  text: "#f6f1ea"
  text-soft: "#e2d6c8"
  text-quiet: "#bfb4a8"
  edge: "#6d6055"
  rule: "#85745f"
  display-amber: "#e6ab27"
  display-amber-lit: "#f4c04a"
  display-ink: "#2a1c04"
  display-frame: "#0d0e0f"
  copper: "#ff9350"
  copper-lit: "#ffb283"
  copper-ink: "#2b1204"
  dusk-rose: "#6a4a60"
  dusk-violet: "#493f5c"
  dusk-blue: "#35405e"
  tube: "#28585d"
  tube-dark: "#173539"
  tube-light: "#3f7d80"
  wire-red: "#e2402f"
  wire-blue: "#4a8df0"
  wire-green: "#7cc243"
  ok: "#8fdc9a"
  error: "#ffab9c"
typography:
  display:
    fontFamily: "system-ui, -apple-system, Segoe UI, Roboto, Helvetica Neue, Arial, sans-serif"
    fontSize: "2.1rem"
    fontWeight: 850
    lineHeight: 1
    letterSpacing: "-0.035em"
  headline:
    fontSize: "1.65rem"
    fontWeight: 850
    lineHeight: 1.1
    letterSpacing: "-0.025em"
  title:
    fontSize: "1.25rem"
    letterSpacing: "-0.01em"
  play:
    fontSize: "1.45rem"
    fontWeight: 850
  body:
    fontSize: "15px"
    lineHeight: 1.5
rounded:
  sm: "5px"
  md: "10px"
  display: "9px"
  window: "16px"
components:
  button-play:
    backgroundColor: "{colors.display-amber}"
    textColor: "{colors.display-ink}"
    typography: "{typography.play}"
    rounded: "{rounded.display}"
    height: "66px"
  button-play-hover:
    backgroundColor: "{colors.display-amber-lit}"
    textColor: "{colors.display-ink}"
  button-accent:
    backgroundColor: "{colors.copper}"
    textColor: "{colors.copper-ink}"
  button:
    backgroundColor: "{colors.bench-raised}"
    textColor: "{colors.text}"
  option-row:
    backgroundColor: "{colors.well}"
    textColor: "{colors.text}"
  tab:
    backgroundColor: "{colors.drawer}"
    textColor: "{colors.text-soft}"
    height: "44px"
---

# Design System: bomb2k5

## Overview

**Creative North Star: "The bomb on the bench"**

Two places of the game make the whole theme, called "lab". The page is the bronze laboratory behind the main menu: warm, dim, metal and wood. The window where the game runs is the inside of a bomb: a violet dusk framed by petrol-blue tubes. What works or is ready lights up like the amber display of the modules.

The owner chose it on 2026-12-24 after rejecting other themes: too aggressive, or lifeless. This one takes its colours from the screens of the game, not from an idea about bombs. The structure of the page is not part of the theme: it is that of hell2k's portal and is not to be changed here (`PRODUCT.md`).

The values are in `web/themes/lab.css` for the page and in `Look.java` for the Android app. A test keeps the three together: change them in the same commit.

**Key Characteristics:**
- Warm page, cool window: the game's place is always the only violet one.
- Amber means ready, running or done.
- Flat panels with a thin edge, no floating cards.
- Everything is drawn by us, in CSS or SVG. No picture of the game.

## Colors

Dark bronze and near-black metal, with one strong light.

### Primary
- **Display Amber** (`--lcd`, `--play`): Play, the state of the game, a finished step, the field for a name. Always with Display Ink on it and Display Frame around it.

### Secondary
- **Copper** (`--accent`): links, focus, and the main button of a window that is not Play.

### Tertiary
- **Dusk** (`--dusk`): three colours, rose to violet to blue, only inside the window of the game.
- **Tubes** (`--tube`, `--tube-dark`, `--tube-light`): only its frame.
- **Wires**, red, blue and green, with the amber striped tape: only the four bars of the Memory Card (story, challenges, arcade, records). The first step wears the blue until the ISO is there.

### Neutral
- **Bronze Wall** (`--bg`): the page. It darkens towards its sides.
- **Bench**, **Bench Raised**, **Well**, **Drawer** (`--panel`, `--panel-alt`, `--well`, `--tab`): panels, buttons, hollow rows, closed tabs.
- **Text**, **Text Soft**, **Text Quiet** (`--text`, `--text-2`, `--muted`), **Edge** and **Rule** (`--border`, `--rule`).

### Named Rules
**The One Light Rule.** Amber is a state, not a decoration. If nothing is ready, running or done, there is no amber.

**The No Green Rule.** The first version had a green LCD: it was the one thing the owner did not like. Green stays in one wire and in the messages of success.

## Typography

**Font:** the one of the system. No web fonts: the page asks nothing of other sites.

**Character:** heavy and close-set where it names something, plain everywhere else.

### Hierarchy
- **Display** (850, 2.1rem, 1): the name of the project, 1.55rem on a phone.
- **Headline** (850, 1.65rem, 1.1): the sections.
- **Title** (1.25rem): the steps. Windows use 1.35rem.
- **Play** (850, 1.45rem, 1.9rem when the game is ready).
- **Body** (15px, 1.5): 74 to 78 characters at most.

On Android the headings use `sans-serif-black`.

## Layout

One column of 900px in a page of 1020px. The two steps stand side by side with a wire between them, one above the other below 780px. Below 560px the header and the bar under the game get tighter. What is touched is at least 44px high on the page and 48dp on Android. In full screen the bar floats over the game in a single row.

On Android the order is the same, in one column of a readable width in the middle of large screens.

## Elevation & Depth

No shadows. Depth is material: hollow rows are darker than their panel, raised buttons lighter, and the display has a thick black frame. Only the windows over the page keep the shadow and the blurred background of hell2k's.

## Shapes

- 10px for panels, 5px for small parts, 9px for the display and Play, 16px for the upper corners of the game's window.
- The frame of the display is 3 to 5px, solid, never a glow.
- The tubes are a slanted stripe of the three petrol blues, 12px thick, 8px on a phone. They go away while the game runs.

## Components

- **Play**: a lit display. Disabled it is the same display switched off, dark olive with pale letters, still readable.
- **Status**: a small display in the bar. An error turns it pale red.
- **Steps**: a square socket for each number; its edge goes amber when the step is done, and so does the wire that leads to Play.
- **Ring**: when all is ready, the broken circle of the main menu closes around Play in 0.9 seconds. Without motion if the system asks for less.
- **Options**: rows in a well, with the name, one line that explains, and the control on the right.
- **Name of the profile**: a display to write in, with "Player" as a hint.
- **Over the game on Windows**: the settings and the keyboard for the name use the letters of SDL, a dark plate and an orange of their own (`overlay.cpp`). They belong to the picture of the game, not to this theme.

## Do's and Don'ts

- **Do** look for a colour in the game before inventing one.
- **Do** change `lab.css`, `Look.java` and this file together.
- **Do** keep the focus visible and the text at 4.5:1 or more; `tests/test_web_page.py` measures it.
- **Don't** use pictures, logos or sounds of the game.
- **Don't** add hazard stripes, skulls, countdowns or red alarms: the owner found that kind of theme too aggressive.
- **Don't** use the dusk or the tubes outside the window of the game.
- **Don't** move or rename parts of the page for the sake of the theme.
