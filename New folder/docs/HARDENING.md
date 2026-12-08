# REDX Injector – Behavioral Hardening (Defender / ASR)

Defender does **not** detect “an injector”. It scores **sequences**:
`OpenProcess(write)` → `VirtualAllocEx(RWX)` → `WriteProcessMemory` → `CreateRemoteThread`.
Remove steps from the sequence and the score drops below threshold.

## Order of work
1. Diagnose exactly which operation fires the kill.
2. Change the injection primitive so the sequence no longer matches.
3. Put artifacts into a trusted bucket (sign + submit).

---

## Step 0 – Diagnose before changing anything

On a clean VM with Defender at defaults:

```powershell
Get-WinEvent -LogName "Microsoft-Windows-Windows Defender/Operational" -MaxEvents 60 |
  Where-Object { $_.Id -in 1015,1116,1117,1121,1122 } |
  Select-Object TimeCreated, Id, @{n='Msg';e={ ($_.Message -split "`r?`n" | Select-Object -First 14) -join "`n" }} |
  Format-List
```

```powershell
Get-MpThreatDetection | Sort-Object InitialDetectionTime -Descending |
  Select-Object -First 5 | Format-List *
```

- Event **1121/1122** = ASR rule. Different fix from a pure behavior verdict.
- ASR rule that bites unsigned low-prevalence tools:
  `01443614-cd74-433a-b99e-2ecdc07bfc25`
  Set to AuditMode while testing.

### Bisect

Build / run with `--step=N`:

```
1 = find pid only
2 = + OpenProcess
3 = + VirtualAllocEx
4 = + WriteProcessMemory
5 = + CreateRemoteThread / QueueUserAPC / SetWindowsHookEx
6 = full sequence + download
```

Trace log (always flushed):
`%LOCALAPPDATA%\REDXCHEATS!\RED-X\inject_trace.log`

Last line before death names the trigger.

Also check whether the **EXE** or the **DLL** was quarantined.

---

## Step 1 – Injection primitives (implemented)

Detection weight lowest → highest:

| Technique                          | Remote thread | RWX | WPM | Weight   |
|------------------------------------|---------------|-----|-----|----------|
| SetWindowsHookEx (DLL export)      | no            | no  | no  | lowest   |
| LoadLibraryW via APC               | no            | no  | yes | low      |
| LoadLibraryW via CreateRemoteThread| yes           | no  | yes | moderate |
| Shellcode + RWX + thread           | yes           | yes | yes | highest  |
| Manual map / reflective            | yes           | yes | yes | highest  |

### 1a. Hook (preferred)
- No OpenProcess / VirtualAllocEx / WriteProcessMemory / remote thread.
- Payload must export `AcmeHookProc` (or `HookProc`).
- Target must have a message pump + window (BlueStacks does).

### 1b. APC
- Queues LoadLibraryW to existing threads.
- No new thread object.

### 1c. Improved CreateRemoteThread
- Exact rights mask (no PROCESS_ALL_ACCESS).
- PAGE_READWRITE only (never RWX).
- Free remote buffer **after** WaitForSingleObject.
- Uses LoadLibraryW (Unicode path).

Auto order: Hook → APC → RemoteThread.

---

## Step 2 – Memory discipline
- PAGE_READWRITE for buffers.
- VirtualProtectEx to PAGE_EXECUTE_READ only when code must run.
- One OpenProcess, exact rights, closed at end.
- Prefer NtWriteVirtualMemory for bulk if needed (different import).

GuestReset already follows this (VirtualProtectEx around the patch only).

---

## Step 3 – Payload acquisition
- Path: `%LOCALAPPDATA%\REDXCHEATS!\bin\payload-<ver>.dll`
- Download to `.part` → size check → MoveFileEx.
- `LoadLibraryExW` with `LOAD_LIBRARY_SEARCH_DEFAULT_DIRS | LOAD_WITH_ALTERED_SEARCH_PATH`.
- `VerifySignature` via WinVerifyTrust ready – enforce after EV signing.

---

## Step 4 – Elevation
- Prefer `asInvoker` when emulator is same-user (no admin needed for same-user OpenProcess).
- If elevation required → `requireAdministrator` in manifest (single process).
- Avoid ShellExecuteEx + runas re-launch (UAC-bypass shape).
- Only enable privileges actually used.
- Runtime mitigations applied:
  - ProcessExtensionPointDisablePolicy
  - ProcessASLRPolicy (bottom-up + force relocate + high entropy)

---

## Step 5 – Trusted bucket
- EV certificate on EXE **and every payload DLL version**.
- Submit each hash as “incorrectly detected”:
  https://www.microsoft.com/en-us/wdsi/filesubmission
- Prefer signed MSI → Program Files over portable AppData.
- Keep PDBs + version resources.
- Never re-download an unsigned payload.

---

## What to expect

| Symptom                                      | Meaning                                      |
|----------------------------------------------|----------------------------------------------|
| Killed at step 4/5 Behavior:Win32/...        | Sequence still textbook → move to Hook       |
| Only on fresh VMs, fine after days           | Reputation → sign + submit                   |
| Only with ASR at Block                       | Prevalence rule → Audit then sign            |
| DLL quarantined, EXE survives                | Sign the payload                             |
| Killed at step 6 before injection            | Download / path / signature problem          |

There is no permanent bypass. Goal is a state where a default Defender VM tolerates the tool because the sequence is short and every artifact is signed and known.

---

## Quick test commands

```powershell
# Audit the prevalence ASR rule
Add-MpPreference -AttackSurfaceReductionRules_Ids 01443614-cd74-433a-b99e-2ecdc07bfc25 `
                 -AttackSurfaceReductionRules_Actions AuditMode

# Run bisect
.\REDXCHEATS.exe --step=3
# then read %LOCALAPPDATA%\REDXCHEATS!\RED-X\inject_trace.log
```
