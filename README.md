# README

A pack for [open-field](https://github.com/LaP0573/open-field) on the OP-1 Field (OS 1.7.3). In tape mode, hold **shift + left arrow** or **shift + right arrow** to keep jumping, as if you were tapping the keys. A single tap works as before.

- The first repeat comes after 400 ms, then one every 150 ms. Change `FIRST_MS` and `NEXT_MS` in `src/tape_jump_hold.cpp`.
- Releasing the arrow or shift stops it, as does leaving the tape, a page of a pack or of the base, the power popup or disk mode. Press the arrow again to start over.
- The other arrow takes over when pressed.

## In a playing loop

While a loop plays, shift + arrow does something else on the stock unit: it does not move the playhead but marks where the loop will move to, one loop length left or right, and the tape view changes scale to show both places. Press **play** to move the loop there. Holding repeats that too, so each repeat moves the mark one more loop length. A long hold goes far: let go early, or press the other arrow to bring the mark back.

## What it needs

It needs `base.pack` (level 4) and changes no place of the firmware. It calls three firmware functions and reads the key queue's state by OS 1.7.3 address; the pack's header names that firmware, so the loader leaves the pack out on any other.

**Tested:** version 2 on one OP-1 Field by its owner: taps and holds, stopped, playing, past the tape's recorded end and in a playing loop; letting go of shift or the arrow first; changing arrow; changing mode, playing notes and recording during a hold; shift held at power-on; the recording unchanged afterwards. All as expected. **Not tested on a unit:** the install page's confirm page appearing during a hold (tested on a computer only), and use beside other packs that take shift + arrow.

If another pack takes shift + arrow before this one sees it, nothing repeats. If one takes it after, it gets the repeats as presses.

## Install

Copy `tape-jump-hold.pack` into `packs/` in disk mode and restart, or add it with **+** on the install page (required on macOS). If the unit still starts normally, remove it from the install page's packs section. If not, hold **help** while powering on to start without packs, then delete the file from `packs/` in disk mode. On a Mac that needs an MTP client such as OpenMTP, because Finder does not show the unit and the install page cannot connect in that start.

Each hold that repeated writes one line to the unit's log, tagged `tape-jump-hold` (32 at most per start).

## Build

You need an open-field checkout with open-xy and its toolchain (open-field's `docs/build.md`). The checkout is not written to.

```bash
python3 build.py --open-field <checkout>
```

```bash
python3 build.py test --open-field <checkout>
```

## License

MIT: [LICENSE](LICENSE). Unofficial: not made, endorsed or supported by Teenage Engineering. Use it at your own risk.
