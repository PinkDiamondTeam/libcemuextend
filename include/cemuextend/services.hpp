#pragma once

#include "cemuextend/wire.hpp"

#include <bit>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cemuextend::wire {

enum class Status : std::uint16_t {
    Ok = 0,
    InvalidArgument = 1,
    PermissionDenied = 2,
    NotSupported = 3,
    Busy = 4,
    NotFound = 5,
    TooLarge = 6,
    ProtocolError = 7,
    IoError = 8,
    TimedOut = 9,
    Disconnected = 10,
    Cancelled = 11,
};

enum class CoreOperation : std::uint16_t {
    GetServices = 1,
    Ping = 2,
    GetVersion = 3,
    Subscribe = 4,
    Unsubscribe = 5,
    GetStatistics = 6,
    Cancel = 7,
};

enum class CoreEvent : std::uint16_t {
    ServicesChanged = 1,
    Closing = 2,
};

enum class InputOperation : std::uint16_t {
    InjectGuest = 1,
    InjectMapped = 2,
    GetObserved = 3,
    GetHostMouse = 4,
    SetTextInput = 5,
    ReadBatchV3 = 6,
    SetTextInputV3 = 7,
};

enum class InputEvent : std::uint16_t {
    Keyboard = 1,
    Mouse = 2,
    Controller = 3,
    MouseV2 = 4,
    Text = 5,
    TextComposition = 6,
    TextAction = 7,
};

enum class TextInputFlag : std::uint8_t {
    None = 0,
    Active = 1U << 0,
    Multiline = 1U << 1,
    TextActions = 1U << 2,
};

enum class InputBatchFlag : std::uint32_t {
    None = 0,
    Baseline = 1U << 0U,
    More = 1U << 1U,
    JournalOverflow = 1U << 2U,
    // This host supports the ordered ownership and pointer-motion records.
    // Readers which do not understand these records may skip them using
    // payloadBytes and continue using the aggregate surface snapshot.
    Routed = 1U << 3U,
};

enum class InputRecordType : std::uint8_t {
    Key = 1,
    MouseButton = 2,
    MouseWheel = 3,
    Focus = 4,
    DeviceReset = 5,
    TextChunk = 6,
    Ownership = 7,
    PointerMotion = 8,
    TextAction = 9,
};

enum class TextAction : std::uint8_t {
    Commit = 1,
    Cancel = 2,
};

enum class InputOwner : std::uint8_t {
    Title = 0,
    WebUi = 1,
    None = 2,
};

enum class InputOwnershipFlag : std::uint8_t {
    None = 0,
    WebUiTextFocused = 1U << 0U,
    WebUiPointerCaptured = 1U << 1U,
};

enum class InputRecordFlag : std::uint8_t {
    None = 0,
    Pressed = 1U << 0U,
    TextBegin = 1U << 1U,
    TextEnd = 1U << 2U,
    TextCommit = 1U << 3U,
    TextPreedit = 1U << 4U,
};

enum class InputUsagePage : std::uint16_t {
    GenericDesktop = 0x0001,
    Keyboard = 0x0007,
    Button = 0x0009,
    Consumer = 0x000c,
};

enum class InputState : std::uint16_t {
    RawSnapshot = 1,
    WindowSnapshot = 2,
    ObservedVpad0 = 3,
    ObservedVpad1 = 4,
};

enum class LoggingOperation : std::uint16_t { Write = 1 };
enum class LogLevel : std::uint8_t { Trace, Debug, Info, Warning, Error, Critical };

enum class ConfigurationOperation : std::uint16_t {
    Get = 1,
    Set = 2,
    Delete = 3,
    List = 4,
};

enum class ValueType : std::uint8_t {
    Boolean = 1,
    SignedInteger = 2,
    UnsignedInteger = 3,
    Float = 4,
    String = 5,
    Bytes = 6,
};

enum class FileOperation : std::uint16_t {
    Stat = 1,
    List = 2,
    Read = 3,
    Write = 4,
    Mkdir = 5,
    Remove = 6,
    Rename = 7,
};

