# `src/gui`

What is left of the GUI layer after the split (docs/architecture/SRC_LAYOUT.md, step 6): the screens are in
`src/view/` (their look, data models and DOM work) and `src/present/` (their controllers and presenters).

Here stays the mascot look pack (`pp_gui`): `MascotPackController` fetches, checks and caches a pack
(`MascotPackHttpSource`, `shell/MascotPackCache`, `shell/MascotPackFile`, `shell/MascotPackRules`); the view draws the
figure (`view/shell/MascotFigure`, `view/shell/MascotPack`). `tools/MascotPackCheckMain.cpp` is the pack check command
that `scripts/mascot/pack_mascot.py` runs.

`tests/` still holds the screens' wiring tests, which build against the whole app.
