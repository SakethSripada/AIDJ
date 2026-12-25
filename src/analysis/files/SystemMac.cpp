#ifdef __APPLE__
#include "Decoders.h"
#include <AudioToolbox/AudioToolbox.h>
#include <memory>

namespace spritz::analysis
{
namespace
{
OSStatus readBytes (void* file, SInt64 position, UInt32 bytes, void* target, UInt32* count)
{
    auto& input = *static_cast<InputFile*> (file);
    *count = input.seek (position) ? (UInt32) input.read (target, bytes) : 0;
    return *count == 0 && bytes > 0 ? kAudioFileEndOfFileError : noErr;
}

SInt64 sizeOf (void* file)      { return static_cast<InputFile*> (file)->size(); }

/** The layout in which more than two channels are asked for, which is the order of ChannelOrder::wave. */
AudioChannelLayoutTag layoutFor (UInt32 channels)
{
    switch (channels)
    {
        case 3:     return kAudioChannelLayoutTag_MPEG_3_0_A;
        case 4:     return kAudioChannelLayoutTag_Quadraphonic;
        case 5:     return kAudioChannelLayoutTag_MPEG_5_0_A;
        case 6:     return kAudioChannelLayoutTag_MPEG_5_1_A;
        case 8:     return kAudioChannelLayoutTag_MPEG_7_1_C;
        default:    return kAudioChannelLayoutTag_Unknown;
    }
}

struct Closer
{
    void operator() (AudioFileID file) const        { AudioFileClose (file); }
    void operator() (ExtAudioFileRef file) const    { ExtAudioFileDispose (file); }
};
}

bool systemCanDecode()      { return true; }

bool decodeWithSystem (InputFile& file, const std::string&, Sink& sink)
{
    AudioFileID opened = nullptr;
    if (AudioFileOpenWithCallbacks (&file, readBytes, nullptr, sizeOf, nullptr, 0, &opened) != noErr) return false;
    const std::unique_ptr<std::remove_pointer_t<AudioFileID>, Closer> audioFile (opened);

    ExtAudioFileRef wrapped = nullptr;
    if (ExtAudioFileWrapAudioFileID (opened, false, &wrapped) != noErr) return false;
    const std::unique_ptr<std::remove_pointer_t<ExtAudioFileRef>, Closer> converter (wrapped);

    AudioStreamBasicDescription source {};
    UInt32 size = sizeof source;
    if (ExtAudioFileGetProperty (wrapped, kExtAudioFileProperty_FileDataFormat, &size, &source) != noErr) return false;

    const UInt32 channels = source.mChannelsPerFrame;
    if (channels == 0 || channels > 64) return false;

    AudioStreamBasicDescription wanted {};
    wanted.mSampleRate = source.mSampleRate;
    wanted.mFormatID = kAudioFormatLinearPCM;
    wanted.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
    wanted.mChannelsPerFrame = channels;
    wanted.mBitsPerChannel = 32;
    wanted.mFramesPerPacket = 1;
    wanted.mBytesPerFrame = wanted.mBytesPerPacket = channels * (UInt32) sizeof (float);
    if (ExtAudioFileSetProperty (wrapped, kExtAudioFileProperty_ClientDataFormat, sizeof wanted, &wanted) != noErr) return false;

    if (const auto tag = layoutFor (channels); tag != kAudioChannelLayoutTag_Unknown)
    {
        AudioChannelLayout layout {};
        layout.mChannelLayoutTag = tag;
        ExtAudioFileSetProperty (wrapped, kExtAudioFileProperty_ClientChannelLayout, sizeof layout, &layout);
    }

    SInt64 frames = 0;
    size = sizeof frames;
    ExtAudioFileGetProperty (wrapped, kExtAudioFileProperty_FileLengthFrames, &size, &frames);
    if (! sink.start (wanted.mSampleRate, (int) channels, ChannelOrder::wave, frames)) return false;

    constexpr UInt32 framesAtOnce = 8192;
    std::vector<float> samples ((std::size_t) framesAtOnce * channels);

    for (;;)
    {
        AudioBufferList buffers {};
        buffers.mNumberBuffers = 1;
        buffers.mBuffers[0] = { channels, (UInt32) (samples.size() * sizeof (float)), samples.data() };
        UInt32 count = framesAtOnce;
        if (ExtAudioFileRead (wrapped, &count, &buffers) != noErr || count == 0) break;
        if (! sink.add (samples.data(), count)) break;
    }

    return true;
}
}
#endif