enum class ClipboardOperation : std::uint16_t { Get = 1, Set = 2 };
enum class WindowOperation : std::uint16_t {
    Get = 1,
    SetPointerPolicy = 2,
    GetPointerPolicy = 3,
    SetFullscreen = 4,
    SetPauseOnFocusLoss = 5,
};
enum class WindowEvent : std::uint16_t { Changed = 1 };
enum class WindowState : std::uint16_t { Snapshot = 1 };
enum class CaptureOperation : std::uint16_t { Open = 1, Read = 2, Close = 3 };
enum class DiagnosticsOperation : std::uint16_t { Get = 1 };

enum class TimingOperation : std::uint16_t {
    GetFrameRate = 1,
    SetFrameRate = 2,
};

struct TimingFrameRatePayload {
    BeI32 frequency;
};

static_assert(sizeof(TimingFrameRatePayload) == 4);
static_assert(IsWireType<TimingFrameRatePayload>);

enum class GraphicsApi : std::uint32_t {
    Unknown = 0,
    OpenGL = 1,
    Vulkan = 2,
    Metal = 3,
};

// A host-side fetch. The host cannot answer a request that takes network time
// inside the dispatch call, so a transfer is started, polled, and released --
// the same shape the capture service uses for a frame it has to hand over in
// pieces.
enum class HttpOperation : std::uint16_t {
    Start = 1,
    Poll = 2,
    Release = 3,
};

enum class HttpState : std::uint8_t {
    Pending = 0,
    Complete = 1,
    Failed = 2,
};

enum class MediaOperation : std::uint16_t {
    Probe = 1,
    Open = 2,
    Control = 3,
    Status = 4,
    ReadFrame = 5,
    Close = 6,
};

enum class MediaControl : std::uint8_t { Play = 1, Pause = 2, Seek = 3, Previous = 4, Next = 5, Stop = 6 };
enum class MediaState : std::uint8_t { Opening = 0, Playing = 1, Paused = 2, Ended = 3, Failed = 4, Closed = 5 };
enum class MediaFrameState : std::uint8_t { Pending = 0, Ready = 1, Superseded = 2, Ended = 3, Failed = 4 };

enum class MicrophoneOperation : std::uint16_t {
    Probe = 1,
    Open = 2,
    Read = 3,
    Close = 4,
};

enum class MicrophoneSampleFormat : std::uint8_t {
    PcmS16BigEndian = 1,
};

enum class MicrophoneReadFlag : std::uint8_t {
    None = 0,
    Discontinuity = 1U << 0U,
};

enum class UiOperation : std::uint16_t {
    Create = 1,
    Close = 2,
    Emit = 3,
    Reply = 4,
    SetVisible = 5,
    SetBounds = 6,
    Focus = 7,
    SetTitle = 8,
    SetInteractive = 9,
};

enum class UiEvent : std::uint16_t {
    Ready = 1,
    Closed = 2,
    Call = 3,
    Message = 4,
    Cancel = 5,
    BoundsChanged = 6,
    FocusChanged = 7,
    Error = 8,
};

enum class UiMode : std::uint8_t { Window = 0, Overlay = 1 };
enum class UiSurface : std::uint8_t { Tv = 0, Drc = 1 };
enum class UiCloseReason : std::uint8_t {
    User = 0,
    Wps = 1,
    JavaScript = 2,
    ModUnloaded = 3,
    ConnectionClosed = 4,
    GameClosed = 5,
    CemuClosed = 6,
    PageReloaded = 7,
    RendererCrashed = 8,
    InternalError = 9,
};

inline constexpr std::uint32_t kMaximumUiJsonBytes = 60U * 1024U;
inline constexpr std::uint32_t kMaximumUiContextBytes = 32U * 1024U;
inline constexpr std::uint32_t kMaximumUiNameBytes = 128U;

struct UiCreateRequestHeader {
    Be32 viewBytes;
    Be32 contextBytes;
    BeI32 width;
    BeI32 height;
    std::uint8_t mode{};
    std::uint8_t surface{};
    std::uint8_t visible{};
    std::uint8_t interactive{};
};

struct UiCreateResponse {
    Be32 handle;
};

struct UiMessageHeader {
    Be32 handle;
    Be32 callId;
    Be32 nameBytes;
    Be32 jsonBytes;
    Be32 flags;
};

