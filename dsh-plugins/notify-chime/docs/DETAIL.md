# Completion chime

Plays a short two-note chime in the browser when the agent finishes a turn and
waits for your input.

## What it does

The plugin registers an invisible component in the session header. It reads the
session's `running` flag and, on the transition from running to idle, plays a
synthesized figure: A5 (880 Hz) then D6 (1174.66 Hz), sine waves, 12 ms attack,
240 ms exponential decay, peak gain 0.09. Nothing is downloaded and no audio
file is shipped.

## Limitations

- Browsers keep an audio context suspended until the page is touched. The first
  chime can stay silent if the tab has never been clicked or typed in; the
  context is resumed on the first pointer or key event.
- The sound plays where the Web GUI is open, not on the machine that runs the
  host.
- There is no volume or on/off switch yet; disable the plugin to silence it.
