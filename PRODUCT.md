# Product

<!-- impeccable:product-schema 1 -->

## Platform

adaptive

## Users

People who own the PSP game *Smart Bomb* and want to play it on the device they have. They arrive from a link or a post, or they have already chosen their ISO once and come back to play.

## Product Purpose

The web portal runs the player's own copy of the game in the browser, with no install. The Android launcher does the same on a phone. A first-time visitor chooses the ISO and plays; a returning one only presses Play.

## Positioning

The game runs on an open-source PSP runtime, on the player's own copy. The site and the packages contain no game data. The ISO is never sent anywhere.

## Operating Context

- **The user experience is not to be invented.** The owner decided on 2026-12-24 that it comes from the specification of the hell2k portal (`docs/WEB_PORTAL.md` in that repository): same structure, states, sections and wording. Only the theme belongs to this project.
- States: loading, setup (choose the ISO, play), ready (Play first), running.
- Sections, in order: header with Memory Card, Download and GitHub; notice for Firefox; stage and toolbar; Memory Card (Status, E2EE Sync, ZIP File); Controls and About; native downloads; developer log; footer with links and donations.
- The Android launcher uses the same colours, names and groups of options.

## Capabilities and Constraints

- Memory Card Sync is wanted on every version, encrypted end to end, through relay-save-now, the service shared by the owner's projects. Without its address the tab is hidden.
- Plain HTML, CSS and JavaScript. No framework, no web fonts, no requests to other sites except the relay when the player uses it.
- **No game imagery** on the portal: no screenshots, sprites or logos. Icons and drawings are original.
- English only.

## Brand Commitments

- Name: **bomb2k5**. The game is *Smart Bomb* (`ULUS-10016`). The project is unofficial and must not imply endorsement.
- License: AGPL-3.0-only. Version from the `VERSION` file.
- Donations through the author's PayPal link, for the project's own code only.

## Evidence on Hand

No testimonials, user counts or press exist, and none may be invented.

## Product Principles

1. Play is the product: every state is one obvious action away from the game.
2. Explain only what blocks playing.
3. Say plainly what stays on the device.
4. The look comes from the world of the game, redrawn from scratch.

## Accessibility & Inclusion

Usable by keyboard with visible focus, text contrast at least 4.5:1, reduced motion respected.