struct UiReplyHeader {
    Be32 handle;
    Be32 callId;
    Be32 jsonBytes;
    std::uint8_t success{};
    std::array<std::byte, 3> reserved{};
};

struct UiHandleRequest {
    Be32 handle;
};

struct UiVisibleRequest {
    Be32 handle;
    std::uint8_t visible{};
    std::array<std::byte, 3> reserved{};
};

struct UiBoundsRequest {
    Be32 handle;
    BeI32 x;
    BeI32 y;
    BeI32 width;
    BeI32 height;
};

struct UiTitleRequestHeader {
    Be32 handle;
    Be32 titleBytes;
};

struct UiInteractiveRequest {
    Be32 handle;
    std::uint8_t interactive{};
    std::array<std::byte, 3> reserved{};
};

struct UiClosedEvent {
    Be32 handle;
    std::uint8_t reason{};
    std::array<std::byte, 3> reserved{};
};

struct UiBoundsEvent {
    Be32 handle;
    BeI32 x;
    BeI32 y;
    BeI32 width;
    BeI32 height;
};

struct UiFocusEvent {
    Be32 handle;
    std::uint8_t focused{};
    std::array<std::byte, 3> reserved{};
};
enum class DiagnosticsState : std::uint16_t { Snapshot = 1 };

enum class InputOrigin : std::uint8_t {
    Physical = 1,
    CemuMapped = 2,
    ClientInjected = 3,
    ObservedVpad = 4,
};

enum class InputChannel : std::uint8_t {
    Keyboard = 1,
    Mouse = 2,
    Controller = 3,
    Vpad0 = 4,
    Vpad1 = 5,
};

enum class PointerMode : std::uint8_t {
    Default = 0,
    VisibleAbsolute = 1,
    HiddenAbsolute = 2,
    CapturedRelative = 3,
};

enum class PointerCursor : std::uint8_t {
    Arrow = 0,
    TextInput = 1,
    ResizeAll = 2,
    ResizeNS = 3,
    ResizeEW = 4,
    ResizeNESW = 5,
    ResizeNWSE = 6,
    Hand = 7,
    NotAllowed = 8,
};

enum class PointerSurface : std::uint8_t {
    Tv = 0,
    Drc = 1,
};

enum class MouseButton : std::uint32_t {
    Left = 1U << 0,
    Right = 1U << 1,
    Middle = 1U << 2,
    X1 = 1U << 3,
    X2 = 1U << 4,
};

enum class PointerPolicyFlag : std::uint32_t {
    None = 0,
    PreferRawMouse = 1U << 0,
    DisableRawMouse = 1U << 1,
    ConfineToContent = 1U << 2,
};

enum class MouseEventFlag : std::uint8_t {
    None = 0,
    RawRelative = 1U << 0,
};

enum class MappedInputFlag : std::uint8_t {
    None = 0,
    ReplacePhysical = 1U << 0,
};

struct BeFloat {
    Be32 bits{};
    BeFloat() = default;
    explicit BeFloat(float value) : bits(std::bit_cast<std::uint32_t>(value)) {}
    BeFloat& operator=(float value) noexcept {
        bits = std::bit_cast<std::uint32_t>(value);
        return *this;
    }
    [[nodiscard]] float get() const noexcept { return std::bit_cast<float>(bits.get()); }
};

struct EventIdentity {
    Be64 eventId;
    Be64 parentEventId;
    std::uint8_t origin{};
    std::uint8_t channel{};
    Be16 deviceId;
    Be32 frameNumber;
};

struct KeyboardEventPayload {
    EventIdentity identity;
    Be16 usbHidUsage;
    std::uint8_t pressed{};
    std::uint8_t modifiers{};
};

// UTF-32 text produced by the host keyboard/IME. Physical key state remains a
// separate KeyboardEventPayload so gameplay bindings never depend on layout.
struct TextEventPayload {
    EventIdentity identity;
    Be32 codepoint;
    std::uint8_t repeat{};
    std::array<std::byte, 3> reserved{};
};

