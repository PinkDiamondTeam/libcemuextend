# libcemuextend

`libcemuextend` is the C++20 guest client and wire-format library for the
CemuExtend ABI. It gives `isolated` and `trusted_native` `.cemod` payloads the
same asynchronous API for host services such as input, logging, configuration,
files, clipboard, window state, capture, diagnostics, and package Web UI.

The current library implements ABI 2.3. `Client::Initialize()` requires an ABI
2 host with minor version 3 or newer, the 64 KiB message envelope, and the ABI
2 copy-transport feature set. ABI 1 shared-memory transports and guest-provided
services are not supported.

## Add the library

With CMake:

```cmake
add_subdirectory(third_party/libcemuextend)
target_link_libraries(my_cemod PRIVATE cemuextend::guest)
```

`cemuextend::guest` is a static C++20 library and publicly links the
header-only `cemuextend::wire` target. Set `CEMUEXTEND_BUILD_TESTS=OFF` when
vendoring the project if tests should not be built.

For a devkitPPC Make project:

```make
CEMUEXTEND_DIR := third_party/libcemuextend
include $(CEMUEXTEND_DIR)/libcemuextend.mk
```

The Make fragment appends the public include and source directories to
`INCLUDES` and `SOURCES`. When it is combined with
[`cemod-sdk`](https://github.com/CemuExtend/cemod-sdk), include/configure it
before source discovery is finalized.

## Minimal client lifecycle

An isolated PowerPC `.cemod` uses the six CEX2 import stubs included in the
library:

```cpp
#include <cemuextend/cemuextend.hpp>

#include <cstdint>

std::uint64_t ModMonotonicTimeNs();

namespace {
cemuextend::guest::Client client;
}

extern "C" int cemod_init() {
    if (!cemuextend::guest::ConfigureCemodPlatform(ModMonotonicTimeNs)) {
        return -1;
    }
    return client.Initialize() == cemuextend::wire::Error::Ok ? 0 : -1;
}

extern "C" void cemod_tick() {
    client.Pump();
}

extern "C" void cemod_shutdown() {
    client.Shutdown();
}
```

A trusted-native payload resolves the same six exports from Cemu's
`cemuextend` HLE module:

```cpp
if (!cemuextend::guest::ConfigureTrustedCafePlatform(
        OSDynLoad_Acquire, OSDynLoad_FindExport, ModMonotonicTimeNs)) {
    return -1;
}
```

Call `Pump()` regularly on the mod's update path. It submits queued requests,
polls responses and events, and completes timeouts. Call `Shutdown()` before
unloading the payload.

See [Getting started](docs/getting-started.md) for platform setup, lifecycle,
ABI negotiation, and callback behavior.

## Services

`Client` provides typed request helpers for Core, Input, Logging,
Configuration, File, Clipboard, Window, Capture, and Diagnostics. The HTTP
wire structures are available for callers that use the generic `Send()` API.
`UiClient` provides the higher-level package Web UI API.

Requests and responses use a 64 KiB envelope. The default client limits are
128 queued requests, 128 pending requests, and a five-second timeout. List
operations support pages of up to 128 entries. The client does not
automatically retry a request.

- [Service reference](docs/services.md) describes operations, events,
  permissions, paging, streaming, errors, and limits.
- [Web UI](docs/web-ui.md) covers views, overlays, messages, calls, replies,
  and cancellation.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests are native host tests. They validate the big-endian wire layouts,
copy transport, queuing, cancellation, callbacks, and Web UI client behavior
without requiring Cemu or a Wii U toolchain.
