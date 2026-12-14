# Installation

Use the plugin ZIP for each computer from the same build. When updating a preview, move the old plugin folder out of `Resources/plugins` first so X-Plane loads one copy. Preserve any authorized optional CSL packs you installed under the old folder.

## macOS development package

1. Quit X-Plane.
2. Extract `XPlaneTogether-macOS.zip`.
3. Copy the resulting `XPlaneTogether` folder into `X-Plane 12/Resources/plugins/`.
4. Start X-Plane and inspect `Log.txt` for `XPlaneTogether: plugin start`.
5. Start a flight and open Plugins → XPlaneTogether → Open XPlaneTogether. Follow the invite and response exchange in [README.md](README.md).

To uninstall, quit X-Plane and move `Resources/plugins/XPlaneTogether` to the Trash. Do not disable Gatekeeper globally. A future signed/notarized release will document any per-file approval that is actually required.

The network tester is a separate diagnostic executable. From its extracted folder, run `./XPlaneTogether-NetworkTester self-test` first, then use `host` on one computer and `join` on the other to exchange the full invitation and response codes.

## Windows x64

1. Quit X-Plane.
2. Extract `XPlaneTogether-Windows.zip` and copy its top-level `XPlaneTogether` folder into `X-Plane 12\Resources\plugins\`.
3. Confirm the plugin is at `X-Plane 12\Resources\plugins\XPlaneTogether\win_x64\XPlaneTogether.xpl`, with the `Resources` folder beside `win_x64`.
4. Start a flight and open **Plugins → XPlaneTogether → Open XPlaneTogether**.

Extract the network tester ZIP separately. From its extracted folder, run `.\XPlaneTogether-NetworkTester.exe self-test` or `.\XPlaneTogether-NetworkTester.exe session-self-test` in PowerShell. Run `host` and `join` on the respective computers for a direct connection test.

To uninstall the plugin, quit X-Plane and move its `XPlaneTogether` folder to the Recycle Bin.