struct TextInputRequestHeader {
    Be32 requestId;
    Be32 maximumLength;
    BeI32 caretX;
    BeI32 caretY;
    BeI32 lineHeight;
    Be32 textBytes;
    std::uint8_t flags{};
    std::array<std::byte, 3> reserved{};
};

struct TextCompositionEventHeader {
    EventIdentity identity;
    Be32 requestId;
    Be32 revision;
    Be32 committedBytes;
    Be32 preeditBytes;
    Be32 preeditStart;
    Be32 preeditCursor;
    Be32 selectionStart;
    Be32 selectionEnd;
    std::uint8_t flags{};
    std::array<std::byte, 3> reserved{};
};

// Emitted only after the native IME has declined to consume Enter or Escape.
// textBytes UTF-8 bytes containing the final committed value follow the header.
struct TextActionEventHeader {
    EventIdentity identity;
    Be32 requestId;
    Be32 revision;
    Be32 textBytes;
    std::uint8_t action{};
    std::array<std::byte, 3> reserved{};
};

// ABI 3 input is a pull snapshot plus an acknowledged ordered record stream.
// A response may be followed immediately by another request when More is set.
struct InputReadRequestV3 {
    Be64 generation;
    Be64 acknowledgedSequence;
    Be32 maximumBytes;
    Be32 flags;
};

struct InputControlV3 {
    Be16 usagePage;
    Be16 usage;
};

struct InputSurfaceStateV3 {
    BeI32 x;
    BeI32 y;
    Be32 contentWidth;
    Be32 contentHeight;
    BeI64 motionX;
    BeI64 motionY;
    BeI64 wheelXQ16;
    BeI64 wheelYQ16;
    Be32 buttons;
    std::uint8_t surface{};
    std::uint8_t insideContent{};
    std::uint8_t focused{};
    std::uint8_t rawRelative{};
};

struct InputSnapshotV3Header {
    Be64 generation;
    Be64 firstSequence;
    Be64 nextSequence;
    Be64 captureTimeNs;
    Be64 oldestCaptureAgeNs;
    Be32 flags;
    Be32 pressedControlCount;
    Be32 recordCount;
    Be32 recordBytes;
    std::array<InputSurfaceStateV3, 2> surfaces{};
};

// payloadBytes bytes immediately follow every record header, allowing older
// readers to skip record types added to V3. TextChunk records use
// value/auxiliary as the low/high halves of a transfer ID and carry an
// InputTextChunkV3 prefix before the UTF-8 bytes. Ownership and PointerMotion
// records respectively carry InputOwnershipV3 and InputPointerMotionV3.
struct InputRecordV3 {
    Be64 sequence;
    Be64 timestampNs;
    std::uint8_t type{};
    std::uint8_t flags{};
    Be16 usagePage;
    Be16 usage;
    // Stable host device identity. Zero means that the backend cannot
    // distinguish physical devices. Reusing this formerly-reserved field
    // keeps ReadBatchV3 ABI-compatible.
    Be16 deviceId;
    BeI32 value;
    BeI32 auxiliary;
    Be32 payloadBytes;
};

// Payload of InputRecordType::Ownership. The record's sequence establishes
// the exact cutover point for following physical events.
struct InputOwnershipV3 {
    Be32 epoch;
    std::uint8_t keyboardOwner{};
    std::uint8_t pointerOwner{};
    std::uint8_t textOwner{};
    std::uint8_t flags{};
};

// Payload of InputRecordType::PointerMotion. Consecutive samples may be
// coalesced only while surface, device and ownership epoch are unchanged.
struct InputPointerMotionV3 {
    BeI32 x;
    BeI32 y;
    BeI32 deltaX;
    BeI32 deltaY;
    Be32 contentWidth;
    Be32 contentHeight;
    std::uint8_t surface{};
    std::uint8_t insideContent{};
    std::uint8_t focused{};
    std::uint8_t rawRelative{};
};

struct InputTextChunkV3 {
    Be64 transferId;
    Be64 totalBytes;
    Be64 offset;
    Be32 requestId;
    Be32 revision;
    Be32 preeditStart;
    Be32 preeditCursor;
    Be32 selectionStart;
    Be32 selectionEnd;
};

