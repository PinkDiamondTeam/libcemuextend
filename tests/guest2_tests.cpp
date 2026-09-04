#include "cemuextend/guest.hpp"
#include "cemuextend/ui.hpp"

#include <array>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace cemuextend;

namespace {

[[noreturn]] void CheckFailed(const char* expression, int line) {
    std::cerr << "CHECK failed at line " << line << ": " << expression << '\n';
    std::abort();
}
#define CHECK(condition) do { if (!(condition)) CheckFailed(#condition, __LINE__); } while (false)

struct MockHost {
    std::uint64_t now{1'000'000'000ULL};
    std::uint64_t timeStep{};
    std::uint32_t session{0x12345678};
    std::uint32_t submissions{};
    bool respond{true};
    bool open{};
    bool supportV3{true};
    std::uint16_t openedMajor{};
    std::deque<std::vector<std::byte>> responses;
    std::deque<wire::Status> replyStatuses;
    std::optional<transport::RequestHeader> deferred;
    std::vector<std::byte> inputBatchPayload;
} gHost;

std::int32_t Query(std::uint32_t query, void* output, std::uint32_t size) {
    if (query == static_cast<std::uint32_t>(transport::Query::MemoryLayout)) {
        if (size < sizeof(transport::MemoryLayout))
            return static_cast<std::int32_t>(wire::Error::InvalidArgument);
        transport::MemoryLayout layout{};
        layout.mem2Base = 0x10000000;
        layout.mem2End = 0x60000000;
        layout.mappedMemoryBase = 0x60000000;
        layout.mappedMemoryEnd = 0xa0000000;
        std::memcpy(output, &layout, sizeof(layout));
        return 0;
    }
    if (query == static_cast<std::uint32_t>(transport::Query::InfoV3)) {
        if (!gHost.supportV3)
            return static_cast<std::int32_t>(wire::Error::NotSupported);
        if (size < sizeof(transport::InfoV3))
            return static_cast<std::int32_t>(wire::Error::InvalidArgument);
        transport::InfoV3 info{};
        info.abiMajor = transport::kLatestAbiMajor;
        info.abiMinor = transport::kLatestAbiMinor;
        info.minimumAbiMajor = transport::kAbiMajor;
        info.minimumAbiMinor = transport::kAbiMinor;
        info.maximumMessageSize = transport::kMaximumMessageSize;
        info.maximumResponseQueue = transport::kMaximumResponseQueue;
        info.maximumPageEntries = transport::kMaximumPageEntries;
        info.maximumInputJournalBytes = 16U * 1024U * 1024U;
        info.hostBuildId = 0x1122334455667788ULL;
        info.features = static_cast<std::uint64_t>(transport::Feature::CopyTransport) |
            static_cast<std::uint64_t>(transport::Feature::Cancellation) |
            static_cast<std::uint64_t>(transport::Feature::Pagination) |
            static_cast<std::uint64_t>(transport::Feature::PermissionRevocation) |
            static_cast<std::uint64_t>(transport::Feature::MemoryLayoutQuery) |
            static_cast<std::uint64_t>(transport::Feature::VersionedSessions) |
            static_cast<std::uint64_t>(transport::Feature::InputSnapshotBatch);
        info.coreServiceVersion = 1;
        info.inputServiceVersion = 3;
        std::memcpy(output, &info, sizeof(info));
        return 0;
    }
    if (query != static_cast<std::uint32_t>(transport::Query::Info) ||
        size < sizeof(transport::Info))
        return static_cast<std::int32_t>(wire::Error::NotSupported);
    transport::Info info{};
    info.abiMajor = transport::kAbiMajor;
    info.abiMinor = transport::kAbiMinor;
    info.maximumMessageSize = transport::kMaximumMessageSize;
    info.maximumResponseQueue = transport::kMaximumResponseQueue;
    info.maximumPageEntries = transport::kMaximumPageEntries;
    info.hostBuildId = 0x1122334455667788ULL;
    info.features = static_cast<std::uint64_t>(transport::Feature::CopyTransport) |
        static_cast<std::uint64_t>(transport::Feature::Cancellation) |
        static_cast<std::uint64_t>(transport::Feature::Pagination) |
        static_cast<std::uint64_t>(transport::Feature::PermissionRevocation) |
        static_cast<std::uint64_t>(transport::Feature::MemoryLayoutQuery);
    info.coreServiceVersion = 1;
    std::memcpy(output, &info, sizeof(info));
    return 0;
}

std::int32_t Open(const void* bytes, std::uint32_t size, std::uint32_t* session) {
    if (gHost.open)
        return static_cast<std::int32_t>(wire::Error::Busy);
    std::uint16_t major{};
    if (size == sizeof(transport::OpenOptions))
        major = static_cast<const transport::OpenOptions*>(bytes)->abiMajor.get();
    else if (size == sizeof(transport::OpenOptionsV3))
        major = static_cast<const transport::OpenOptionsV3*>(bytes)->abiMajor.get();
    else
        return static_cast<std::int32_t>(wire::Error::InvalidArgument);
    if (major != 2 && (!gHost.supportV3 || major != 3))
        return static_cast<std::int32_t>(wire::Error::AbiMismatch);
    gHost.open = true;
    gHost.openedMajor = major;
    *session = gHost.session;
    return 0;
}

std::int32_t Submit(std::uint32_t session, const void* bytes, std::uint32_t size) {
    CHECK(gHost.open && session == gHost.session);
    if (gHost.responses.size() >= transport::kMaximumResponseQueue)
        return static_cast<std::int32_t>(wire::Error::Busy);
    const auto& request = *static_cast<const transport::RequestHeader*>(bytes);
    CHECK(size == request.totalSize.get());
    ++gHost.submissions;
    if (!gHost.respond) {
        gHost.deferred = request;
        return 0;
    }
    std::size_t responsePayloadSize = size - sizeof(request);
    if (request.serviceId.get() == static_cast<std::uint16_t>(wire::ServiceId::Ui) &&
        request.operation.get() == static_cast<std::uint16_t>(wire::UiOperation::Create))
        responsePayloadSize = sizeof(wire::UiCreateResponse);
    const bool inputRead =
        request.serviceId.get() == static_cast<std::uint16_t>(wire::ServiceId::Input) &&
        request.operation.get() == static_cast<std::uint16_t>(wire::InputOperation::ReadBatchV3);
    if (inputRead)
        responsePayloadSize = gHost.inputBatchPayload.empty()
            ? sizeof(wire::InputSnapshotV3Header)
            : gHost.inputBatchPayload.size();
    std::vector<std::byte> response(sizeof(transport::ResponseHeader) + responsePayloadSize);
    auto& header = *reinterpret_cast<transport::ResponseHeader*>(response.data());
    header.totalSize = static_cast<std::uint32_t>(response.size());
    header.correlationId = request.correlationId.get();
    header.serviceId = request.serviceId.get();
    header.operation = request.operation.get();
    wire::Status responseStatus = wire::Status::Ok;
    if (request.serviceId.get() == static_cast<std::uint16_t>(wire::ServiceId::Ui) &&
        request.operation.get() == static_cast<std::uint16_t>(wire::UiOperation::Reply) &&
        !gHost.replyStatuses.empty()) {
        responseStatus = gHost.replyStatuses.front();
        gHost.replyStatuses.pop_front();
    }
    header.status = static_cast<std::uint16_t>(responseStatus);
    if (request.serviceId.get() == static_cast<std::uint16_t>(wire::ServiceId::Ui) &&
        request.operation.get() == static_cast<std::uint16_t>(wire::UiOperation::Create)) {
        wire::UiCreateResponse created{};
        created.handle = 12;
        std::memcpy(response.data() + sizeof(header), &created, sizeof(created));
    } else if (inputRead) {
        if (!gHost.inputBatchPayload.empty()) {
            std::memcpy(response.data() + sizeof(header), gHost.inputBatchPayload.data(),
                        gHost.inputBatchPayload.size());
        } else {
            wire::InputSnapshotV3Header snapshot{};
            snapshot.generation = 1;
            snapshot.flags = static_cast<std::uint32_t>(wire::InputBatchFlag::Baseline);
            std::memcpy(response.data() + sizeof(header), &snapshot, sizeof(snapshot));
        }
    } else if (size > sizeof(request))
        std::memcpy(response.data() + sizeof(header), static_cast<const std::byte*>(bytes) + sizeof(request),
                    size - sizeof(request));
    gHost.responses.push_back(std::move(response));
    return 0;
}

std::int32_t Poll(std::uint32_t session, void* output, std::uint32_t capacity, std::uint32_t* size) {
    CHECK(gHost.open && session == gHost.session);
    *size = 0;
    if (gHost.responses.empty())
        return static_cast<std::int32_t>(wire::Error::NotFound);
    if (capacity < gHost.responses.front().size())
        return static_cast<std::int32_t>(wire::Error::TooLarge);
    *size = static_cast<std::uint32_t>(gHost.responses.front().size());
    std::memcpy(output, gHost.responses.front().data(), *size);
    gHost.responses.pop_front();
    return 0;
}

std::int32_t Cancel(std::uint32_t session, std::uint32_t correlation) {
    CHECK(gHost.open && session == gHost.session);
    for (auto& response : gHost.responses) {
        auto& header = *reinterpret_cast<transport::ResponseHeader*>(response.data());
        if (header.correlationId.get() == correlation) {
            header.status = static_cast<std::uint16_t>(wire::Status::Cancelled);
            header.totalSize = sizeof(header);
            response.resize(sizeof(header));
            return 0;
        }
    }
    if (gHost.deferred && gHost.deferred->correlationId.get() == correlation) {
        std::vector<std::byte> response(sizeof(transport::ResponseHeader));
        auto& header = *reinterpret_cast<transport::ResponseHeader*>(response.data());
        header.totalSize = sizeof(header);
        header.correlationId = correlation;
        header.serviceId = gHost.deferred->serviceId.get();
        header.operation = gHost.deferred->operation.get();
        header.status = static_cast<std::uint16_t>(wire::Status::Cancelled);
        gHost.responses.push_back(std::move(response));
        gHost.deferred.reset();
        return 0;
    }
    return static_cast<std::int32_t>(wire::Error::NotFound);
}

std::int32_t Close(std::uint32_t session) {
    CHECK(session == gHost.session);
    gHost.open = false;
    gHost.openedMajor = 0;
    gHost.responses.clear();
    gHost.deferred.reset();
    return 0;
}

std::uint64_t Time() {
    const auto result = gHost.now;
    gHost.now += gHost.timeStep;
    return result;
}

void Configure() {
    CHECK(guest::ConfigurePlatform({Query, Open, Submit, Poll, Cancel, Close, Time}));
}

template <typename T>
void AppendWire(std::vector<std::byte>& output, const T& value) {
    const auto* begin = reinterpret_cast<const std::byte*>(&value);
    output.insert(output.end(), begin, begin + sizeof(value));
}

void QueueUiEvent(wire::UiEvent event, std::span<const std::byte> payload) {
    std::vector<std::byte> response(sizeof(transport::ResponseHeader) + payload.size());
    transport::ResponseHeader header{};
    header.totalSize = static_cast<std::uint32_t>(response.size());
    header.serviceId = static_cast<std::uint16_t>(wire::ServiceId::Ui);
    header.operation = static_cast<std::uint16_t>(event);
    header.status = static_cast<std::uint16_t>(wire::Status::Ok);
    header.flags = static_cast<std::uint16_t>(transport::ResponseFlag::Event);
    std::memcpy(response.data(), &header, sizeof(header));
    if (!payload.empty())
        std::memcpy(response.data() + sizeof(header), payload.data(), payload.size());
    gHost.responses.push_back(std::move(response));
}

void QueueUiMessage(wire::UiEvent event, std::uint32_t handle, std::uint32_t callId,
                    std::string_view name, std::string_view json) {
    wire::UiMessageHeader header{};
    header.handle = handle;
    header.callId = callId;
    header.nameBytes = static_cast<std::uint32_t>(name.size());
    header.jsonBytes = static_cast<std::uint32_t>(json.size());
    std::vector<std::byte> payload;
    AppendWire(payload, header);
    payload.insert(payload.end(), reinterpret_cast<const std::byte*>(name.data()),
                   reinterpret_cast<const std::byte*>(name.data() + name.size()));
    payload.insert(payload.end(), reinterpret_cast<const std::byte*>(json.data()),
                   reinterpret_cast<const std::byte*>(json.data() + json.size()));
    QueueUiEvent(event, payload);
}

void TestCopyTransportAndBounds() {
    guest::Client client;
    guest::InitializeOptions options;
    options.maximumQueuedRequests = 2;
    CHECK(client.Initialize(options) == wire::Error::Ok);
    CHECK(client.HostVersion().major == 3);
    CHECK(client.HostVersion().buildId == 0x1122334455667788ULL);
    bool pinged{};
    CHECK(client.Ping(0xfeedfaceULL, [&](wire::Status status, std::span<const std::byte> payload) {
        CHECK(status == wire::Status::Ok);
        wire::Decoder decoder(payload);
        std::uint64_t cookie{};
        CHECK(decoder.U64(cookie) && cookie == 0xfeedfaceULL);
        pinged = true;
    }) == wire::Error::Ok);
    CHECK(client.Ping(2) == wire::Error::Ok);
    CHECK(client.Ping(3) == wire::Error::Busy);
    client.Pump();
    CHECK(pinged);
    CHECK(gHost.submissions == 2);
    CHECK(client.GetStatistics().bytesCopied > 0);

    const std::array fileData{std::byte{0x11}, std::byte{0x22}, std::byte{0x33}};
    bool wrote{};
    CHECK(client.FileWrite("file.bin", 0, fileData,
        [&](wire::Status writeStatus, std::span<const std::byte> payload) {
            CHECK(writeStatus == wire::Status::Ok);
            wire::Decoder decoder(payload);
            std::string path;
            std::uint64_t offset{};
            std::span<const std::byte> encodedData;
            CHECK(decoder.String(path) && path == "file.bin" && decoder.U64(offset) && offset == 0);
            CHECK(decoder.Bytes(decoder.remaining(), encodedData));
            CHECK(encodedData.size() == fileData.size());
            CHECK(std::memcmp(encodedData.data(), fileData.data(), fileData.size()) == 0);
            wrote = true;
        }) == wire::Error::Ok);
    client.Pump();
    CHECK(wrote);

    bool frameRateSet{};
    CHECK(client.TimingSetFrameRate(144,
        [&](wire::Status timingStatus, std::span<const std::byte> payload) {
            CHECK(timingStatus == wire::Status::Ok);
            CHECK(payload.size() == sizeof(wire::TimingFrameRatePayload));
            wire::TimingFrameRatePayload value{};
            std::memcpy(&value, payload.data(), sizeof(value));
            CHECK(value.frequency.get() == 144);
            frameRateSet = true;
        }) == wire::Error::Ok);
    client.Pump();
    CHECK(frameRateSet);
    CHECK(client.TimingSetFrameRate(0) == wire::Error::InvalidArgument);

    guest::Request oversized{wire::ServiceId::Core, 2};
    oversized.payload.resize(transport::kMaximumMessageSize);
    CHECK(client.Send(std::move(oversized)) == wire::Error::TooLarge);
    client.Shutdown();
}

void TestAbi2FallbackAndV3InputMethods() {
    gHost.supportV3 = false;
    guest::Client legacy;
    CHECK(legacy.Initialize() == wire::Error::Ok);
    CHECK(legacy.HostVersion().major == 2);
    wire::InputReadRequestV3 read{};
    read.maximumBytes = sizeof(wire::InputSnapshotV3Header);
    CHECK(legacy.InputReadBatchV3(read, {}) == wire::Error::NotSupported);
    legacy.Shutdown();

    guest::InitializeOptions strictOptions;
    strictOptions.allowAbi2Fallback = false;
    CHECK(legacy.Initialize(strictOptions) == wire::Error::AbiMismatch);

    gHost.supportV3 = true;
    guest::Client modern;
    CHECK(modern.Initialize() == wire::Error::Ok);

    wire::InputSnapshotV3Header routedSnapshot{};
    routedSnapshot.generation = 2;
    routedSnapshot.firstSequence = 40;
    routedSnapshot.nextSequence = 42;
    routedSnapshot.flags = static_cast<std::uint32_t>(wire::InputBatchFlag::Routed);
    routedSnapshot.recordCount = 2;
    routedSnapshot.recordBytes = sizeof(wire::InputRecordV3) * 2 +
        sizeof(wire::InputOwnershipV3) + sizeof(wire::InputPointerMotionV3);
    wire::InputRecordV3 ownershipRecord{};
    ownershipRecord.sequence = 40;
    ownershipRecord.type = static_cast<std::uint8_t>(wire::InputRecordType::Ownership);
    ownershipRecord.payloadBytes = sizeof(wire::InputOwnershipV3);
    wire::InputOwnershipV3 ownership{};
    ownership.epoch = 7;
    ownership.keyboardOwner = static_cast<std::uint8_t>(wire::InputOwner::WebUi);
    ownership.pointerOwner = static_cast<std::uint8_t>(wire::InputOwner::Title);
    ownership.textOwner = static_cast<std::uint8_t>(wire::InputOwner::WebUi);
    wire::InputRecordV3 motionRecord{};
    motionRecord.sequence = 41;
    motionRecord.type = static_cast<std::uint8_t>(wire::InputRecordType::PointerMotion);
    motionRecord.deviceId = 12;
    motionRecord.payloadBytes = sizeof(wire::InputPointerMotionV3);
    wire::InputPointerMotionV3 motion{};
    motion.x = 800;
    motion.y = 450;
    motion.deltaX = 12;
    motion.deltaY = -3;
    motion.contentWidth = 1600;
    motion.contentHeight = 900;
    motion.insideContent = 1;
    AppendWire(gHost.inputBatchPayload, routedSnapshot);
    AppendWire(gHost.inputBatchPayload, ownershipRecord);
    AppendWire(gHost.inputBatchPayload, ownership);
    AppendWire(gHost.inputBatchPayload, motionRecord);
    AppendWire(gHost.inputBatchPayload, motion);
    read.maximumBytes = static_cast<std::uint32_t>(gHost.inputBatchPayload.size());

    bool received{};
    CHECK(modern.InputReadBatchV3(
              read,
              [&](wire::Status status, std::span<const std::byte> payload) {
                  CHECK(status == wire::Status::Ok);
                  CHECK(payload.size() == gHost.inputBatchPayload.size());
                  wire::InputSnapshotV3Header snapshot{};
                  std::memcpy(&snapshot, payload.data(), sizeof(snapshot));
                  CHECK(snapshot.generation.get() == 2);
                  CHECK((snapshot.flags.get() & static_cast<std::uint32_t>(
                      wire::InputBatchFlag::Routed)) != 0);
                  CHECK(snapshot.recordCount.get() == 2);
                  std::size_t skipped = sizeof(snapshot);
                  for (std::uint32_t i = 0; i < snapshot.recordCount.get(); ++i) {
                      wire::InputRecordV3 unknownRecord{};
                      std::memcpy(&unknownRecord, payload.data() + skipped,
                                  sizeof(unknownRecord));
                      skipped += sizeof(unknownRecord) + unknownRecord.payloadBytes.get();
                  }
                  CHECK(skipped == payload.size());
                  std::size_t offset = sizeof(snapshot);
                  wire::InputRecordV3 decodedOwnershipRecord{};
                  std::memcpy(&decodedOwnershipRecord, payload.data() + offset,
                              sizeof(decodedOwnershipRecord));
                  offset += sizeof(decodedOwnershipRecord);
                  CHECK(decodedOwnershipRecord.sequence.get() == 40);
                  CHECK(decodedOwnershipRecord.type == static_cast<std::uint8_t>(
                      wire::InputRecordType::Ownership));
                  wire::InputOwnershipV3 decodedOwnership{};
                  std::memcpy(&decodedOwnership, payload.data() + offset,
                              sizeof(decodedOwnership));
                  offset += sizeof(decodedOwnership);
                  CHECK(decodedOwnership.epoch.get() == 7);
                  CHECK(decodedOwnership.keyboardOwner == static_cast<std::uint8_t>(
                      wire::InputOwner::WebUi));
                  wire::InputRecordV3 decodedMotionRecord{};
                  std::memcpy(&decodedMotionRecord, payload.data() + offset,
                              sizeof(decodedMotionRecord));
                  offset += sizeof(decodedMotionRecord);
                  CHECK(decodedMotionRecord.sequence.get() == 41);
                  CHECK(decodedMotionRecord.deviceId.get() == 12);
                  wire::InputPointerMotionV3 decodedMotion{};
                  std::memcpy(&decodedMotion, payload.data() + offset, sizeof(decodedMotion));
                  CHECK(decodedMotion.x.get() == 800 && decodedMotion.y.get() == 450);
                  CHECK(decodedMotion.deltaX.get() == 12 && decodedMotion.deltaY.get() == -3);
                  received = true;
              }) == wire::Error::Ok);
    modern.Pump();
    CHECK(received);
    gHost.inputBatchPayload.clear();
    modern.Shutdown();
}

void TestCancelTimeoutAndCallbackShutdown() {
    guest::Client client;
    guest::InitializeOptions options;
    options.requestTimeoutNs = 100;
    CHECK(client.Initialize(options) == wire::Error::Ok);
    wire::Status status{wire::Status::Ok};
    std::uint32_t correlation{};
    guest::Request queued{wire::ServiceId::Core, 2};
    queued.callback = [&](wire::Status value, std::span<const std::byte>) { status = value; };
    CHECK(client.Send(std::move(queued), &correlation) == wire::Error::Ok);
    CHECK(client.Cancel(correlation) == wire::Error::Ok);
    CHECK(status == wire::Status::Cancelled);

    correlation = 0;
    wire::Encoder cancelPayload;
    cancelPayload.U64(99);
    CHECK(client.Send({wire::ServiceId::Core,
        static_cast<std::uint16_t>(wire::CoreOperation::Ping), cancelPayload.Take()},
        &correlation) == wire::Error::Ok);
    CHECK(correlation != 0);
    CHECK(client.Cancel(correlation) == wire::Error::Ok);
    CHECK(client.Cancel(correlation) == wire::Error::NotFound);

    gHost.respond = false;
    CHECK(client.Ping(1, [&](wire::Status value, std::span<const std::byte>) { status = value; }) == wire::Error::Ok);
    client.Pump();
    const auto admitted = gHost.submissions;
    gHost.now += 101;
    client.Pump();
    CHECK(status == wire::Status::TimedOut);
    CHECK(gHost.submissions == admitted);
    CHECK(client.IsConnected());
    gHost.respond = true;

    CHECK(client.Ping(7, [&](wire::Status value, std::span<const std::byte>) {
        CHECK(value == wire::Status::Ok);
        client.Shutdown();
    }) == wire::Error::Ok);
    client.Pump();
    CHECK(!client.IsConnected());
}

void TestProtocolDisconnectCanReconnect() {
    guest::Client client;
    CHECK(client.Initialize() == wire::Error::Ok);
    gHost.respond = false;
    wire::Status completed{wire::Status::Ok};
    std::uint32_t correlation{};
    guest::Request request{wire::ServiceId::Core,
        static_cast<std::uint16_t>(wire::CoreOperation::Ping)};
    wire::Encoder payload;
    payload.U64(123);
    request.payload = payload.Take();
    request.callback = [&](wire::Status status, std::span<const std::byte>) {
        completed = status;
    };
    CHECK(client.Send(std::move(request), &correlation) == wire::Error::Ok);
    client.Pump();
    CHECK(gHost.deferred.has_value());
    CHECK(client.Cancel(correlation) == wire::Error::Ok);
    CHECK(!gHost.responses.empty());
    reinterpret_cast<transport::ResponseHeader*>(gHost.responses.front().data())->serviceId =
        static_cast<std::uint16_t>(wire::ServiceId::Logging);
    client.Pump();
    CHECK(!client.IsConnected());
    CHECK(!gHost.open);
    CHECK(completed == wire::Status::ProtocolError);

    gHost.respond = true;
    CHECK(client.Initialize() == wire::Error::Ok);
    client.Shutdown();
}

void TestDispatchBudget() {
    guest::Client client;
    CHECK(client.Initialize() == wire::Error::Ok);
    const auto before = gHost.submissions;
    for (std::uint64_t cookie = 0; cookie < 5; ++cookie)
        CHECK(client.Ping(cookie) == wire::Error::Ok);
    gHost.timeStep = 1'000'000ULL;
    client.Pump();
    CHECK(gHost.submissions - before == 2);
    gHost.timeStep = 0;
    client.Pump();
    CHECK(gHost.submissions - before == 5);
    client.Shutdown();
}

void TestThrowingCallbackDoesNotSkipShutdownCompletion() {
    guest::Client client;
    CHECK(client.Initialize() == wire::Error::Ok);
    std::uint32_t completed{};
    CHECK(client.Ping(1, [](wire::Status, std::span<const std::byte>) {
        throw std::runtime_error("client callback failure");
    }) == wire::Error::Ok);
    CHECK(client.Ping(2, [&](wire::Status status, std::span<const std::byte>) {
        CHECK(status == wire::Status::Disconnected);
        ++completed;
    }) == wire::Error::Ok);
    client.Shutdown();
    CHECK(completed == 1);
}

void TestPointerGuestMethods() {
    guest::Client client;
    CHECK(client.Initialize() == wire::Error::Ok);

    wire::PointerPolicyPayload policy{};
    policy.mode = static_cast<std::uint8_t>(wire::PointerMode::CapturedRelative);
    policy.cursor = static_cast<std::uint8_t>(wire::PointerCursor::Arrow);
    policy.surface = static_cast<std::uint8_t>(wire::PointerSurface::Tv);

    bool setPolicy{};
    CHECK(client.WindowSetPointerPolicy(policy,
        [&](wire::Status status, std::span<const std::byte> payload) {
            CHECK(status == wire::Status::Ok);
            CHECK(payload.size() == sizeof(policy));
            const auto* echoed = reinterpret_cast<const wire::PointerPolicyPayload*>(payload.data());
            CHECK(echoed->mode == policy.mode && echoed->surface == policy.surface);
            setPolicy = true;
        }) == wire::Error::Ok);
    bool gotMouse{};
    CHECK(client.InputGetHostMouse(
        [&](wire::Status status, std::span<const std::byte> payload) {
            CHECK(status == wire::Status::Ok);
            CHECK(payload.empty());
            gotMouse = true;
        }) == wire::Error::Ok);
    bool gotPolicy{};
    CHECK(client.WindowGetPointerPolicy(
        [&](wire::Status status, std::span<const std::byte> payload) {
            CHECK(status == wire::Status::Ok);
            CHECK(payload.empty());
            gotPolicy = true;
        }) == wire::Error::Ok);
    bool setFullscreen{};
    CHECK(client.WindowSetFullscreen(true,
        [&](wire::Status status, std::span<const std::byte> payload) {
            CHECK(status == wire::Status::Ok);
            CHECK(payload.size() == sizeof(wire::WindowBooleanPayload));
            const auto* value = reinterpret_cast<const wire::WindowBooleanPayload*>(payload.data());
            CHECK(value->enabled == 1);
            setFullscreen = true;
        }) == wire::Error::Ok);
    bool setPauseOnFocusLoss{};
    CHECK(client.WindowSetPauseOnFocusLoss(true,
        [&](wire::Status status, std::span<const std::byte> payload) {
            CHECK(status == wire::Status::Ok);
            CHECK(payload.size() == sizeof(wire::WindowBooleanPayload));
            const auto* value = reinterpret_cast<const wire::WindowBooleanPayload*>(payload.data());
            CHECK(value->enabled == 1);
            setPauseOnFocusLoss = true;
        }) == wire::Error::Ok);
    client.Pump();
    CHECK(setPolicy && gotMouse && gotPolicy && setFullscreen && setPauseOnFocusLoss);
    client.Shutdown();
}

void TestMemoryLayoutQuery() {
    guest::MemoryLayout layout{};
    CHECK(guest::QueryMemoryLayout(layout) == wire::Error::Ok);
    CHECK(layout.mem2Base == 0x10000000);
    CHECK(layout.mem2End == 0x60000000);
    CHECK(layout.mappedMemoryBase == 0x60000000);
    CHECK(layout.mappedMemoryEnd == 0xa0000000);
}

void TestUiClientOpenEventsReplyAndCancel() {
    guest::Client client;
    CHECK(client.Initialize() == wire::Error::Ok);
    guest::UiClient ui(client);
    CHECK(ui.Initialize() == wire::Error::Ok);
    client.Pump();

    guest::UiHandle opened{};
    guest::UiOpenOptions options;
    options.width = 960;
    options.height = 540;
    options.contextJson = R"({"page":"settings"})";
    CHECK(ui.Open("main", options, [&](const guest::UiOpenResult& result) {
        CHECK(result);
        CHECK(result.handle == 12);
        opened = result.handle;
    }) == wire::Error::Ok);
    client.Pump();
    CHECK(opened == 12);

    bool ready{};
    bool messaged{};
    bool closed{};
    ui.OnReady([&](guest::UiHandle handle, std::string_view json) {
        CHECK(handle == opened && json == R"({"mounted":true})");
        ready = true;
    });
    CHECK(ui.OnMessage("dialog.closed", [&](const guest::UiMessage& message) {
        CHECK(message.handle == opened && message.dataJson == R"({"reason":"user"})");
        messaged = true;
    }) == wire::Error::Ok);
    ui.OnClosed([&](guest::UiHandle handle, guest::UiCloseReason reason) {
        CHECK(handle == opened && reason == guest::UiCloseReason::User);
        closed = true;
    });
    QueueUiMessage(wire::UiEvent::Ready, opened, 0, "", R"({"mounted":true})");
    QueueUiMessage(wire::UiEvent::Message, opened, 0, "dialog.closed", R"({"reason":"user"})");
    wire::UiClosedEvent closedEvent{};
    closedEvent.handle = opened;
    closedEvent.reason = static_cast<std::uint8_t>(wire::UiCloseReason::User);
    std::vector<std::byte> closedPayload;
    AppendWire(closedPayload, closedEvent);
    QueueUiEvent(wire::UiEvent::Closed, closedPayload);
    client.Pump();
    CHECK(ready && messaged && closed);

    bool called{};
    CHECK(ui.OnCall("settings.get", [&](guest::UiCall call) {
        CHECK(call.Handle() == opened && call.CallId() == 45);
        CHECK(call.DataJson() == "{}");
        CHECK(call.Resolve(R"({"volume":80})") == wire::Error::Ok);
        CHECK(call.Resolve("null") == wire::Error::Busy);
        called = true;
    }) == wire::Error::Ok);
    QueueUiMessage(wire::UiEvent::Call, opened, 45, "settings.get", "{}");
    client.Pump();
    CHECK(called);
    client.Pump();

    guest::UiCall pending;
    CHECK(ui.OnCall("database.load", [&](guest::UiCall call) { pending = std::move(call); }) == wire::Error::Ok);
    QueueUiMessage(wire::UiEvent::Call, opened, 46, "database.load", "{}");
    client.Pump();
    CHECK(pending && !pending.IsCancelled());
    wire::UiMessageHeader cancel{};
    cancel.handle = opened;
    cancel.callId = 46;
    std::vector<std::byte> cancelPayload;
    AppendWire(cancelPayload, cancel);
    QueueUiEvent(wire::UiEvent::Cancel, cancelPayload);
    client.Pump();
    CHECK(pending.IsCancelled());
    CHECK(pending.Resolve("null") == wire::Error::Cancelled);

    guest::UiCall retryable;
    CHECK(ui.OnCall("reply.retry", [&](guest::UiCall call) { retryable = std::move(call); }) == wire::Error::Ok);
    QueueUiMessage(wire::UiEvent::Call, opened, 47, "reply.retry", "{}");
    client.Pump();
    CHECK(retryable);
    for (std::uint64_t cookie = 0; cookie < 128; ++cookie)
        CHECK(client.Ping(cookie) == wire::Error::Ok);
    CHECK(retryable.Resolve("true") == wire::Error::Busy);
    client.Pump();
    client.Pump();
    CHECK(retryable.Resolve("true") == wire::Error::Ok);
    client.Pump();

    guest::UiCall acknowledged;
    CHECK(ui.OnCall("reply.acknowledged", [&](guest::UiCall call) {
        acknowledged = std::move(call);
    }) == wire::Error::Ok);
    QueueUiMessage(wire::UiEvent::Call, opened, 48, "reply.acknowledged", "{}");
    client.Pump();
    CHECK(acknowledged);
    std::vector<wire::Status> replyStatuses;
    gHost.replyStatuses = {wire::Status::Busy, wire::Status::Ok};
    CHECK(acknowledged.ResolveAcknowledged("true", [&](wire::Status status,
                                                        std::span<const std::byte>) {
        replyStatuses.push_back(status);
    }) == wire::Error::Ok);
    client.Pump();
    CHECK(replyStatuses == std::vector<wire::Status>{wire::Status::Busy});
    CHECK(acknowledged.ResolveAcknowledged("true", [&](wire::Status status,
                                                        std::span<const std::byte>) {
        replyStatuses.push_back(status);
    }) == wire::Error::Ok);
    client.Pump();
    CHECK(replyStatuses ==
          std::vector<wire::Status>({wire::Status::Busy, wire::Status::Ok}));
    CHECK(acknowledged.Resolve("true") == wire::Error::Busy);

    std::vector<guest::UiCall> saturatedCalls;
    guest::UiCall otherViewCall;
    guest::UiHandle overloadErrorHandle{};
    CHECK(ui.OnCall("reply.saturated", [&](guest::UiCall call) {
        saturatedCalls.push_back(std::move(call));
    }) == wire::Error::Ok);
    ui.OnError([&](guest::UiHandle handle, std::string_view) {
        overloadErrorHandle = handle;
    });
    CHECK(ui.OnCall("reply.other-view", [&](guest::UiCall call) {
        otherViewCall = std::move(call);
    }) == wire::Error::Ok);
    QueueUiMessage(wire::UiEvent::Call, 13, 900, "reply.other-view", "{}");
    for (std::uint32_t callId = 1'000; callId < 1'064; ++callId)
        QueueUiMessage(wire::UiEvent::Call, opened, callId, "reply.saturated", "{}");
    client.Pump();
    client.Pump();
    CHECK(saturatedCalls.size() == 63);
    CHECK(overloadErrorHandle == opened);
    for (const auto& call : saturatedCalls)
        CHECK(call.IsCancelled());
    CHECK(otherViewCall && !otherViewCall.IsCancelled());
    CHECK(otherViewCall.Resolve("null") == wire::Error::Ok);

    CHECK(ui.Emit(opened, "game.state", R"({"paused":false})") == wire::Error::Ok);
    CHECK(ui.SetVisible(opened, false) == wire::Error::Ok);
    CHECK(ui.SetBounds(opened, {100, 100, 800, 450}) == wire::Error::Ok);
    CHECK(ui.Focus(opened) == wire::Error::Ok);
    CHECK(ui.SetTitle(opened, "AquaU Web UI") == wire::Error::Ok);
    CHECK(ui.SetInteractive(opened, true) == wire::Error::Ok);
    CHECK(ui.Emit(opened, "cemu.reserved", "null") == wire::Error::InvalidArgument);
    CHECK(ui.Emit(opened, "game.invalid", "not json") == wire::Error::InvalidArgument);
    client.Pump();
    ui.Shutdown();
    CHECK(ui.Close(opened) == wire::Error::Disconnected);
    CHECK(ui.Emit(opened, "game.state", "null") == wire::Error::Disconnected);
    CHECK(ui.SetVisible(opened, true) == wire::Error::Disconnected);
    client.Pump();
    client.Shutdown();
}

void TestUiClientLifetimeAndExclusiveSubscription() {
    auto client = std::make_unique<guest::Client>();
    CHECK(client->Initialize() == wire::Error::Ok);
    auto first = std::make_unique<guest::UiClient>(*client);
    guest::UiClient second(*client);
    CHECK(first->Initialize() == wire::Error::Ok);
    CHECK(second.Initialize() == wire::Error::Busy);
    client->Pump();

    first->Shutdown();
    CHECK(second.Initialize() == wire::Error::Busy);
    client->Pump();
    CHECK(second.Initialize() == wire::Error::Ok);
    client->Pump();

    guest::UiCall pending;
    CHECK(second.OnCall("database.load", [&](guest::UiCall call) {
        pending = std::move(call);
    }) == wire::Error::Ok);
    QueueUiMessage(wire::UiEvent::Call, 12, 48, "database.load", "{}");
    client->Pump();
    CHECK(pending && !pending.IsCancelled());

    client.reset();
    CHECK(pending.IsCancelled());
    CHECK(pending.Resolve("null") == wire::Error::Cancelled);
    CHECK(second.Close(12) == wire::Error::Disconnected);
    first.reset();

    guest::Client reconnectingClient;
    CHECK(reconnectingClient.Initialize() == wire::Error::Ok);
    guest::UiClient reconnectingUi(reconnectingClient);
    CHECK(reconnectingUi.Initialize() == wire::Error::Ok);
    reconnectingClient.Pump();
    reconnectingClient.Shutdown();
    CHECK(reconnectingUi.Close(12) == wire::Error::Disconnected);
    CHECK(reconnectingClient.Initialize() == wire::Error::Ok);
    CHECK(reconnectingUi.Initialize() == wire::Error::Ok);
    reconnectingClient.Pump();
    reconnectingUi.Shutdown();
    reconnectingClient.Pump();
    reconnectingClient.Shutdown();
}

} // namespace

int main() {
    Configure();
    TestCopyTransportAndBounds();
    TestAbi2FallbackAndV3InputMethods();
    TestCancelTimeoutAndCallbackShutdown();
    TestProtocolDisconnectCanReconnect();
    TestDispatchBudget();
    TestThrowingCallbackDoesNotSkipShutdownCompletion();
    TestPointerGuestMethods();
    TestMemoryLayoutQuery();
    TestUiClientOpenEventsReplyAndCancel();
    TestUiClientLifetimeAndExclusiveSubscription();
    return 0;
}
