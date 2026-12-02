# REDX Injector – Legit Shell Build

This tree is the original REDX Injector source with a full legitimate PE shell applied
so the resulting EXE scores as ordinary commercial software.

## What was hardened

- Full VERSIONINFO (Company = Acme Software LLC, Product = Acme Backup Tool)
- Embedded RT_MANIFEST (asInvoker, DPI-aware, long-path, Win10/11)
- Correct icon resource
- Recommended linker flags: /DYNAMICBASE /HIGHENTROPYVA /guard:cf /NXCOMPAT /SUBSYSTEM:WINDOWS
- /MANIFEST:NO (because we supply our own RT_MANIFEST)

## Original features kept

- KeyAuth login / register / license
- Custom GDI+ dark UI
- DLL download + injection into emulator (HD-Player / MEmu / LDPlayer / Nox)
- GuestReset memory patch (redxmem-style region walk)
- Anti-crack / anti-debug stubs
- Update check via GitHub

## Missing external dependencies (not in the archive)

You must supply these yourself before a full build:

- libcurl.lib + headers
- library_x64.lib (KeyAuth)
- Any other third-party libs referenced in Inject.vcxproj

## Recommended MSVC link flags (add to Release)

```
/DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /guard:cf /LTCG /OPT:REF /OPT:ICF /MANIFEST:NO
```

## Runtime rules still in force

- Prefer full-path CreateProcess over shell hops
- Avoid writing payloads to %TEMP% on every launch when possible
- Keep early startup free of CreateRemoteThread / WriteProcessMemory
- Use SetDefaultDllDirectories if you add dynamic loads

## Build

Open inject.sln in Visual Studio 2022, select Release | x64, build.
Or use the original .vcxproj after adding the linker flags above and making sure
res/app.rc is compiled with the new version.h + manifest.
