# SM-ContentCompilerUGCPathFix

A DLL mod for Scrap Mechanic's `ContentCompiler.exe` that makes `--ugc` pick the mod in the directory you passed instead of another mod whose directory name is a prefix of it.

## The problem

If two mods have directories like `Mods/MyMod` and `Mods/MyMod-Test`, running `ContentCompiler.exe --ugc ".../Mods/MyMod-Test"` installs `MyMod` instead of the mod you passed, then fails with:

```
ERROR: ASSERT: 'm_sTargetDirectory == pUgc->getUnkeyedDirectoryPath()' : ShapeIconProcess.cpp:84
```

The UGC-by-directory lookup returns the first registered UGC whose directory is a **substring** of the requested path (`std::string::find`) instead of an exact match. `.../Mods/MyMod` is a prefix of `.../Mods/MyMod-Test`, and it is registered first, so it wins.

## What it does

Finds the lookup in memory (byte pattern, no hardcoded addresses) and replaces the substring test with an exact comparison: the match has to be at index 0 and have the same length as the UGC directory. The patch is applied in memory only, `ContentCompiler.exe` on disk is not modified.

The DLL does nothing when loaded into any process other than `ContentCompiler.exe`. If the lookup pattern is not found (different `ContentCompiler.exe` build) it shows an error box and leaves the process untouched.

## How to Use

The patch has to be applied before `ContentCompiler.exe` resolves `--ugc`, which happens right at startup, so the DLL has to be loaded as early as possible.

**VeraLoader**

1. Install [VeraLoader](https://github.com/VeraDev0/VeraLoader) (`version.dll` in `Steam/steamapps/common/Scrap Mechanic/Release`).
2. Download the latest release of `SM-ContentCompilerUGCPathFix.dll` from the Releases page of this repository.
3. Move it to `Release/DLLModules/ContentCompiler/`.
4. Run `ContentCompiler.exe --ugc "<path to your mod>"`.

**Manual Injection**

1. Download the latest release of `SM-ContentCompilerUGCPathFix.dll`.
2. Start `ContentCompiler.exe --ugc "<path to your mod>"` suspended, inject the DLL (e.g. `LoadLibraryW` in a remote thread), then resume it.

## Building

Open `SM-ContentCompilerUGCPathFix.slnx` in Visual Studio (v145 toolset), select `Release | x64` and build.

## AI disclosure

This repository (the analysis of `ContentCompiler.exe`, the code, and this README) was made entirely by Claude Sonnet 5.5.
