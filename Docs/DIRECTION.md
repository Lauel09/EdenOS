# Direction

What EdenOS is for, who it serves first, and how to choose what to work on.
This page states goals. [Status](Status.md) and the
[App Scoreboard](fleet/APP-SCOREBOARD.md) show what works today.

## In one line

**The Mac way of working, with the Mac apps you rely on, on hardware you
choose, with nobody else in control.**

## Why people wanted macOS on a PC

People built Hackintoshes for a mix of reasons. EdenOS can meet some of them.

| What they needed | Can EdenOS offer it? |
| --- | --- |
| Apps made only for the Mac, from independent developers | Yes. This is the main goal. |
| A Unix system with a Mac desktop, `brew`, and Cmd kept apart from Ctrl | Yes. |
| One calm desktop where everything matches | Yes. |
| Hardware they can choose, repair and upgrade | Goal. EdenOS runs in QEMU today. |
| Final Cut Pro, Logic Pro, Xcode, iMessage | No. These are Apple's own apps. |

## Who comes first

1. **Everyday laptop users and developers.** They need a browser, files, text,
   a terminal and a desktop that stays out of the way.
2. **Musicians and audio engineers**, once sound is reliable at low delay on
   real hardware.
3. **3D, video and local AI users**, once a discrete graphics card works.

A later group does not take work away from an earlier one.

## What makes EdenOS different

- **A desktop of its own.** Harmony and its window server, SkyLightServer, are
  written for EdenOS and follow the Mac model. They do not use Wayland or X11.
- **macOS is the test.** A behaviour is measured on macOS first, then on EdenOS.
- **Desktop first.** EdenOS follows the Mac where it works well on a computer, not
  where it copies the phone. System Settings opens as a grid that shows every
  page at once, in every theme. It is not a scrolling sidebar.
- **The owner is in charge.** No telemetry, no upsells, no block on the apps or
  drivers the owner chooses to run.

An open Darwin system and support for more graphics cards are not unique.
[PureDarwin](https://github.com/PureDarwin/PureDarwin) offers both. The
difference has to come from the desktop, the apps and the finish.

## How to choose work

1. **Mac-only apps first.** iTerm2, CotEditor and Hex Fiend say more about
   EdenOS than apps that also run on Linux, such as Firefox, VLC and VSCodium.
   Those still count, but come second. Add a notes app, a launcher and a design
   app to the scoreboard.
2. **One laptop, done properly.** Sleep and wake, Wi-Fi, trackpad, battery life
   and sharp text on one real machine come before support for many machines.
3. **Test the way of working.** Cmd and Ctrl, the menu bar, column view, Glance
   on the space bar, and `brew` each need a test, like any other feature.
4. **Measure calm.** Set and test limits for dropped frames, wake time and
   memory use. The system shows no pop-up the user did not cause.

## The main risk: Intel software

EdenOS supports arm64 and x86_64, but Mac software is leaving Intel. macOS 26 is
the last version for Intel Macs. Homebrew has
[stopped building Intel packages](https://docs.brew.sh/Support-Tiers) and will
stop running on Intel in or after September 2027.

An x86_64 laptop will therefore see fewer new Mac apps each year. Before EdenOS
promises x86_64 laptops to everyday users, it needs an answer to two questions:

- Who builds and hosts x86_64 packages after Homebrew stops?
- Which apps still ship for Intel, or can be built from source?

## What EdenOS does not promise

- Apple's own apps and services.
- Every Mac app. The scoreboard names the ones that are tested.
- Real hardware support before it is proven on a real machine.
