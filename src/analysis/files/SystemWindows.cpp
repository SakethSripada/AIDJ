#ifdef _WIN32
#include "Decoders.h"
#include "Mp4Trim.h"
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <algorithm>
#include <cmath>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl/client.h>

namespace spritz::analysis
{
namespace
{
using Microsoft::WRL::ComPtr;

/** Media Foundation for as long as one file takes. The calls are counted, so threads don't disturb each other. */
class MediaFoundation
{
public:
    MediaFoundation() : com (CoInitializeEx (nullptr, COINIT_MULTITHREADED)), started (MFStartup (MF_VERSION, MFSTARTUP_LITE)) {}

    ~MediaFoundation()
    {
        if (SUCCEEDED (started))    MFShutdown();
        if (SUCCEEDED (com))        CoUninitialize();
    }

    MediaFoundation (const MediaFoundation&) = delete;
    MediaFoundation& operator= (const MediaFoundation&) = delete;

    bool isRunning() const          { return SUCCEEDED (started); }

private:
    HRESULT com, started;
};

constexpr auto sound = (DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM;

ComPtr<IMFSourceReader> readerFor (const std::string& path, const wchar_t* kind)
{
    ComPtr<IMFByteStream> stream;
    ComPtr<IMFAttributes> facts;
    ComPtr<IMFSourceReader> reader;
    if (FAILED (MFCreateFile (MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE, toPath (path).c_str(), &stream))) return {};

    // Otherwise it would go by the ending of the name.
    if (SUCCEEDED (stream.As (&facts))) facts->SetString (MF_BYTESTREAM_CONTENT_TYPE, kind);
    if (FAILED (MFCreateSourceReaderFromByteStream (stream.Get(), nullptr, &reader))) return {};
    return reader;
}

/** As floating point, at the rate and with the channels that the file has. */
ComPtr<IMFMediaType> askForFloats (IMFSourceReader& reader)
{
    ComPtr<IMFMediaType> wanted, given;
    reader.SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (FAILED (reader.SetStreamSelection (sound, TRUE)) || FAILED (MFCreateMediaType (&wanted))) return {};
    wanted->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    wanted->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_Float);
    if (FAILED (reader.SetCurrentMediaType (sound, nullptr, wanted.Get())) || FAILED (reader.GetCurrentMediaType (sound, &given))) return {};
    return given;
}

double secondsOf (IMFSourceReader& reader)
{
    PROPVARIANT value;
    PropVariantInit (&value);
    LONGLONG ticks = 0;
    if (SUCCEEDED (reader.GetPresentationAttribute ((DWORD) MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &value))) PropVariantToInt64 (value, &ticks);
    PropVariantClear (&value);
    return (double) ticks * 1.0e-7;
}
}

bool systemCanDecode()      { return true; }

bool decodeWithSystem (InputFile& file, const std::string& path, Sink& sink)
{
    unsigned char head[2] {};
    file.read (head, sizeof head);

    const MediaFoundation foundation;
    if (! foundation.isRunning()) return false;

    const auto reader = readerFor (path, head[0] == 0xff || head[0] == 'I' ? L"audio/aac" : L"audio/mp4");
    if (reader == nullptr) return false;
    const auto type = askForFloats (*reader.Get());
    if (type == nullptr) return false;

    const auto channels = (int) MFGetAttributeUINT32 (type.Get(), MF_MT_AUDIO_NUM_CHANNELS, 0);
    const double rate = MFGetAttributeUINT32 (type.Get(), MF_MT_AUDIO_SAMPLES_PER_SECOND, 0);
    const auto trim = Mp4Trim::of (file);
    auto delay = (std::size_t) std::llround (trim.delay * rate);
    if (! sink.start (rate, channels, ChannelOrder::wave, (std::int64_t) (secondsOf (*reader.Get()) * rate))) return false;

    for (;;)
    {
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        if (FAILED (reader->ReadSample (sound, 0, nullptr, &flags, nullptr, &sample)) || (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) != 0) break;

        ComPtr<IMFMediaBuffer> buffer;
        BYTE* data = nullptr;
        DWORD bytes = 0;
        if (sample == nullptr || FAILED (sample->ConvertToContiguousBuffer (&buffer)) || FAILED (buffer->Lock (&data, nullptr, &bytes))) continue;
        const auto frames = bytes / sizeof (float) / (std::size_t) channels, skipped = std::min (delay, frames);
        delay -= skipped;
        const bool goesOn = sink.add (reinterpret_cast<const float*> (data) + skipped * (std::size_t) channels, frames - skipped);
        buffer->Unlock();
        if (! goesOn) break;
    }

    if (trim.frames > 0) sink.cutTo ((std::size_t) trim.frames);
    return true;
}
}
#endif
