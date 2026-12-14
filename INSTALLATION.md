# Installation

## macOS development package

1. Quit X-Plane.
2. Extract `XPlaneTogether-macOS.zip`.
3. Copy the resulting `XPlaneTogether` folder into `X-Plane 12/Resources/plugins/`.
4. Start X-Plane and inspect `Log.txt` for `XPlaneTogether: plugin start`.
5. Start a flight and open Plugins → XPlaneTogether → Open XPlaneTogether. Follow the invite and response exchange in [README.md](README.md).

To uninstall, quit X-Plane and move `Resources/plugins/XPlaneTogether` to the Trash. Do not disable Gatekeeper globally. A future signed/notarized release will document any per-file approval that is actually required.

The network tester is a separate diagnostic executable and is not required during normal gameplay. Run `XPlaneTogether-NetworkTester self-test` first, then use `host` on one computer and `join` on the other to exchange the full invitation and response codes.
