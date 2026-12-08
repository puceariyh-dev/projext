# GuestReset - Fast + Reliable

## What this version does
- Uses the **same region collection logic** from redxmem that successfully finds the pattern
- Optimized for speed:
  - Early exit after first successful write
  - Prefers executable regions first
  - Single-threaded (less overhead on emulator)
  - 2 MB chunks

## Usage
```cpp
#include "GuestReset.h"

std::wstring msg;
if (GuestReset::Apply(msg)) {
    // success
} else {
    // msg has reason
}

// or
GuestReset::Apply();
GuestReset::Remove();
```

## Requirements
- Run as Administrator
- Emulator must be running and game loaded
