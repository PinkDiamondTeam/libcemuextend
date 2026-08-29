# Getting started

This guide configures the CemuExtend ABI 2.3 transport, opens a client session,
integrates the asynchronous pump, and shuts the session down safely.

## Requirements and compatibility

`libcemuextend` requires C++20. The current client advertises ABI 2.3 and
accepts a host only when it provides:

- ABI major version 2 and minor version 3 or newer;
- a message size of at least 64 KiB;
- copy transport, cancellation, pagination, permission revocation, and the
  memory-layout query; and
- the six CEX2 transport functions used by the guest.

An older or incomplete host returns `wire::Error::AbiMismatch` from
`Client::Initialize()`. ABI 2.1 added raw-mouse/text input behavior, ABI 2.2
added IME composition, and ABI 2.3 added the memory-layout query and package
Web UI client used by this release.

ABI 2 uses host-owned copy transport. It does not expose ABI 1 shared headers,
rings, state pages, bulk pools, or guest-provided services.

## Add the CMake target

Vendor the repository and link the guest target:

```cmake
add_subdirectory(third_party/libcemuextend)
target_link_libraries(my_cemod PRIVATE cemuextend::guest)
```

For wire declarations without the client implementation, link
`cemuextend::wire` instead.

For Make-based devkitPPC projects:

```make
CEMUEXTEND_DIR := third_party/libcemuextend
include $(CEMUEXTEND_DIR)/libcemuextend.mk
```

The fragment appends `$(CEMUEXTEND_DIR)/include` and
`$(CEMUEXTEND_DIR)/src`. It includes `cemod_stubs.cpp`, which is needed by the
isolated PowerPC path. A trusted-native project that supplies dynamic
resolution instead may exclude that basename from its source discovery.

## Choose the platform adapter

Platform configuration is process-global and must succeed before
`Client::Initialize()` or `QueryMemoryLayout()`.

### Isolated `.cemod`

On PowerPC builds, `ConfigureCemodPlatform()` installs the six CEX2 imports
declared by the library:

```cpp
std::uint64_t ModMonotonicTimeNs();

if (!cemuextend::guest::ConfigureCemodPlatform(ModMonotonicTimeNs)) {
    return -1;
}
```

The `.cemod` loader replaces only the fixed placeholder imports with verified
HLE IDs. The caller supplies a monotonic nanosecond clock, which can be
implemented from the mod's own tick counter without calling Cafe OS.

### Trusted-native `.cemod`

A trusted-native payload resolves the CEX2 functions from the
`cemuextend` HLE module:

```cpp
if (!cemuextend::guest::ConfigureTrustedCafePlatform(
        OSDynLoad_Acquire,
        OSDynLoad_FindExport,
        ModMonotonicTimeNs)) {
    return -1;
}
```

This resolver is limited to CEX2. Game memory, hooks, GX2, and other Cafe OS
APIs remain the responsibility of the trusted-native runtime. The fixed CMB1
bootstrap types shared with a trusted-native loader are declared in
`<cemuextend/bootstrap.hpp>`.

### Native tests or custom hosts

Tests can install a complete callback table directly:

```cpp
cemuextend::guest::PlatformCallbacks callbacks{
    Query, Open, Submit, Poll, Cancel, Close, MonotonicTimeNs
};

if (!cemuextend::guest::ConfigurePlatform(callbacks)) {
    return false;
}
```

All seven callbacks must be non-null.

## Initialize the client

The defaults allow 128 queued requests, 128 in-flight requests, and a
five-second request timeout:

```cpp
cemuextend::guest::Client client;

cemuextend::guest::InitializeOptions options;
options.maximumQueuedRequests = 128;
options.maximumPendingRequests = 128;
options.requestTimeoutNs = 5'000'000'000ULL;

const auto error = client.Initialize(options);
if (error != cemuextend::wire::Error::Ok) {
    return -1;
}
```

Both queue limits must be non-zero. The pending limit may not exceed the
transport's 256-response bound; the local queued-request limit may be larger.
The timeout must be non-zero. Initializing an already connected client first
shuts down its current session.

After initialization, `HostVersion()` reports the client-selected ABI version
(2.3) and the host build ID. `GetStatistics()` reports local request,
response, event, queue, busy, protocol, and copied-byte counters.

`QueryMemoryLayout()` is a synchronous fixed-size platform query, not a
queued service request:

```cpp
cemuextend::guest::MemoryLayout layout;
const auto error = cemuextend::guest::QueryMemoryLayout(layout);
```

## Pump the session

Call `Pump()` regularly from the mod's update path:

```cpp
extern "C" void cemod_tick() {
    client.Pump();
}
```

One pump pass expires timed-out requests, submits queued requests while the
host and pending limit permit, polls responses/events, and runs callbacks.
The client never starts a background thread and never retries requests
automatically.

Callbacks may queue or cancel requests. The implementation also tolerates
`Shutdown()` or `Client` destruction from a callback by retaining shared
internal state until active callback work completes.

## Send requests and handle results

Typed methods return `wire::Error` immediately. This result describes whether
the request was accepted locally—for example `Ok`, `Busy`, `TooLarge`, or
`Disconnected`. An accepted request completes later through a callback with a
`wire::Status` returned by the host:

```cpp
const auto error = client.Ping(0x1234, [](cemuextend::wire::Status status,
                                         std::span<const std::byte> payload) {
    if (status != cemuextend::wire::Status::Ok) {
        return;
    }
    // Decode payload according to the selected operation.
});
```

If a request times out, is cancelled, loses the connection, or is stopped by
shutdown, its callback is still completed with the corresponding status.
`Disconnected` and `Cancelled` are normal asynchronous completion statuses,
not reasons to leave a callback pending.

Store the correlation ID when later cancellation is required:

```cpp
cemuextend::guest::Request request{
    cemuextend::wire::ServiceId::Core,
    static_cast<std::uint16_t>(cemuextend::wire::CoreOperation::Ping)
};

std::uint32_t correlation = 0;
if (client.Send(std::move(request), &correlation) ==
    cemuextend::wire::Error::Ok) {
    client.Cancel(correlation);
}
```

Use `Subscribe()` for service events and `Unsubscribe()` when the consumer no
longer needs them. `UiClient` owns the UI service subscription exclusively;
do not separately subscribe to UI while it is active.

## Permission changes and reconnection

Requested manifest permissions are not permanent grants. The host may revoke
permissions while a title is running, and affected requests then complete as
`PermissionDenied`. A title-loaded or permissions-changed lifecycle event
should prompt the mod to reevaluate availability rather than assuming that a
previous grant still applies.

`Client` does not reconnect automatically. After a disconnect, shut down the
old session and initialize a new one when the surrounding mod lifecycle says
the host is available again.

## Shutdown

Call shutdown before unloading code or destroying platform dependencies:

```cpp
extern "C" void cemod_shutdown() {
    client.Shutdown();
}
```

Shutdown closes the transport, clears subscriptions, and completes queued and
pending callbacks. Destroying `Client` also shuts it down, but an explicit
lifecycle call makes guest-code ownership clear.

Continue with the [Service reference](services.md) or
[Web UI guide](web-ui.md).