struct TextInputRequestHeaderV3 {
    Be32 requestId;
    Be32 maximumLength;
    BeI32 caretX;
    BeI32 caretY;
    BeI32 lineHeight;
    Be64 initialTextBytes;
    std::uint8_t flags{};
    std::array<std::byte, 7> reserved{};
};

struct MouseEventPayload {
    EventIdentity identity;
    BeI32 deltaX;
    BeI32 deltaY;
    BeI32 wheelX;
    BeI32 wheelY;
    Be32 buttons;
};

// Versioned host-pointer event. The original MouseEventPayload remains frozen
// for ABI compatibility; new hosts publish InputEvent::MouseV2 instead.
struct MouseEventPayloadV2 {
    EventIdentity identity;
    BeI32 x;
    BeI32 y;
    BeI32 deltaX;
    BeI32 deltaY;
    BeI32 wheelX;
    BeI32 wheelY;
    Be32 buttons;
    Be32 changedButtons;
    BeFloat normalizedX;
    BeFloat normalizedY;
    Be32 contentWidth;
    Be32 contentHeight;
    std::uint8_t surface{};
    std::uint8_t insideContent{};
    std::uint8_t focused{};
    std::uint8_t flags{};
};

struct PointerPolicyPayload {
    std::uint8_t mode{};
    std::uint8_t cursor{};
    std::uint8_t surface{};
    std::uint8_t reserved{};
    Be32 flags;
};

struct ControllerEventPayload {
    EventIdentity identity;
    Be32 buttonsLow;
    Be32 buttonsHigh;
    BeFloat leftX;
    BeFloat leftY;
    BeFloat rightX;
    BeFloat rightY;
    BeFloat leftTrigger;
    BeFloat rightTrigger;
};

struct RawInputStateHeader {
    Be32 frameNumber;
    Be16 keyboardUsageCount;
    Be16 controllerCount;
    BeI32 mouseX;
    BeI32 mouseY;
    BeI32 wheel;
    Be32 mouseButtons;
};

struct PhysicalControllerState {
    Be16 deviceId;
    Be16 reservedValue;
    Be32 buttonsLow;
    Be32 buttonsHigh;
    BeFloat leftX;
    BeFloat leftY;
    BeFloat rightX;
    BeFloat rightY;
    BeFloat leftTrigger;
    BeFloat rightTrigger;
};

struct ObservedVpadState {
    Be32 frameNumber;
    Be32 sampleError;
    Be32 hold;
    Be32 trigger;
    Be32 release;
    BeFloat leftX;
    BeFloat leftY;
    BeFloat rightX;
    BeFloat rightY;
    BeFloat gyroX;
    BeFloat gyroY;
    BeFloat gyroZ;
    BeFloat touchX;
    BeFloat touchY;
    std::uint8_t touched{};
    std::uint8_t flags{};
    std::array<std::byte, 2> reserved{};
};

struct WindowStatePayload {
    Be32 frameNumber;
    Be32 tvWidth;
    Be32 tvHeight;
    Be32 drcWidth;
    Be32 drcHeight;
    BeFloat dpiScale;
    std::uint8_t focused{};
    std::uint8_t fullscreen{};
    std::array<std::byte, 2> reserved{};
};

struct WindowBooleanPayload {
    std::uint8_t enabled{};
    std::array<std::byte, 3> reserved{};
};

struct DiagnosticsPayload {
    Be32 hostHeartbeat;
    Be32 sessionState;
    Be32 queuedResponses;
    Be32 reservedResponses;
    Be32 pendingRequests;
    Be32 activeSubscriptions;
    Be64 droppedEvents;
    Be64 protocolErrors;
    Be64 requests;
    Be64 responses;
    Be64 bytesCopied;
    BeI32 lastError;
    Be32 graphicsApi;
};

struct CaptureOpenResponse {
    Be32 handle;
    Be32 width;
    Be32 height;
    Be32 totalBytes;
    Be32 format;
    Be32 chunkSize;
};

struct HttpStartRequest {
    Be32 timeoutMs;
    Be32 maximumBodyBytes;
    Be32 urlBytes;
    Be32 reserved{};
};

struct HttpStartResponse {
    Be32 handle;
    Be32 reserved{};
};

