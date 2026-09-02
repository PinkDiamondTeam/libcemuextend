#pragma once

#include "cemuextend/wire.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace cemuextend::transport {

constexpr std::uint16_t kAbiMajor = 2;
// ABI 2.3 adds the title memory-layout query used to verify declarative MEM2
// expansion requests.
constexpr std::uint16_t kAbiMinor = 3;
constexpr std::uint16_t kLatestAbiMajor = 3;
constexpr std::uint16_t kLatestAbiMinor = 0;
constexpr std::uint32_t kMaximumMessageSize = 64U * 1024U;
constexpr std::uint32_t kMaximumResponseQueue = 256;
constexpr std::uint32_t kMaximumPageEntries = 128;
constexpr std::uint16_t kOperationVersion = 1;

enum class Query : std::uint32_t { Info = 1, MemoryLayout = 2, InfoV3 = 3 };

enum class Feature : std::uint64_t {
    CopyTransport = 1ULL << 0U,
    Cancellation = 1ULL << 1U,
    Pagination = 1ULL << 2U,
    PermissionRevocation = 1ULL << 3U,
    MemoryLayoutQuery = 1ULL << 4U,
    VersionedSessions = 1ULL << 5U,
    InputSnapshotBatch = 1ULL << 6U,
};

constexpr std::uint64_t operator|(Feature left, Feature right) noexcept {
    return static_cast<std::uint64_t>(left) | static_cast<std::uint64_t>(right);
}

struct Info {
    wire::Be16 abiMajor;
    wire::Be16 abiMinor;
    wire::Be32 maximumMessageSize;
    wire::Be32 maximumResponseQueue;
    wire::Be32 maximumPageEntries;
    wire::Be64 hostBuildId;
    wire::Be64 features;
    wire::Be16 coreServiceVersion;
    wire::Be16 reserved16;
    wire::Be32 reserved32;
    std::array<std::byte, 24> reserved{};
};
static_assert(sizeof(Info) == 64);
static_assert(wire::IsWireType<Info>);

// Query::Info remains frozen at ABI 2.3 so an old client can negotiate with a
// new host. A new client asks for InfoV3 first and opens a versioned session
// only when the host explicitly advertises it.
struct InfoV3 {
    wire::Be16 abiMajor;
    wire::Be16 abiMinor;
    wire::Be16 minimumAbiMajor;
    wire::Be16 minimumAbiMinor;
    wire::Be32 maximumMessageSize;
    wire::Be32 maximumResponseQueue;
    wire::Be32 maximumPageEntries;
    wire::Be32 maximumInputJournalBytes;
    wire::Be64 hostBuildId;
    wire::Be64 features;
    wire::Be16 coreServiceVersion;
    wire::Be16 inputServiceVersion;
    wire::Be32 reserved32;
    std::array<std::byte, 16> reserved{};
};
static_assert(sizeof(InfoV3) == 64);
static_assert(wire::IsWireType<InfoV3>);

struct MemoryLayout {
    wire::Be32 mem2Base;
    wire::Be32 mem2End;
    wire::Be32 mappedMemoryBase;
    wire::Be32 mappedMemoryEnd;
};
static_assert(sizeof(MemoryLayout) == 16);
static_assert(wire::IsWireType<MemoryLayout>);

struct OpenOptions {
    wire::Be16 abiMajor;
    wire::Be16 abiMinor;
    wire::Be32 flags;
    wire::Be32 maximumPendingRequests;
    wire::Be32 reserved;
};
static_assert(sizeof(OpenOptions) == 16);
static_assert(wire::IsWireType<OpenOptions>);

struct OpenOptionsV3 {
    wire::Be16 abiMajor;
    wire::Be16 abiMinor;
    wire::Be32 flags;
    wire::Be32 maximumPendingRequests;
    wire::Be64 requiredFeatures;
    wire::Be32 reserved;
};
static_assert(sizeof(OpenOptionsV3) == 24);
static_assert(wire::IsWireType<OpenOptionsV3>);

struct RequestHeader {
    wire::Be32 totalSize;
    wire::Be32 correlationId;
    wire::Be16 serviceId;
    wire::Be16 operation;
    wire::Be16 operationVersion;
    wire::Be16 flags;
};
static_assert(sizeof(RequestHeader) == 16);
static_assert(wire::IsWireType<RequestHeader>);

enum class ResponseFlag : std::uint16_t { Event = 1U << 0U };

struct ResponseHeader {
    wire::Be32 totalSize;
    wire::Be32 correlationId;
    wire::Be16 serviceId;
    wire::Be16 operation;
    wire::Be16 status;
    wire::Be16 flags;
};
static_assert(sizeof(ResponseHeader) == 16);
static_assert(wire::IsWireType<ResponseHeader>);

} // namespace cemuextend::transport
