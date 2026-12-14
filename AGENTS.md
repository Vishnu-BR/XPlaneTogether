# XPlaneTogether contributor instructions

- Use C++20 and keep simulator-independent logic in `xpt_core`.
- All XPLM and XPMP2 calls must run on X-Plane's main thread.
- Networking callbacks may only enqueue bounded messages; never call XPLM from a network thread.
- Never add a TURN server, relay, cloud signaling service, arbitrary dataref writer, or unrestricted remote command execution.
- Treat simulator overrides as owned resources and restore them on every disable, shutdown, disconnect, transition failure, and aircraft reload path.
- Do not mark simulator, Windows, internet, or aircraft compatibility as tested without corresponding evidence in `TEST_RESULTS.md`.
- Preserve the pinned dependency commits recorded in `PROGRESS.md` unless an upgrade is intentional and tested.