struct HttpPollRequest {
    Be32 handle;
    Be32 offset;
    Be32 length;
    Be32 reserved{};
};

// `status` is the HTTP status once state is Complete, and 0 otherwise.
// `error` carries the wire Status the transfer failed with.
struct HttpPollResponse {
    Be32 handle;
    Be32 bodyBytes;
    Be32 chunkBytes;
    BeI32 error;
    Be16 status;
    std::uint8_t state{};
    std::byte reserved{};
};

// Open is followed by urlBytes UTF-8 bytes and paletteEntries packed RGBA8 entries.
struct MediaOpenRequest {
    Be16 width;
    Be16 height;
    Be16 framesPerSecond;
    Be16 paletteEntries;
    Be32 urlBytes;
    Be32 flags;
    Be32 reserved0{};
    Be32 reserved1{};
};

struct MediaOpenResponse { Be32 handle; Be32 playlistEntries; Be64 durationUs; };
struct MediaControlRequest { Be32 handle; Be64 positionUs; std::uint8_t control{}; std::array<std::byte, 3> reserved{}; };
struct MediaStatusRequest { Be32 handle; Be32 reserved{}; };
struct MediaStatusResponse {
    Be32 handle;
    Be32 playlistIndex;
    Be32 playlistEntries;
    Be32 droppedFrames;
    Be64 positionUs;
    Be64 durationUs;
    Be32 effectiveMilliFps;
    BeI32 error;
    std::uint8_t state{};
    std::array<std::byte, 3> reserved{};
};
struct MediaReadFrameRequest { Be32 handle; Be32 frameId; Be32 offset; Be32 length; };
struct MediaReadFrameResponse {
    Be32 handle;
    Be32 frameId;
    Be32 totalBytes;
    Be32 chunkBytes;
    Be64 presentationTimeUs;
    BeI32 error;
    std::uint8_t state{};
    std::array<std::byte, 3> reserved{};
};

struct MicrophoneProbeResponse {
    Be32 sampleRate;
    Be16 channels;
    Be16 maximumReadSamples;
    std::uint8_t format{};
    std::array<std::byte, 3> reserved{};
};

struct MicrophoneOpenRequest {
    Be32 sampleRate;
    Be16 channels;
    Be16 targetLatencySamples;
    std::uint8_t format{};
    std::array<std::byte, 3> reserved{};
};

struct MicrophoneOpenResponse {
    Be32 handle;
    Be32 sampleRate;
    Be16 channels;
    Be16 maximumReadSamples;
    std::uint8_t format{};
    std::array<std::byte, 3> reserved{};
};

struct MicrophoneReadRequest {
    Be32 handle;
    Be16 maximumSamples;
    Be16 reserved{};
};

// sampleCount BeI16 samples immediately follow this fixed header.
struct MicrophoneReadResponse {
    Be32 handle;
    Be32 sampleCount;
    Be32 droppedSamples;
    Be64 captureTimeNs;
    std::uint8_t flags{};
    std::array<std::byte, 3> reserved{};
};

struct FileStatPayload {
    Be64 size;
    Be64 modifiedTimeNs;
    Be32 mode;
    std::uint8_t type{};
    std::array<std::byte, 3> reserved{};
};

