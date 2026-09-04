#include "cemuextend/services.hpp"
#include "cemuextend/transport.hpp"

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace cemuextend;

namespace {
[[noreturn]] void Fail(const char* expression, int line) {
    std::cerr << "CHECK failed at line " << line << ": " << expression << '\n';
    std::abort();
}
#define CHECK(value) do { if (!(value)) Fail(#value, __LINE__); } while (false)
}

int main() {
    wire::Be16 value16{0x1234};
    wire::BeI16 signedValue16{-12345};
    wire::Be32 value32{0x12345678};
    wire::Be64 value64{0x0123456789abcdefULL};
    const auto* bytes16 = reinterpret_cast<const std::uint8_t*>(&value16);
    const auto* bytes32 = reinterpret_cast<const std::uint8_t*>(&value32);
    const auto* bytes64 = reinterpret_cast<const std::uint8_t*>(&value64);
    CHECK(bytes16[0] == 0x12 && bytes16[1] == 0x34 && value16.get() == 0x1234);
    const auto* signedBytes16 = reinterpret_cast<const std::uint8_t*>(&signedValue16);
    CHECK(signedBytes16[0] == 0xcf && signedBytes16[1] == 0xc7 &&
          signedValue16.get() == -12345);
    CHECK(bytes32[0] == 0x12 && bytes32[3] == 0x78 && value32.get() == 0x12345678);
    CHECK(bytes64[0] == 0x01 && bytes64[7] == 0xef &&
          value64.get() == 0x0123456789abcdefULL);

    wire::Encoder encoder;
    encoder.U8(9);
    encoder.U16(0x1234);
    encoder.U32(0x12345678);
    encoder.U64(0x0123456789abcdefULL);
    CHECK(encoder.String("CemuExtend ABI 2"));
    wire::Decoder decoder(encoder.data());
    std::uint8_t u8{};
    std::uint16_t u16{};
    std::uint32_t u32{};
    std::uint64_t u64{};
    std::string text;
    CHECK(decoder.U8(u8) && u8 == 9);
    CHECK(decoder.U16(u16) && u16 == 0x1234);
    CHECK(decoder.U32(u32) && u32 == 0x12345678);
    CHECK(decoder.U64(u64) && u64 == 0x0123456789abcdefULL);
    CHECK(decoder.String(text) && text == "CemuExtend ABI 2");
    CHECK(decoder.remaining() == 0);

    static_assert(transport::kAbiMajor == 2);
    static_assert(transport::kAbiMinor == 3);
    static_assert(transport::kLatestAbiMajor == 3);
    static_assert(transport::kLatestAbiMinor == 0);
    static_assert(transport::kMaximumMessageSize == 64U * 1024U);
    static_assert(sizeof(transport::RequestHeader) == 16);
    static_assert(sizeof(transport::ResponseHeader) == 16);
    static_assert(sizeof(transport::MemoryLayout) == 16);
    static_assert(sizeof(transport::InfoV3) == 64);
    static_assert(sizeof(transport::OpenOptionsV3) == 24);
    static_assert(sizeof(wire::TextEventPayload) == 32);
    static_assert(sizeof(wire::TextInputRequestHeader) == 28);
    static_assert(sizeof(wire::TextCompositionEventHeader) == 60);
    static_assert(sizeof(wire::MouseEventPayloadV2) == 76);
    static_assert(sizeof(wire::PointerPolicyPayload) == 8);
    static_assert(sizeof(wire::WindowBooleanPayload) == 4);
    static_assert(static_cast<std::uint16_t>(wire::WindowOperation::SetFullscreen) == 4);
    static_assert(static_cast<std::uint16_t>(wire::WindowOperation::SetPauseOnFocusLoss) == 5);
    static_assert(sizeof(wire::InputReadRequestV3) == 24);
    static_assert(sizeof(wire::InputSnapshotV3Header) == 168);
    static_assert(sizeof(wire::InputRecordV3) == 36);
    static_assert(offsetof(wire::InputRecordV3, sequence) == 0);
    static_assert(offsetof(wire::InputRecordV3, timestampNs) == 8);
    static_assert(offsetof(wire::InputRecordV3, type) == 16);
    static_assert(offsetof(wire::InputRecordV3, flags) == 17);
    static_assert(offsetof(wire::InputRecordV3, usagePage) == 18);
    static_assert(offsetof(wire::InputRecordV3, usage) == 20);
    static_assert(offsetof(wire::InputRecordV3, deviceId) == 22);
    static_assert(offsetof(wire::InputRecordV3, value) == 24);
    static_assert(offsetof(wire::InputRecordV3, auxiliary) == 28);
    static_assert(offsetof(wire::InputRecordV3, payloadBytes) == 32);
    static_assert(sizeof(wire::InputOwnershipV3) == 8);
    static_assert(sizeof(wire::InputPointerMotionV3) == 28);
    static_assert(sizeof(wire::InputTextChunkV3) == 48);
    static_assert(sizeof(wire::ObservedVpadState) == 60);
    static_assert(sizeof(wire::DiagnosticsPayload) == 72);
    static_assert(static_cast<std::uint16_t>(wire::ServiceId::Ui) == 11);
    static_assert(static_cast<std::uint16_t>(wire::ServiceId::Timing) == 12);
    static_assert(static_cast<std::uint16_t>(wire::ServiceId::Media) == 13);
    static_assert(static_cast<std::uint16_t>(wire::ServiceId::Microphone) == 14);
    static_assert(static_cast<std::uint8_t>(wire::InputRecordType::TextAction) == 9);
    static_assert(sizeof(wire::TextActionEventHeader) == 40);
    static_assert(sizeof(wire::MicrophoneProbeResponse) == 12);
    static_assert(sizeof(wire::MicrophoneOpenRequest) == 12);
    static_assert(sizeof(wire::MicrophoneOpenResponse) == 16);
    static_assert(sizeof(wire::MicrophoneReadRequest) == 8);
    static_assert(sizeof(wire::MicrophoneReadResponse) == 24);
    static_assert(sizeof(wire::TimingFrameRatePayload) == 4);
    static_assert(sizeof(wire::UiCreateRequestHeader) == 20);
    static_assert(sizeof(wire::UiMessageHeader) == 20);
    static_assert(sizeof(wire::UiReplyHeader) == 16);
    static_assert(sizeof(wire::UiBoundsRequest) == 20);
    static_assert(static_cast<std::uint32_t>(wire::InputBatchFlag::Routed) == 1U << 3U);
    static_assert(static_cast<std::uint8_t>(wire::InputRecordType::Ownership) == 7);
    static_assert(static_cast<std::uint8_t>(wire::InputRecordType::PointerMotion) == 8);
    static_assert(static_cast<std::uint8_t>(wire::InputOwner::Title) == 0);
    static_assert(static_cast<std::uint8_t>(wire::InputOwner::WebUi) == 1);
    static_assert(static_cast<std::uint8_t>(wire::InputOwner::None) == 2);

    wire::DiagnosticsPayload diagnostics{};
    diagnostics.graphicsApi = static_cast<std::uint32_t>(wire::GraphicsApi::OpenGL);
    CHECK(static_cast<wire::GraphicsApi>(diagnostics.graphicsApi.get()) ==
          wire::GraphicsApi::OpenGL);

    wire::TimingFrameRatePayload frameRate{};
    frameRate.frequency = 144;
    CHECK(frameRate.frequency.get() == 144);

    wire::MouseEventPayloadV2 mouse{};
    mouse.x = 640;
    mouse.y = 360;
    mouse.normalizedX = 0.5f;
    mouse.normalizedY = 0.5f;
    mouse.contentWidth = 1280;
    mouse.contentHeight = 720;
    mouse.surface = static_cast<std::uint8_t>(wire::PointerSurface::Tv);
    mouse.flags = static_cast<std::uint8_t>(wire::MouseEventFlag::RawRelative);
    CHECK(mouse.x.get() == 640 && mouse.y.get() == 360);
    CHECK(mouse.normalizedX.get() == 0.5f && mouse.normalizedY.get() == 0.5f);
    CHECK(mouse.contentWidth.get() == 1280 && mouse.contentHeight.get() == 720);
    CHECK(mouse.flags == static_cast<std::uint8_t>(wire::MouseEventFlag::RawRelative));

    wire::PointerPolicyPayload policy{};
    policy.mode = static_cast<std::uint8_t>(wire::PointerMode::VisibleAbsolute);
    policy.cursor = static_cast<std::uint8_t>(wire::PointerCursor::Hand);
    policy.flags = static_cast<std::uint32_t>(wire::PointerPolicyFlag::PreferRawMouse) |
                   static_cast<std::uint32_t>(wire::PointerPolicyFlag::ConfineToContent);
    CHECK(policy.mode == 1 && policy.cursor == 7);
    CHECK((policy.flags.get() & static_cast<std::uint32_t>(
        wire::PointerPolicyFlag::ConfineToContent)) != 0);

    wire::InputRecordV3 record{};
    record.sequence = 0x0102030405060708ULL;
    record.timestampNs = 0x1112131415161718ULL;
    record.type = static_cast<std::uint8_t>(wire::InputRecordType::PointerMotion);
    record.deviceId = 0x192a;
    record.payloadBytes = sizeof(wire::InputPointerMotionV3);
    const auto* recordBytes = reinterpret_cast<const std::uint8_t*>(&record);
    CHECK(recordBytes[0] == 0x01 && recordBytes[7] == 0x08);
    CHECK(recordBytes[8] == 0x11 && recordBytes[15] == 0x18);
    CHECK(recordBytes[16] == 8);
    CHECK(recordBytes[22] == 0x19 && recordBytes[23] == 0x2a);
    CHECK(recordBytes[32] == 0 && recordBytes[35] == sizeof(wire::InputPointerMotionV3));

    wire::TextActionEventHeader textAction{};
    textAction.requestId = 0x10203040;
    textAction.revision = 0x50607080;
    textAction.textBytes = 3;
    textAction.action = static_cast<std::uint8_t>(wire::TextAction::Commit);
    const auto* textActionBytes = reinterpret_cast<const std::uint8_t*>(&textAction);
    CHECK(textActionBytes[24] == 0x10 && textActionBytes[27] == 0x40);
    CHECK(textActionBytes[28] == 0x50 && textActionBytes[31] == 0x80);
    CHECK(textActionBytes[32] == 0 && textActionBytes[35] == 3);
    CHECK(textActionBytes[36] == static_cast<std::uint8_t>(wire::TextAction::Commit));

    wire::MicrophoneReadResponse microphone{};
    microphone.handle = 0x01020304;
    microphone.sampleCount = 96;
    microphone.droppedSamples = 7;
    microphone.captureTimeNs = 0x1112131415161718ULL;
    microphone.flags = static_cast<std::uint8_t>(wire::MicrophoneReadFlag::Discontinuity);
    const auto* microphoneBytes = reinterpret_cast<const std::uint8_t*>(&microphone);
    CHECK(microphoneBytes[0] == 0x01 && microphoneBytes[3] == 0x04);
    CHECK(microphoneBytes[4] == 0 && microphoneBytes[7] == 96);
    CHECK(microphoneBytes[12] == 0x11 && microphoneBytes[19] == 0x18);
    CHECK(microphoneBytes[20] ==
          static_cast<std::uint8_t>(wire::MicrophoneReadFlag::Discontinuity));

    wire::InputOwnershipV3 ownership{};
    ownership.epoch = 0x21222324;
    ownership.keyboardOwner = static_cast<std::uint8_t>(wire::InputOwner::WebUi);
    ownership.pointerOwner = static_cast<std::uint8_t>(wire::InputOwner::Title);
    ownership.textOwner = static_cast<std::uint8_t>(wire::InputOwner::WebUi);
    ownership.flags = static_cast<std::uint8_t>(wire::InputOwnershipFlag::WebUiTextFocused) |
        static_cast<std::uint8_t>(wire::InputOwnershipFlag::WebUiPointerCaptured);
    const auto* ownershipBytes = reinterpret_cast<const std::uint8_t*>(&ownership);
    CHECK(ownershipBytes[0] == 0x21 && ownershipBytes[3] == 0x24);
    CHECK(ownershipBytes[4] == 1 && ownershipBytes[5] == 0 && ownershipBytes[6] == 1);
    CHECK(ownershipBytes[7] == 3);

    wire::InputPointerMotionV3 motion{};
    motion.x = -2;
    motion.y = 3;
    motion.deltaX = -4;
    motion.deltaY = 5;
    motion.contentWidth = 3840;
    motion.contentHeight = 2160;
    motion.surface = static_cast<std::uint8_t>(wire::PointerSurface::Drc);
    motion.insideContent = 1;
    motion.focused = 1;
    motion.rawRelative = 1;
    CHECK(motion.x.get() == -2 && motion.y.get() == 3);
    CHECK(motion.deltaX.get() == -4 && motion.deltaY.get() == 5);
    CHECK(motion.contentWidth.get() == 3840 && motion.contentHeight.get() == 2160);
    CHECK(motion.surface == static_cast<std::uint8_t>(wire::PointerSurface::Drc));
    CHECK(motion.insideContent == 1 && motion.focused == 1 && motion.rawRelative == 1);

    wire::ObservedVpadState mapped{};
    mapped.flags = static_cast<std::uint8_t>(wire::MappedInputFlag::ReplacePhysical);
    CHECK(mapped.flags == 1);
    CHECK(mapped.reserved[0] == std::byte{} && mapped.reserved[1] == std::byte{});
    return 0;
}
