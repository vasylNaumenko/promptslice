# Changelog

What changed for someone using PromptSlice, newest first. Each version's entry
is also the top of its page on the [releases page](https://github.com/vasylNaumenko/promptslice/releases).

## [0.2.0] — 2026-12-04

Everything made with 0.1.0 — settings, batch folders and their notes, projects
with the plugin in them — opens as before.

### Fixed

- Closing the plugin window while the API key dialog was open could crash the
  host.
- A `config.json` broken by a hand edit was replaced with defaults, and the API
  key in it was lost. It is now kept as `config.broken.json`, and the status line
  says so.
- A cut that failed to write could leave an empty wav in the row, ready to be
  dragged into a project.
- In a folder where every name from `cut` to `cut (999)` was taken, a new cut
  was written over an existing file. It is refused instead.
- The audio thread read state the window replaces whenever a take opens. No
  symptom was ever reported; it is gone anyway.

### Security

- `config.json`, which holds the API key, is readable by its owner only on
  macOS. A file 0.1.0 left readable is tightened on the next launch.
- Requests carrying the API key no longer follow HTTP redirects, so the key
  cannot be passed on to another address.
- A settings file or batch note larger than 64 KB is not read. An oversized
  `config.json` is set aside like a broken one.
- Batch folder names drop control characters and a leading dot taken from the
  prompt.
- Each release zip has a SHA-256 checksum beside it, and the build fetches JUCE
  by commit rather than by tag.

### Changed

- The window opens on the current batch's settings — takes, length, follow
  prompt — rather than on fixed defaults.

## [0.1.0] — 2026-08-15

The first release. Describe a sound, get several takes from ElevenLabs, play,
mark and cut them, and drag the pieces into the host. VST3, AU and standalone
for macOS; VST3 and standalone for Windows.
