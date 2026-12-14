# Build evidence — 2026-12-14 IST

Implementation checkpoint: `4c3fb14`

## Toolchain and simulator

```text
X-Plane 12.4.4-r2-e8642cec (build 124419 Apple Silicon, Metal)
XPLM version 440
Apple clang version 21.0.0
cmake version 4.3.4
ninja 1.13.2
```

## Release binary inspection

```text
XPlaneTogether.xpl: Mach-O 64-bit bundle arm64
XPlaneTogether-NetworkTester: Mach-O 64-bit executable arm64

XPlaneTogether.xpl:
    /usr/lib/libc++.1.dylib
    /usr/lib/libSystem.B.dylib
```

The exported-symbol check found all required entry points:

```text
_XPluginStart
_XPluginStop
_XPluginEnable
_XPluginDisable
_XPluginReceiveMessage
```

## Automated tests

```text
PASS packet round trip
PASS packet rejects corruption and oversize
PASS aircraft state round trip and validation
PASS sequence tracker rejects duplicate out of order and stale
PASS control transfer uses acknowledged epoch
PASS host reclaims after disconnect
PASS mode transition commits only after verification
PASS mode transition timeout recovers without mode change
PASS interpolates heading across north
PASS extrapolation is bounded
PASS bounded queue never grows beyond capacity
PASS known default aircraft map to ICAO type
12/12 tests passed
```

Network test:

```text
PASS local encrypted peer connection and bidirectional message delivery
```

Simulator load evidence:

```text
XPlaneTogether: plugin start
Loaded: <X-Plane>/Resources/plugins/XPlaneTogether/mac_x64/XPlaneTogether.xpl (app.xplanetogether.plugin).
```

## Package integrity

```text
c1eea2b9c3456a4fa7188e554ce6a1786e729c0c0bac2981084fe7a63dedc3ba  XPlaneTogether-NetworkTester-macOS.zip
0f60f23d073396831395b91ebe1a94bf068bfe563a5133e90e9e95257f677d67  XPlaneTogether-macOS.zip
```

Both archives passed `unzip -tq` without errors.
