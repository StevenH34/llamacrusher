# Release checks in real hosts

The unit tests and plug-in validators don't replace a session in a real DAW. Before a release, build and test the installer as described under [Packaging](../README.md#packaging), then run through this list in Logic Pro (AU) and Ableton Live (VST3) on Apple Silicon.

`scripts/package.sh` doesn't run `auval` or pluginval, so run those separately.

## Loading it

- **Logic Pro:** the AU is a MIDI-controlled effect. Load it in the instrument slot of a software instrument track, under AU MIDI-controlled Effects, and choose the audio source from the plug-in window's Side Chain menu. Set the source track's output to No Output so you don't hear the dry signal as well. MIDI sent to the instrument track reaches the plug-in.
- **Ableton Live:** load the VST3 on an audio track. For MIDI Learn, route a MIDI track to the plug-in.

## Checklist

- [ ] The plug-in scans and appears as LlamaCrusher by StevenH34, in the place described above.
- [ ] Audio passes through, and each module audibly does something.
- [ ] Host automation of Cutoff and Amount produces no zipper noise. Host bypass works.
- [ ] The host's preset menu, where it has one, and the plug-in's ◀ ▶ select the same programs and stay in step.
- [ ] Saving, closing and reopening the session restores the sound, current program, renamed programs, MIDI mappings and window size.
- [ ] MIDI Learn: right-click a knob, choose MIDI Learn, move a controller, and the knob follows it.
- [ ] Resizing the window works and stays crisp. At 150% and 250%, every menu item is visible and clickable.
- [ ] The Load and Save dialogs open and work from inside the host.
- [ ] CPU stays low at 44.1–192 kHz, and nothing glitches at 32 and 2048 sample buffers.
