# Web UI

`guest::UiClient` connects a package-version-4 Web UI to guest C++ code over
CemuExtend service 11. It opens declared views, controls windows and overlays,
exchanges JSON events, and handles asynchronous JavaScript calls.

## Package prerequisites

The `.cemod` manifest must use package version 4, request `ui`, declare
`web_ui.bridge_version: 1`, and identify every view the guest opens. The
package must contain each declared entry below `ui/`.

```json
{
  "package_version": 4,
  "api_version": 2,
  "execution_mode": "trusted_native",
  "mod_id": "example-mod",
  "title_ids": ["0005000012345678"],
  "requested_permissions": ["ui"],
  "payload": {"format": "wups", "path": "plugin.wps"},
  "scope": {"type": "aroma_native"},
  "web_ui": {
    "bridge_version": 1,
    "views": {
      "main": {
        "entry": "ui/main/index.html",
        "single_instance": true,
        "modes": ["window", "overlay"],
        "window": {
          "title": "Example Mod",
          "width": 960,
          "height": 540,
          "min_width": 640,
          "min_height": 360,
          "resizable": true
        },
        "overlay": {
          "surfaces": ["tv"],
          "z_order": "below_builtin",
          "transparent": true,
          "interactive": false
        }
      }
    }
  }
}
```

Package the directory containing `main/index.html` as the UI root. With
`cemod-sdk`:

```make
CEMOD_UI_DIR := $(PROJECT_ROOT)/web-ui/dist
```

All packaged UI files are covered by the package's canonical Ed25519 signature
when signing is enabled. See the SDK's
[package format guide](https://github.com/CemuExtend/cemod-sdk/blob/main/docs/package-format.md)
for manifest fields, network policy, paths, and package limits.

## Initialize the UI client

`UiClient` borrows an initialized `guest::Client` and claims the UI event
subscription:

```cpp
cemuextend::guest::Client client;
cemuextend::guest::UiClient ui(client);

if (client.Initialize() != cemuextend::wire::Error::Ok) {
    return -1;
}
if (ui.Initialize() != cemuextend::wire::Error::Ok) {
    client.Shutdown();
    return -1;
}
```

Continue calling `client.Pump()`; `UiClient` does not require a separate pump.
Only one consumer may own the UI service subscription for a `Client`.

Register handlers before opening a view so early events are not missed:

```cpp
ui.OnReady([](cemuextend::guest::UiHandle handle, std::string_view json) {
    // The page bridge is ready.
});

ui.OnClosed([](cemuextend::guest::UiHandle handle,
               cemuextend::guest::UiCloseReason reason) {
    // The handle is no longer valid.
});

ui.OnError([](cemuextend::guest::UiHandle handle, std::string_view message) {
    // Report a renderer or bridge error.
});
```

Additional handlers report bounds and focus changes.

## Open a view

The view ID must match a manifest entry:

```cpp
cemuextend::guest::UiOpenOptions options;
options.mode = cemuextend::guest::UiMode::Window;
options.surface = cemuextend::guest::UiSurface::Tv;
options.visible = true;
options.interactive = true;
options.width = 960;
options.height = 540;
options.contextJson = R"({"page":"settings"})";

const auto error = ui.Open(
    "main",
    options,
    [](const cemuextend::guest::UiOpenResult& result) {
        if (!result) {
            return;
        }
        // result.handle remains valid until the Closed event.
    });
```

`Window` creates a host window. `Overlay` draws on the selected TV or DRC
surface according to the manifest's overlay declaration. Manifest `z_order`
places the view above or below Cemu's built-in overlay and controls the same
input/focus priority.

The open request can start hidden or non-interactive. Runtime methods can then
change the view:

```cpp
ui.SetVisible(handle, true);
ui.SetInteractive(handle, true);
ui.SetBounds(handle, {.x = 100, .y = 100, .width = 960, .height = 540});
ui.SetTitle(handle, "Example Mod");
ui.Focus(handle);
ui.Close(handle);
```

Each method accepts an optional ordinary response callback. A handle must be
non-zero and belong to a currently open view.

## Send and receive events

Send a named event and JSON value to the page:

```cpp
ui.Emit(handle, "settings.changed", R"({"volume":80})");
```

Receive page messages by name:

```cpp
ui.OnMessage("selection.changed", [](const cemuextend::guest::UiMessage& message) {
    // message.handle identifies the view; dataJson contains validated JSON.
});
```

Names must be non-empty, at most 128 bytes, and may not use the reserved
`cemu.` prefix. JSON must be syntactically valid UTF-8.

## Handle JavaScript calls

Register one handler for each page method:

```cpp
ui.OnCall("settings.get", [](cemuextend::guest::UiCall call) {
    const auto result = call.Resolve(R"({"volume":80})");
    if (result == cemuextend::wire::Error::Busy) {
        // Retain the same UiCall and retry after a later Pump cycle.
    }
});

ui.OnCall("settings.save", [](cemuextend::guest::UiCall call) {
    if (!CanSave(call.DataJson())) {
        call.Reject("invalid_settings", "The settings were not accepted");
        return;
    }
    call.Resolve("null");
});
```

`UiCall` is copyable and movable, so a handler may pass it to a game-thread
queue. `Handle()`, `CallId()`, `Method()`, and `DataJson()` retain the call
identity and validated request data.

A call reaches exactly-once completion when the CEX2 send queue accepts its
Resolve or Reject reply. If the immediate result is `Busy`, retry with the
same `UiCall`. Do not generate a second logical reply.

The page can abort a pending call. Check `IsCancelled()` before expensive work
and before retrying; Resolve/Reject returns `wire::Error::Cancelled` after the
cancel event. Disconnect, page reload, view close, UI shutdown, and client
shutdown also cancel unresolved calls.

## Limits

| Value | Limit |
| --- | ---: |
| Event, call, or reply JSON | 60 KiB |
| Open context JSON | 32 KiB |
| View, method, or event name | 128 bytes |
| Transport message envelope | 64 KiB |

Bounds must have positive width and height. Names, context, messages, and
replies are validated before a request enters the client queue.

## Shutdown

Shut down the UI layer before the underlying client:

```cpp
ui.Shutdown();
client.Shutdown();
```

`UiClient` destruction also shuts its state down. An explicit call makes the
order clear, releases its exclusive subscription, and completes/cancels
outstanding UI work before the transport closes.
