# D1 — ROFS1 Repacker

**Date:** 2026-12-19
**Status:** COMPLETE — ALL TESTS PASS

## Tool

`Tools/firmware/rofs_repacker.py` — 3 subcommands:
- `verify` — parse and validate ROFS at offset in FPSX
- `strip` — remove files from ROFS1, rebuild with recalculated offsets, splice back into FPSX
- `inject` — placeholder for future file injection

## ROFS Format Implementation

```
Layout: [Header 48] [DirTree] [FileEntries] [FileData]
- TRofsHeader: 48 bytes (magic, offsets, sizes, timestamp, version, checksum)
- TRofsDir: 12 bytes header + inline subdir TRofsEntry items
- TRofsEntry: 30 bytes + UTF-16LE name (TCheckedUid=16, NO alignment padding)
- Dir tree: recursive tree of TRofsDir nodes, each pointing to child dirs and file blocks
- File entries: packed file entry blocks per directory, referenced by fileBlockAddress
- File data: raw binary blobs, referenced by file_address in entries
```

## Serialization Strategy

Three-pass approach:
1. **Measure dir tree** — compute TRofsDir sizes for all nodes (12 + subdir entries)
2. **Measure file entries** — compute file entry block sizes per directory
3. **Assign file data offsets** — pack file data contiguously after entries

All offsets recalculated from scratch. No dependency on original layout.

## Test Results

| Test | Result | Details |
|------|--------|---------|
| Verify original | **PASS** | 2888 files, 0 errors, 77.1 MB data |
| Round-trip integrity | **PASS** | parse→serialize→parse: 2888 files, all SHA256 match |
| Strip 55 DRM+SMS | **PASS** | 2833 remaining, 55 removed |
| Strip validation | **PASS** | 0/55 stripped files in output |
| S60 keepers check | **PASS** | 7/7 critical S60 binaries present |
| Output verify | **PASS** | 76.9 MB new ROFS, 0 errors |

## Strip List

55 binaries in `Build-Artifacts/n8-firmware/strip-drm-sms.txt`:
- **DRM (31):** drmasf, drmautomatedusage, drmbb5keystorage, drmhelper, drmlicensechecker, drmlicensemanager, drmlinksender, drmparsers, drmrel1_0/2_1stringdict, drmrightsinfo/impl, drmrightsmanager, drmroapwbxmlparser, drmserviceapi/wrapper, drmsettingsplugin, drmstdkeystorage, drmuihandling/impl, drmutility/common/dmgrwrapper/wmdrmwrapper, omadmcpplugin, omadrmagent, omadsappuiplugin, omapushemnstringdict, omascomoadapter
- **SMS/MMS (24):** messagingprovider/service, mmsadapter/appadapter/cli/conninit/dataprovider/genutils/message/pushhandler/serversettings/settings/srv/transport/ui/viewer/watcher, smscontextsourceplugin/dataprovider/detailsplugin/getdetdescdefault/smss/smsthemer/smsviewer

## Space Savings

| Metric | Original | Stripped | Saved |
|--------|----------|----------|-------|
| Files | 2888 | 2833 | 55 |
| ROFS image | 131.9 MB | 76.9 MB | 55.0 MB (41.7%) |
| File data | 77.2 MB | 76.7 MB | 0.5 MB |

Note: 41.7% reduction is mostly from eliminating original padding/gaps in the image — actual file data removed is ~527 KB (the DRM+SMS binaries were small).

## Files

- Tool: `Tools/firmware/rofs_repacker.py`
- Strip list: `Build-Artifacts/n8-firmware/strip-drm-sms.txt`