static_assert(sizeof(BeFloat) == 4);
static_assert(sizeof(EventIdentity) == 24);
static_assert(sizeof(KeyboardEventPayload) == 28);
static_assert(sizeof(TextEventPayload) == 32);
static_assert(sizeof(TextInputRequestHeader) == 28);
static_assert(sizeof(TextCompositionEventHeader) == 60);
static_assert(sizeof(TextActionEventHeader) == 40);
static_assert(sizeof(InputReadRequestV3) == 24);
static_assert(sizeof(InputControlV3) == 4);
static_assert(sizeof(InputSurfaceStateV3) == 56);
static_assert(sizeof(InputSnapshotV3Header) == 168);
static_assert(sizeof(InputRecordV3) == 36);
static_assert(sizeof(InputOwnershipV3) == 8);
static_assert(sizeof(InputPointerMotionV3) == 28);
static_assert(sizeof(InputTextChunkV3) == 48);
static_assert(sizeof(TextInputRequestHeaderV3) == 36);
static_assert(sizeof(MouseEventPayload) == 44);
static_assert(sizeof(MouseEventPayloadV2) == 76);
static_assert(sizeof(PointerPolicyPayload) == 8);
static_assert(sizeof(ControllerEventPayload) == 56);
static_assert(sizeof(RawInputStateHeader) == 24);
static_assert(sizeof(PhysicalControllerState) == 36);
static_assert(sizeof(ObservedVpadState) == 60);
static_assert(sizeof(WindowStatePayload) == 28);
static_assert(sizeof(WindowBooleanPayload) == 4);
static_assert(sizeof(DiagnosticsPayload) == 72);
static_assert(sizeof(CaptureOpenResponse) == 24);
static_assert(sizeof(HttpStartRequest) == 16);
static_assert(sizeof(HttpStartResponse) == 8);
static_assert(sizeof(HttpPollRequest) == 16);
static_assert(sizeof(HttpPollResponse) == 20);
static_assert(sizeof(MediaOpenRequest) == 24);
static_assert(sizeof(MediaOpenResponse) == 16);
static_assert(sizeof(MediaControlRequest) == 16);
static_assert(sizeof(MediaStatusRequest) == 8);
static_assert(sizeof(MediaStatusResponse) == 44);
static_assert(sizeof(MediaReadFrameRequest) == 16);
static_assert(sizeof(MediaReadFrameResponse) == 32);
static_assert(sizeof(MicrophoneProbeResponse) == 12);
static_assert(sizeof(MicrophoneOpenRequest) == 12);
static_assert(sizeof(MicrophoneOpenResponse) == 16);
static_assert(sizeof(MicrophoneReadRequest) == 8);
static_assert(sizeof(MicrophoneReadResponse) == 24);
static_assert(sizeof(UiCreateRequestHeader) == 20);
static_assert(sizeof(UiCreateResponse) == 4);
static_assert(sizeof(UiMessageHeader) == 20);
static_assert(sizeof(UiReplyHeader) == 16);
static_assert(sizeof(UiHandleRequest) == 4);
static_assert(sizeof(UiVisibleRequest) == 8);
static_assert(sizeof(UiBoundsRequest) == 20);
static_assert(sizeof(UiTitleRequestHeader) == 8);
static_assert(sizeof(UiInteractiveRequest) == 8);
static_assert(sizeof(UiClosedEvent) == 8);
static_assert(sizeof(UiBoundsEvent) == 20);
static_assert(sizeof(UiFocusEvent) == 8);
static_assert(sizeof(FileStatPayload) == 24);
static_assert(IsWireType<BeFloat>);
static_assert(IsWireType<EventIdentity>);
static_assert(IsWireType<KeyboardEventPayload>);
static_assert(IsWireType<TextEventPayload>);
static_assert(IsWireType<TextInputRequestHeader>);
static_assert(IsWireType<TextCompositionEventHeader>);
static_assert(IsWireType<TextActionEventHeader>);
static_assert(IsWireType<InputReadRequestV3>);
static_assert(IsWireType<InputControlV3>);
static_assert(IsWireType<InputSurfaceStateV3>);
static_assert(IsWireType<InputSnapshotV3Header>);
static_assert(IsWireType<InputRecordV3>);
static_assert(IsWireType<InputOwnershipV3>);
static_assert(IsWireType<InputPointerMotionV3>);
static_assert(IsWireType<InputTextChunkV3>);
static_assert(IsWireType<TextInputRequestHeaderV3>);
static_assert(IsWireType<MouseEventPayload>);
static_assert(IsWireType<MouseEventPayloadV2>);
static_assert(IsWireType<PointerPolicyPayload>);
static_assert(IsWireType<ControllerEventPayload>);
static_assert(IsWireType<RawInputStateHeader>);
static_assert(IsWireType<PhysicalControllerState>);
static_assert(IsWireType<ObservedVpadState>);
static_assert(IsWireType<WindowStatePayload>);
static_assert(IsWireType<WindowBooleanPayload>);
static_assert(IsWireType<DiagnosticsPayload>);
static_assert(IsWireType<CaptureOpenResponse>);
static_assert(IsWireType<HttpStartRequest>);
static_assert(IsWireType<HttpStartResponse>);
static_assert(IsWireType<HttpPollRequest>);
static_assert(IsWireType<HttpPollResponse>);
static_assert(IsWireType<UiCreateRequestHeader>);
static_assert(IsWireType<UiCreateResponse>);
static_assert(IsWireType<UiMessageHeader>);
static_assert(IsWireType<UiReplyHeader>);
static_assert(IsWireType<UiHandleRequest>);
static_assert(IsWireType<UiVisibleRequest>);
static_assert(IsWireType<UiBoundsRequest>);
static_assert(IsWireType<UiTitleRequestHeader>);
static_assert(IsWireType<UiInteractiveRequest>);
static_assert(IsWireType<UiClosedEvent>);
static_assert(IsWireType<UiBoundsEvent>);
static_assert(IsWireType<UiFocusEvent>);
static_assert(IsWireType<FileStatPayload>);

