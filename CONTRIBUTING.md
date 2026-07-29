# Contributing

Thanks for wanting to help out! This is a small, friendly hobby project and
contributions of every size are welcome — a typo fix is just as valuable as a
new feature. You do **not** need to be an embedded expert; documentation,
testing on real hardware, and bug reports are genuinely useful.

Everything here is **MIT licensed** (see [`LICENSE`](LICENSE)). By contributing
you agree that your changes are released under the same license. There is no CLA
to sign and no paperwork.

## Ways to contribute

- **Report a bug or suggest an idea** — open an [issue](../../issues). A short
  description, what you expected, and what happened is plenty.
- **Improve the docs** — the guides in [`docs/`](docs/) and the
  [`README`](README.md). Fixing an unclear sentence is a great first
  contribution.
- **Test on hardware** — most changes here are only build-verified. Flashing a
  branch to a real T-Deck and reporting what you see is hugely helpful. Please
  say which board revision you used.
- **Write code** — bug fixes and features via a pull request (see below).
- **Share config** — a tile-server entry, a POI file, or a payload decoder that
  worked for you.

## Quick start

You only need [PlatformIO Core](https://platformio.org/install) — no full IDE
required.

```bash
# 1. Fork the repository on GitHub, then clone your fork
git clone https://github.com/<your-username>/<repo>.git
cd <repo>

# 2. Create a branch for your change
git checkout -b fix-gps-baud

# 3. Build (downloads the pinned libraries on the first run)
pio run

# 4. Flash it to a device if you have one
pio run -t upload
pio device monitor -b 115200
```

Then commit, push to your fork, and open a pull request against `main`.

## Before you open a pull request

- **It must build.** Run `pio run` and make sure it finishes with `SUCCESS`.
  Please mention in the PR whether you also tested on real hardware, and on
  which board — "build only" is an honest and acceptable answer.
- **Match the surrounding style.** Two-space indentation, and comments that
  explain *why* something is done, not *what* the line does. Look at a nearby
  file and follow its conventions rather than introducing a new one.
- **Keep it focused.** One logical change per pull request is much easier to
  review than a large mixed one. Unrelated cleanups are welcome — just in their
  own PR.
- **Update the docs** if you change behaviour a user can see (a new control, a
  moved menu entry, a changed default).
- **Describe what and why.** A couple of sentences on what the change does and
  why is more useful than a long diff on its own. Link the issue it fixes if
  there is one.

The firmware stamps the exact git revision into its version string (for example
`1.0.0+4bea9d7`, with a `-dirty` suffix when the working tree has uncommitted
changes), so committing your work before flashing keeps that identifier
meaningful when you report results.

## Where things live

A quick map so you know where to look; the
[architecture guide](docs/architecture.md) has the full picture.

| Area | Files |
|---|---|
| LoRaWAN radio | `src/LoRaWanService.*` |
| User interface (LVGL) | `src/Ui.*`, `include/UiLayout.h` |
| Offline map | `src/MapService.*` |
| GPS / tracker | `src/GpsService.*` |
| Wi-Fi and web UI | `src/WifiWebService.*` |
| Persistent storage | `src/ConfigStore.*`, `src/PacketLog.*` |
| Pins and board metrics | `include/BoardConfig.h` |

## Code of conduct

Be kind and assume good intent. We are all here in our spare time. Harassment or
hostility is not welcome; maintainers may edit, lock, or remove contributions
that violate this.

## Questions

Not sure where to start or whether an idea fits? Open an issue and ask — a
question is a perfectly good reason to open one.
