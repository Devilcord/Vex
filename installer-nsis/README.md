# Vex installer (NSIS)

An NSIS-based alternative to `installer/vex.iss` (Inno Setup), for anyone
who'd rather build with [NSIS](https://nsis.sourceforge.io/) instead.
Functionally equivalent to the Inno Setup version:

- Installs `vex.exe` to Program Files (or a per-user folder if not run
  elevated), plus `examples/` and `README.md`
- **"Add Vex to the system PATH"** and **"Associate .vex and .vh files with
  Vex"** are separate checkboxes on the Components page (NSIS's natural
  equivalent of Inno's optional Tasks), both checked by default
- File associations are driven by a real generated `.reg` file: at install
  time, `ApplyFileAssociations` builds the registry content with the actual
  `$INSTDIR` substituted in (escaping backslashes correctly for `.reg`
  syntax), writes it to a temp file, and runs `reg.exe import` on it -
  same mechanism as the Inno version, just generated fresh at install time
  instead of patched from a template.
- Non-admin installs write to `HKCU\Environment` / `HKCU\Software\Classes`
  instead of the machine-wide locations, mirroring Inno's
  `IsAdminInstallMode` branch.
- Uninstaller removes the PATH entry, the file associations, and the
  install directory.
- Finish page offers to open a command prompt running `vex --version` to
  verify the install, same as the Inno version's `[Run]` step.

## Building

```
makensis vex.nsi
```

Requires `vex.exe` in this folder (same as the Inno Setup version's
expectations) and `../examples/`, `../README.md` one level up. Output goes
to `output/VexSetup-1.0.0.exe`.

NSIS has an official Linux build (`apt install nsis` on Debian/Ubuntu), so
unlike the Inno Setup version this one can be built in CI without a Windows
runner - see `.github/workflows/ci.yml`'s `build-installer-nsis` job.

## Implementation notes / where to look if something breaks

- **PATH add/remove** (`AddToPath` / `un.RemoveFromPath`): uses the same
  delimiter-padding technique as the Inno Setup version (pad the PATH value
  with `;` on both ends, locate the padded install-dir substring, splice it
  out while keeping one shared `;` as a separator). The exact `StrCpy`
  offset/length arithmetic was worked through by hand against three cases
  (entry at the start, middle, and end of PATH) and cross-checked against
  NSIS's documented `StrCpy` semantics before being compiled - see the
  comments in `vex.nsi` if modifying this.
- **Substring search**: uses `StrFunc.nsh`'s `${StrStr}` (installer context)
  and `${UnStrStr}` (uninstaller context, declared via
  `${Using:StrFunc} UnStrStr` - note no dot, this is the literal macro name
  `StrFunc.nsh` generates, not the more commonly-guessed `un.StrStr`).
- **Backslash escaping for `.reg` content**: `${StrRep}` doubles every `\`
  in `$INSTDIR` before it's embedded in a quoted `.reg` value string.

## What's been verified vs. what hasn't

This script compiles cleanly with `makensis` (NSIS 3.09) and every command
in it was checked against NSIS's actual documented behavior rather than
guessed. What it has **not** been able to go through is an actual install
on real Windows - there's no Windows runner or working Wine setup in the
environment this was developed in. If something's off, it'll most likely be
in one of the two spots flagged above; those are the parts most likely to
have a subtle bug if the manual arithmetic verification missed a case.
