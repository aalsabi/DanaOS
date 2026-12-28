# Architecture

DanaKit owns all application UI widgets. Application entry points select a tool through the SDK. The Qt backend handles windows, notes, file models and native platform controls. The shell and greeter are separate platform integrations using internal rendering utilities. They link directly to Qt Widgets. The public SDK and app entry points expose no Qt headers.

Wayfire loads libdana-session.so. Its C++ module observes mapped, focused, moved, minimized and fullscreen views. It coalesces changes, reads the client PID from the Wayland resource where available and sends versioned JSON snapshots over an inherited SOCK_SEQPACKET pair to dana-compatd. There is no externally listening plugin socket. The bridge excludes document titles and bounds the snapshot to 384 windows. Its command set covers focus, minimize, full screen, close, selecting workspaces, growing the horizontal workspace grid, minimize destinations and a state refresh. The module discards unknown commands and does not spawn arbitrary command strings.

The broker exposes state through org.danaos.Compat on the session bus. Mutating calls check the owner of the shell name and its executable. DanaShell groups windows and queries DanaKit menus after matching application service and client PID. A menu invocation carries a target window token and the shell retains the owner and view ID. The application rechecks the shell and enabled action. An application ID or title alone is insufficient for command routing. Broker restart, D-Bus owner changes and lock isolation still need full integration tests.

DanaLogin uses a length-framed Unix socket connected to a root-owned greetd peer. It delegates credentials to greetd and PAM. It never opens password databases. The Wayfire greeter has a separate plugin configuration. DanaLock invokes Debian swaylock, which performs protocol negotiation and authentication. Do not depend on this integration until multi-output, crash, sleep, resume, and capture-blocking tests pass.

## Next integration tests

1. From a clean graphical VM, run tools/demo. Watch the active Delver and Notes IDs with dana-compatctl. Confirm the menu owner changes as focus changes.
2. Open two UTF-8 documents. Change one and cancel Quit. Minimize the other, hide the app and verify the first window is restored without the minimized window.
3. Stop DanaShell in the VM and confirm the supervisor restarts just the shell. Restart the broker and compare refreshed IDs. Check that an old menu cannot act on a different document.
4. Test greetd failure, success, logout and a second user. Exercise the locker on two screens including a hot-plug while locked. Treat any exposure of the session as a release blocker.


## Session settings

The login script generates a user-private runtime copy of the Wayfire template before starting the compositor. Only whitelisted layout sequences can replace its input setting. Invalid saved choices fall back to US and Arabic. The system template keeps the lock and compositor plugins. The runtime file is updated atomically.

Session actions appear in the full desktop. Logout targets the calling logind session. Power requests use login1 with interactive authorization. Sleep requires a successful lock request first. These actions are omitted in the isolated demo.
