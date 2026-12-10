#include "platform/reference_track.h"

#include "core/channel_mapper.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <memory>
#include <type_traits>

namespace vizrack {
namespace {

using Microsoft::WRL::ComPtr;
constexpr DWORD kAudioStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
constexpr size_t kBatchFrames = 4096;

// Load the optional Windows media components only when importing a track.
using Module = std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>;

template<class Function>
Function loadFunction(const Module& module, const char* name) {
    return std::bit_cast<Function>(GetProcAddress(module.get(), name));
}

struct AudioFormat {
    UINT32 sampleRate{};
    UINT32 frameBytes{};
    UINT32 sampleBytes{};
    ChannelSelection channels;
    bool floatingPoint{};
};

bool readFormat(IMFSourceReader& reader, AudioFormat& format) {
    ComPtr<IMFMediaType> type;
    GUID subtype{};
    UINT32 bits{}, channels{}, mask{};
    if (FAILED(reader.GetCurrentMediaType(kAudioStream, type.GetAddressOf())) ||
        FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) ||
        FAILED(type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &format.sampleRate)) ||
        FAILED(type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels)) ||
        FAILED(type->GetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, &format.frameBytes)) ||
        FAILED(type->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits))) return false;

    format.floatingPoint = subtype == MFAudioFormat_Float;
    if (format.floatingPoint ? bits != 32
        : subtype != MFAudioFormat_PCM || (bits != 8 && bits != 16 && bits != 24 && bits != 32)) {
        return false;
    }
    format.sampleBytes = bits / 8;
    type->GetUINT32(MF_MT_AUDIO_CHANNEL_MASK, &mask);
    format.channels = channels == 1 ? ChannelSelection{0, 0, 1, false, true}
                                    : selectFrontLeftRight(channels, mask);
    return format.channels.valid && format.sampleRate >= 8000 && format.sampleRate <= 768000 &&
           format.frameBytes % format.sampleBytes == 0 &&
           format.frameBytes / format.sampleBytes == channels;
}

float readSample(const BYTE* bytes, const AudioFormat& format) {
    if (format.floatingPoint) {
        float sample;
        std::memcpy(&sample, bytes, sizeof(sample));
        return sample;
    }
    if (format.sampleBytes == 1) return (static_cast<int>(bytes[0]) - 128) / 128.0f;

    // PCM is little-endian. Shift its sign bit to the top of a 32-bit word.
    uint32_t sample = 0;
    std::memcpy(&sample, bytes, format.sampleBytes);
    sample <<= 32 - 8 * format.sampleBytes;
    return static_cast<float>(std::bit_cast<int32_t>(sample)) / 2147483648.0f;
}

bool ingestSample(IMFSample& sample, const AudioFormat& format,
                  builtin::CumulativeSpectrumEngine& engine, std::stop_token stop) {
    ComPtr<IMFMediaBuffer> buffer;
    BYTE* data = nullptr;
    DWORD length = 0;
    if (FAILED(sample.ConvertToContiguousBuffer(buffer.GetAddressOf())) ||
        FAILED(buffer->Lock(&data, nullptr, &length))) return false;
    const auto unlock = [](IMFMediaBuffer* value) { value->Unlock(); };
    const std::unique_ptr<IMFMediaBuffer, decltype(unlock)> lock(buffer.Get(), unlock);
    if (length % format.frameBytes != 0) return false;

    std::array<float, kBatchFrames> left, right;
    const size_t frames = length / format.frameBytes;
    const size_t leftOffset = format.channels.leftIndex * format.sampleBytes;
    const size_t rightOffset = format.channels.rightIndex * format.sampleBytes;
    for (size_t offset = 0; offset < frames && !stop.stop_requested(); offset += kBatchFrames) {
        const size_t batch = std::min(kBatchFrames, frames - offset);
        const BYTE* frame = data + offset * format.frameBytes;
        for (size_t i = 0; i < batch; ++i, frame += format.frameBytes) {
            left[i] = readSample(frame + leftOffset, format);
            right[i] = readSample(frame + rightOffset, format);
        }
        engine.ingest(std::span(left).first(batch), std::span(right).first(batch), format.sampleRate);
    }
    return true;
}

ReferenceTrackResult readSpectrum(IMFSourceReader& reader, std::stop_token stop) {
    AudioFormat format;
    if (!readFormat(reader, format)) return {};
    builtin::CumulativeSpectrumEngine engine;
    while (!stop.stop_requested()) {
        ComPtr<IMFSample> sample;
        DWORD flags = 0;
        if (FAILED(reader.ReadSample(kAudioStream, 0, nullptr, &flags, nullptr, sample.GetAddressOf())) ||
            (flags & MF_SOURCE_READERF_ERROR)) return {};
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
            if (!readFormat(reader, format)) return {};
            engine.endInputSegment();
        }
        if (flags & MF_SOURCE_READERF_STREAMTICK) engine.endInputSegment();
        if (sample && !ingestSample(*sample.Get(), format, engine, stop)) return {};
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    if (stop.stop_requested()) return {ReferenceTrackStatus::cancelled};
    const auto powers = engine.meanBandPowers();
    if (!std::ranges::all_of(powers, [](double power) { return std::isfinite(power); })) return {};
    if (std::ranges::none_of(powers, [](double power) { return power > 0.0; })) {
        return {ReferenceTrackStatus::noSpectrum};
    }
    return {ReferenceTrackStatus::loaded, powers};
}

} // namespace

ReferenceTrackResult analyzeReferenceTrack(const std::filesystem::path& path, std::stop_token stop) {
    if (stop.stop_requested()) return {ReferenceTrackStatus::cancelled};
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) return {};

    const Module platform(LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), FreeLibrary);
    const Module readWrite(LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), FreeLibrary);
    if (!platform || !readWrite) return {ReferenceTrackStatus::unavailable};
    const auto startup = loadFunction<decltype(&MFStartup)>(platform, "MFStartup");
    const auto shutdown = loadFunction<decltype(&MFShutdown)>(platform, "MFShutdown");
    const auto createType = loadFunction<decltype(&MFCreateMediaType)>(platform, "MFCreateMediaType");
    const auto createReader = loadFunction<decltype(&MFCreateSourceReaderFromURL)>(
        readWrite, "MFCreateSourceReaderFromURL");
    if (!startup || !shutdown || !createType || !createReader ||
        FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return {ReferenceTrackStatus::unavailable};
    struct ComGuard {
        ~ComGuard() { CoUninitialize(); }
    } comGuard;
    if (FAILED(startup(MF_VERSION, MFSTARTUP_FULL))) return {ReferenceTrackStatus::unavailable};
    struct MediaGuard {
        decltype(&MFShutdown) shutdown;
        ~MediaGuard() { shutdown(); }
    } mediaGuard{shutdown};

    ComPtr<IMFSourceReader> reader;
    ComPtr<IMFMediaType> type;
    if (FAILED(createReader(path.c_str(), nullptr, reader.GetAddressOf())) ||
        FAILED(reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE)) ||
        FAILED(reader->SetStreamSelection(kAudioStream, TRUE)) || FAILED(createType(type.GetAddressOf())) ||
        FAILED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
        FAILED(type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float))) return {};
    if (FAILED(reader->SetCurrentMediaType(kAudioStream, nullptr, type.Get())) &&
        (FAILED(type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)) ||
         FAILED(reader->SetCurrentMediaType(kAudioStream, nullptr, type.Get())))) return {};

    return readSpectrum(*reader.Get(), stop);
}

} // namespace vizrack
