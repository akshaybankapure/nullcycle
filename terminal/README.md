# Terminal themes

- Windows Terminal: merge the scheme object into the `schemes` array in settings.json, then select NullCycle as the profile's colorScheme.
- Kitty: include `nullcycle-kitty.conf` from kitty.conf (or copy its settings).
- Alacritty: import `nullcycle-alacritty.toml` using your version's config import syntax or merge the color sections.
- VS Code: merge the color customizations into settings.json; preserve existing unrelated settings.

These are palette configuration snippets, not complete application configs. Back up existing settings before merging. No fonts are bundled.
