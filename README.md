# SM-ContentCompilerUGCPathFix

A DLL mod for Scrap Mechanic's `ContentCompiler.exe` that makes `--ugc` pick the mod in the directory you passed instead of a mod whose directory name is a prefix of it.

## The problem

`ContentCompiler.exe --ugc ".../Mods/ScrapComputers-Playtesting"` installs `ScrapComputers` (the Workshop version) instead of `ScrapComputers [Playtesting]`, then fails with:

```
ERROR: ASSERT: 'm_sTargetDirectory == pUgc->getUnkeyedDirectoryPath()' : ShapeIconProcess.cpp:84
```

The UGC-by-directory lookup returns the first registered UGC whose directory is a **substring** of the requested path (`std::string::find`) instead of an exact match. `.../Mods/ScrapComputers` is a prefix of `.../Mods/ScrapComputers-Playtesting`, and it is registered first, so it wins.

## What it does

Finds the lookup in memory (byte pattern, no hardcoded addresses) and replaces the substring test with an exact comparison: the match has to be at index 0 and have the same length as the UGC directory. The patch is applied in memory only, `ContentCompiler.exe` on disk is not modified.

The DLL does nothing when loaded into any process other than `ContentCompiler.exe`. If the lookup pattern is not found (different `ContentCompiler.exe` build) it shows an error box and leaves the process untouched.

## How to Use

The patch has to be applied before `ContentCompiler.exe` resolves `--ugc`, which happens right at startup, so inject as early as possible:

1. Build or download `SM-ContentCompilerUGCPathFix.dll`.
2. Start `ContentCompiler.exe --ugc "<path to your mod>"` with the DLL injected (suspended start + `LoadLibraryW`, or any injector that supports `ContentCompiler.exe`).

## Building

Open `SM-ContentCompilerUGCPathFix.slnx` in Visual Studio (v145 toolset), select `Release | x64` and build.