class Encoder {
public:
    void U8(std::uint8_t value) { bytes_.push_back(static_cast<std::byte>(value)); }
    void U16(std::uint16_t value) {
        const Be16 encoded{value};
        Append(encoded);
    }
    void U32(std::uint32_t value) {
        const Be32 encoded{value};
        Append(encoded);
    }
    void U64(std::uint64_t value) {
        const Be64 encoded{value};
        Append(encoded);
    }
    void Bytes(std::span<const std::byte> value) {
        bytes_.insert(bytes_.end(), value.begin(), value.end());
    }
    bool String(std::string_view value) {
        if (value.size() > std::numeric_limits<std::uint32_t>::max())
            return false;
        U32(static_cast<std::uint32_t>(value.size()));
        Bytes({reinterpret_cast<const std::byte*>(value.data()), value.size()});
        return true;
    }
    template <typename T> void Struct(const T& value) { Append(value); }
    [[nodiscard]] const std::vector<std::byte>& data() const noexcept { return bytes_; }
    [[nodiscard]] std::vector<std::byte> Take() noexcept { return std::move(bytes_); }

private:
    template <typename T> void Append(const T& value) {
        const auto* begin = reinterpret_cast<const std::byte*>(&value);
        bytes_.insert(bytes_.end(), begin, begin + sizeof(T));
    }
    std::vector<std::byte> bytes_;
};

class Decoder {
public:
    explicit Decoder(std::span<const std::byte> bytes) : bytes_(bytes) {}

    bool U8(std::uint8_t& value) {
        if (remaining() < 1)
            return false;
        value = std::to_integer<std::uint8_t>(bytes_[cursor_++]);
        return true;
    }
    bool U16(std::uint16_t& value) {
        Be16 encoded{};
        if (!Read(encoded))
            return false;
        value = encoded.get();
        return true;
    }
    bool U32(std::uint32_t& value) {
        Be32 encoded{};
        if (!Read(encoded))
            return false;
        value = encoded.get();
        return true;
    }
    bool U64(std::uint64_t& value) {
        Be64 encoded{};
        if (!Read(encoded))
            return false;
        value = encoded.get();
        return true;
    }
    bool String(std::string& value) {
        std::uint32_t size{};
        if (!U32(size) || size > remaining())
            return false;
        value.assign(reinterpret_cast<const char*>(bytes_.data() + cursor_), size);
        cursor_ += size;
        return true;
    }
    template <typename T> bool Struct(T& value) { return Read(value); }
    bool Bytes(std::size_t size, std::span<const std::byte>& value) {
        if (size > remaining())
            return false;
        value = bytes_.subspan(cursor_, size);
        cursor_ += size;
        return true;
    }
    [[nodiscard]] std::size_t remaining() const noexcept { return bytes_.size() - cursor_; }

private:
    template <typename T> bool Read(T& value) {
        if (remaining() < sizeof(T))
            return false;
        std::memcpy(&value, bytes_.data() + cursor_, sizeof(T));
        cursor_ += sizeof(T);
        return true;
    }
    std::span<const std::byte> bytes_;
    std::size_t cursor_{};
};

} // namespace cemuextend::wire
