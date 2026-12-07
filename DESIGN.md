# Xbox UI design contract

The console UI should read like a restrained P.T. field instrument: near-black warm surfaces, paper-white copy, oxidized-brass navigation and a reserved warning red. `src/engine/ui/theme_tokens.h` owns the shared `ThemeTokens` palette and `ApplyThemeTokens()` applies it to both renderer UI paths; add colors there rather than introducing one-off literals.

## 1080p baseline

- Keep interactive content inside a 5% horizontal and 4.5% vertical safe area (`ThemeTokens::safe_margin_x/y`). Verify on overscan-prone displays as well as the preview window.
- Player-facing body copy and controller hints must be at least 26 px at 1080p; scale with output height, not width. Larger headings may establish hierarchy, but never use small low-contrast text to carry an instruction.
- Use warm paper (`ThemeTokens::text`) on the dark surfaces, maintain at least 4.5:1 contrast for normal copy, and do not encode focus, selected, warning, or destructive state by color alone.
- Every focusable console action needs a visible controller hint and a strong focus ring. Keep hit targets and spacing generous enough for a ten-foot UI; preserve keyboard/mouse navigation for PC.
- Use the accent sparingly for focus and confirmation. Use the danger token only for destructive/error states. Avoid animated flashing and honor reduced-motion/accessibility settings.

## Adaptive behavior

Theme tokens describe roles, not fixed RGB values: keep contrast while allowing the scene behind a panel to influence surface opacity and accent intensity. Do not sample arbitrary scene pixels for body text. At 1080p, 4K, HDR, and SDR, validate the same hierarchy and focus state; keep readability independent of HDR luminance.

## Xbox input and lifecycle

Use circular stick deadzones (`ApplyRadialDeadZone`) so diagonal travel remains symmetric. On PLM suspension, take the deferral, write only bounded LocalState diagnostics, and complete promptly within the platform's five-second lifecycle window. Avoid USB discovery, archive extraction, or network startup from a lifecycle callback.
