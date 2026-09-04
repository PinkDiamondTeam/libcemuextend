# Service reference

CemuExtend requests identify a service, operation, operation version, and
correlation ID. `guest::Client` exposes typed convenience methods for most
services and a generic `Send()` path for the complete wire protocol.

## Service matrix

| ID | Service | Typed client surface | Typical requested permission |
| ---: | --- | --- | --- |
| 1 | Core | discovery, ping, version, statistics, subscribe, unsubscribe, cancel | none |
| 2 | Input | inject guest/mapped state, observe VPAD/mouse, text input | `inject` for injection; observation depends on host policy |
| 3 | Logging | write a levelled log message | none |
| 4 | Configuration | get, set, delete, and paginated list | none |
| 5 | File | stat, list, read, write, mkdir, remove, rename | `read` and/or `write` |
| 6 | Clipboard | get and set UTF-8 text | `clipboard` |
| 7 | Window | state, pointer policy, fullscreen, and focus-pause policy | `write` for host window changes |
| 8 | Capture | open, stream-read, and close TV/DRC capture | `capture` |
| 9 | Diagnostics | host/session statistics and active graphics API | none |
| 10 | HTTP | wire structures; use generic `Send()` | `network` |
| 11 | UI | high-level `UiClient` | `ui` and package version 4 |

The manifest requests capabilities; the host remains authoritative and may
return `PermissionDenied`. A declaration does not itself grant access.

## Core

Typed helpers:

- `GetServices()` returns host service availability.
- `Ping()` round-trips a 64-bit cookie.
- `GetVersion()` obtains the host version service response.
- `GetHostStatistics()` obtains host-side transport statistics.
- `Subscribe()` and `Unsubscribe()` manage one event callback per service.
- `Cancel()` cancels a queued or in-flight correlation ID.

Use `IsConnected()`, `HostVersion()`, and `GetStatistics()` for local client
state. A `UiClient` claims the UI subscription exclusively so that two
decoders cannot consume the same UI events.

## Input

The input service supports:

- guest input injection;
- mapped VPAD injection on channel 0 or 1;
- observed VPAD state for channel 0 or 1;
- host mouse state;
- raw keyboard, mouse, controller, text, and IME composition events; and
- text-input session state sent from a guest field to the host IME.

`InputInjectMapped()` accepts `wire::ObservedVpadState`. Setting
`wire::MappedInputFlag::ReplacePhysical` in its `flags` byte replaces physical
profile buttons and sticks while valid injected state exists; gyro, touch,
and other sensor state is preserved.

`InputSetTextInput()` sends a `TextInputRequestHeader` followed by the exact
number of UTF-8 bytes in `textBytes`. It carries active/multiline flags, the
character limit, caret screen position, line height, and current field text.
Text and composition events return UTF-32 or UTF-8 data according to their
wire structures; composition events also carry preedit and selection ranges.

Raw-mouse policy flags choose whether relative host input is preferred or
disabled while preserving the ABI 2 mouse payload size.

## Logging and configuration

`Log()` sends a message at `Trace`, `Debug`, `Info`, `Warning`, `Error`, or
`Critical` level.

Configuration values are typed as Boolean, SignedInteger, UnsignedInteger,
Float, String, or Bytes. `ConfigurationSet()` accepts the serialized value
bytes; callers must encode them according to the selected `ValueType`.

`ConfigurationList()` has a convenience overload for the first page and an
overload accepting `PageRequest`. Continue while the decoded `PageInfo` is
truncated, passing its opaque continuation token to the next request.

## Files

File operations are asynchronous and path-based:

- `FileStat()` and `FileList()` inspect entries;
- `FileRead()` reads a range from an offset;
- `FileWrite()` writes bytes at an offset; and
- `FileMkdir()`, `FileRemove()`, and `FileRename()` mutate the mod's allowed
  filesystem area.

The convenience `FileList(path, callback)` requests the first page. The
`PageRequest` overload supports up to 128 entries and an opaque continuation
token. Never synthesize or parse the token in guest code.

Individual protocol messages are limited to 64 KiB including their 16-byte
transport header and encoded operation fields. Stream larger files through
multiple reads/writes; the service is designed around chunks of no more than
64 KiB, not a single unbounded response.

## Clipboard and window

`ClipboardGet()` and `ClipboardSet()` exchange UTF-8 host clipboard text.

The window service reports TV/DRC dimensions, DPI scale, focus, and fullscreen
state. Pointer policy selects cursor shape, surface, and default, visible,
hidden, or captured-relative behavior. Subscribe to Window events for state
changes.

`WindowSetFullscreen()` requests the explicit fullscreen state rather than a
toggle, so retrying the same request is idempotent. `WindowSetPauseOnFocusLoss()`
sets a session-scoped policy. The host pauses while it is unfocused when at
least one authorized session enables that policy, and releases only the pause
owned by this policy when focus returns or the last enabling session closes.
Both operations require Window `write` permission and echo a
`WindowBooleanPayload` on success.

## Capture

Capture is a handle-based stream:

1. `CaptureOpen(drc, callback)` selects TV (`false`) or DRC (`true`) and
   returns dimensions, total bytes, format, and chunk size.
2. `CaptureRead(handle, offset, callback)` retrieves the next chunk.
3. `CaptureClose(handle, callback)` releases the host resource.

Always close a successfully opened handle. Disconnect and session shutdown
also release host-owned state, but explicit close bounds resource lifetime.

## Diagnostics

`DiagnosticsGet()` returns host heartbeat, session state, response/pending
counts, subscriptions, dropped events, protocol errors, traffic counters,
last error, and the active graphics API (`Unknown`, `OpenGL`, `Vulkan`, or
`Metal`).

## HTTP wire service

The library declares `HttpStartRequest`, `HttpStartResponse`,
`HttpPollRequest`, `HttpPollResponse`, and the Start/Poll/Release operation
IDs, but `guest::Client` currently has no typed HTTP wrapper. Use `Send()` and
the big-endian wire structures directly.

HTTP is asynchronous on both sides: Start creates a host transfer, Poll
checks `Pending`, `Complete`, or `Failed` state and reads body chunks, and
Release frees the handle. A caller must bound the requested body, validate
the returned HTTP status and wire error, and release every created handle.

## Web UI

Use `guest::UiClient`, not raw UI requests, unless implementing a protocol
test. It validates names and JSON, owns the service subscription, manages
handles and pending page calls, and exposes typed lifecycle handlers. See
[Web UI](web-ui.md).

## Errors, statuses, and limits

`wire::Error` is the immediate client/transport result. `wire::Status` is the
asynchronous host result delivered to a response callback.

Important immediate results include:

- `InvalidArgument` for invalid local parameters;
- `Busy` when a queue or transport cannot currently accept work;
- `TooLarge` when an encoded request exceeds the message envelope;
- `AbiMismatch` during incompatible initialization;
- `Disconnected` when no session can accept the request; and
- `Cancelled` for a UI call already cancelled by the page.

Host statuses include `Ok`, `PermissionDenied`, `NotSupported`, `Busy`,
`NotFound`, `TooLarge`, `ProtocolError`, `IoError`, `TimedOut`, `Disconnected`,
and `Cancelled`.

Default and protocol limits:

| Resource | Limit |
| --- | ---: |
| Message envelope | 64 KiB |
| Client queued requests | 128 by default |
| Client pending requests | 128 by default |
| Transport response bound | 256 |
| Request timeout | 5 seconds by default |
| Page entries | 128 maximum |

There is no automatic retry. Retry only when the operation is safe to repeat
and the caller has explicit ownership of duplicate effects.
