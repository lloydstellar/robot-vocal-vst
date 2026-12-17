#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl/client.h>

#include "VideoWriter.h"

#include <algorithm>
#include <cstddef>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace
{
    /** Media Foundation counts time in units of 100 ns. */
    constexpr LONGLONG unitsPerSecond = 10'000'000;

    juce::String describe (HRESULT hr, const char* what)
    {
        return juce::String (what) + " failed (0x" + juce::String::toHexString (static_cast<int> (hr)) + ")";
    }

    /** Starts COM and Media Foundation for as long as it lives. */
    struct MediaFoundation
    {
        MediaFoundation()
        {
            /* the JUCE message thread may have started COM already: then this only counts up */
            com = SUCCEEDED (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED));
            started = SUCCEEDED (MFStartup (MF_VERSION));
        }

        ~MediaFoundation()
        {
            if (started)
                MFShutdown();
            if (com)
                CoUninitialize();
        }

        bool com = false, started = false;
    };
}

struct VideoWriter::Impl
{
    MediaFoundation mf;
    ComPtr<IMFSinkWriter> writer;
    DWORD video = 0, audio = 0;
    int width = 0, height = 0, fps = 30, rate = 48'000;
    LONGLONG framesWritten = 0, samplesWritten = 0;
    juce::String error;
    std::vector<std::int16_t> pcm;

    bool check (HRESULT hr, const char* what)
    {
        if (SUCCEEDED (hr))
            return true;
        if (error.isEmpty())
            error = describe (hr, what);
        return false;
    }

    bool open (const juce::File& file)
    {
        ComPtr<IMFAttributes> attributes;
        if (! check (MFCreateAttributes (&attributes, 1), "MFCreateAttributes"))
            return false;
        attributes->SetUINT32 (MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
        if (! check (MFCreateSinkWriterFromURL (file.getFullPathName().toWideCharPointer(), nullptr, attributes.Get(), &writer), "MFCreateSinkWriterFromURL"))
            return false;

        /* H.264, High profile, progressive, square pixels */
        ComPtr<IMFMediaType> videoOut, videoIn;
        MFCreateMediaType (&videoOut);
        videoOut->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
        videoOut->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_H264);
        videoOut->SetUINT32 (MF_MT_AVG_BITRATE, 12'000'000);
        videoOut->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        videoOut->SetUINT32 (MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        MFSetAttributeSize (videoOut.Get(), MF_MT_FRAME_SIZE, static_cast<UINT32> (width), static_cast<UINT32> (height));
        MFSetAttributeRatio (videoOut.Get(), MF_MT_FRAME_RATE, static_cast<UINT32> (fps), 1);
        MFSetAttributeRatio (videoOut.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        if (! check (writer->AddStream (videoOut.Get(), &video), "AddStream (video)"))
            return false;

        /* the frames come as 32-bit BGRA rows from the top: the sink writer converts them for the encoder */
        MFCreateMediaType (&videoIn);
        videoIn->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
        videoIn->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        videoIn->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        videoIn->SetUINT32 (MF_MT_DEFAULT_STRIDE, static_cast<UINT32> (width * 4));
        MFSetAttributeSize (videoIn.Get(), MF_MT_FRAME_SIZE, static_cast<UINT32> (width), static_cast<UINT32> (height));
        MFSetAttributeRatio (videoIn.Get(), MF_MT_FRAME_RATE, static_cast<UINT32> (fps), 1);
        MFSetAttributeRatio (videoIn.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

        /* quality-based rate control keeps the small lettering of the panel sharp; constant bit rate when the encoder refuses it */
        ComPtr<IMFAttributes> encoding;
        MFCreateAttributes (&encoding, 2);
        encoding->SetUINT32 (CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_Quality);
        encoding->SetUINT32 (CODECAPI_AVEncCommonQuality, 85);
        if (FAILED (writer->SetInputMediaType (video, videoIn.Get(), encoding.Get())))
            if (! check (writer->SetInputMediaType (video, videoIn.Get(), nullptr), "SetInputMediaType (video)"))
                return false;

        /* AAC at 192 kbit/s from 16-bit PCM */
        ComPtr<IMFMediaType> audioOut, audioIn;
        MFCreateMediaType (&audioOut);
        audioOut->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        audioOut->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC);
        audioOut->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        audioOut->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32> (rate));
        audioOut->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
        audioOut->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24'000);
        if (! check (writer->AddStream (audioOut.Get(), &audio), "AddStream (audio)"))
            return false;

        MFCreateMediaType (&audioIn);
        audioIn->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        audioIn->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
        audioIn->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        audioIn->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32> (rate));
        audioIn->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
        audioIn->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
        audioIn->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, static_cast<UINT32> (rate * 4));
        if (! check (writer->SetInputMediaType (audio, audioIn.Get(), nullptr), "SetInputMediaType (audio)"))
            return false;

        return check (writer->BeginWriting(), "BeginWriting");
    }

    void write (DWORD stream, const void* data, DWORD bytes, LONGLONG time, LONGLONG duration, int rowBytes = 0, int rowStride = 0, int rows = 0)
    {
        if (writer == nullptr || error.isNotEmpty())
            return;
        ComPtr<IMFMediaBuffer> buffer;
        if (! check (MFCreateMemoryBuffer (bytes, &buffer), "MFCreateMemoryBuffer"))
            return;
        BYTE* target = nullptr;
        if (! check (buffer->Lock (&target, nullptr, nullptr), "IMFMediaBuffer::Lock"))
            return;
        if (rows > 0)
            MFCopyImage (target, rowBytes, static_cast<const BYTE*> (data), rowStride, static_cast<DWORD> (rowBytes), static_cast<DWORD> (rows));
        else
            std::memcpy (target, data, bytes);
        buffer->Unlock();
        buffer->SetCurrentLength (bytes);

        ComPtr<IMFSample> sample;
        if (! check (MFCreateSample (&sample), "MFCreateSample"))
            return;
        sample->AddBuffer (buffer.Get());
        sample->SetSampleTime (time);
        sample->SetSampleDuration (duration);
        check (writer->WriteSample (stream, sample.Get()), "WriteSample");
    }
};

VideoWriter::VideoWriter (const juce::File& file, int width, int height, int fps, int sampleRate) : impl (std::make_unique<Impl>())
{
    impl->width = width;
    impl->height = height;
    impl->fps = fps;
    impl->rate = sampleRate;
    if (! impl->mf.started)
        impl->error = "MFStartup failed";
    else if (! impl->open (file))
        impl->writer.Reset();
}

VideoWriter::~VideoWriter()
{
    if (impl->writer != nullptr)
        finish();
}

juce::String VideoWriter::error() const { return impl->error; }

void VideoWriter::addFrame (const juce::Image& frame)
{
    jassert (frame.getWidth() == impl->width && frame.getHeight() == impl->height);
    const juce::Image::BitmapData pixels (frame, juce::Image::BitmapData::readOnly);
    const auto time = impl->framesWritten * unitsPerSecond / impl->fps;
    const auto next = (impl->framesWritten + 1) * unitsPerSecond / impl->fps;
    impl->write (impl->video, pixels.data, static_cast<DWORD> (impl->width * impl->height * 4), time, next - time,
        impl->width * 4, pixels.lineStride, impl->height);
    ++impl->framesWritten;
}

void VideoWriter::addAudio (const float* left, const float* right, int frames)
{
    if (frames <= 0)
        return;
    auto& pcm = impl->pcm;
    pcm.resize (static_cast<std::size_t> (frames) * 2);
    const auto toPcm = [] (float x) { return static_cast<std::int16_t> (std::lround (std::clamp (x, -1.0f, 1.0f) * 32767.0f)); };
    for (int i = 0; i < frames; ++i)
    {
        pcm[static_cast<std::size_t> (2 * i)] = toPcm (left[i]);
        pcm[static_cast<std::size_t> (2 * i + 1)] = toPcm (right[i]);
    }
    const auto time = impl->samplesWritten * unitsPerSecond / impl->rate;
    const auto next = (impl->samplesWritten + frames) * unitsPerSecond / impl->rate;
    impl->write (impl->audio, pcm.data(), static_cast<DWORD> (pcm.size() * sizeof (std::int16_t)), time, next - time);
    impl->samplesWritten += frames;
}

bool VideoWriter::finish()
{
    if (impl->writer == nullptr)
        return false;
    impl->check (impl->writer->Finalize(), "Finalize");
    impl->writer.Reset();
    return impl->error.isEmpty();
}

juce::Image readVideoFrame (const juce::File& file, double seconds)
{
    MediaFoundation mf;
    ComPtr<IMFAttributes> attributes;
    MFCreateAttributes (&attributes, 1);
    attributes->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    ComPtr<IMFSourceReader> reader;
    if (FAILED (MFCreateSourceReaderFromURL (file.getFullPathName().toWideCharPointer(), attributes.Get(), &reader)))
        return {};
    const auto stream = static_cast<DWORD> (MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    ComPtr<IMFMediaType> type;
    MFCreateMediaType (&type);
    type->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    type->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    if (FAILED (reader->SetCurrentMediaType (stream, nullptr, type.Get())))
        return {};
    ComPtr<IMFMediaType> current;
    reader->GetCurrentMediaType (stream, &current);
    UINT32 w = 0, h = 0;
    MFGetAttributeSize (current.Get(), MF_MT_FRAME_SIZE, &w, &h);
    const auto frameHeight = h;
    /* H.264 codes whole macroblocks: the picture itself may be smaller than the frame, and its rows longer */
    MFVideoArea aperture {};
    if (SUCCEEDED (current->GetBlob (MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<UINT8*> (&aperture), sizeof (aperture), nullptr)))
    {
        w = std::min (w, static_cast<UINT32> (aperture.Area.cx));
        h = std::min (h, static_cast<UINT32> (aperture.Area.cy));
    }

    PROPVARIANT position;
    InitPropVariantFromInt64 (static_cast<LONGLONG> (seconds * unitsPerSecond), &position);
    reader->SetCurrentPosition (GUID_NULL, position);
    PropVariantClear (&position);

    const auto target = static_cast<LONGLONG> (seconds * unitsPerSecond);
    for (int attempt = 0; attempt < 400; ++attempt)
    {
        DWORD flags = 0;
        LONGLONG time = 0;
        ComPtr<IMFSample> sample;
        if (FAILED (reader->ReadSample (stream, 0, nullptr, &flags, &time, &sample)) || (flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
            return {};
        if (sample == nullptr || time + unitsPerSecond / 60 < target)
            continue;
        ComPtr<IMFMediaBuffer> buffer;
        sample->ConvertToContiguousBuffer (&buffer);
        BYTE* first = nullptr;
        DWORD length = 0;
        if (FAILED (buffer->Lock (&first, nullptr, &length)) || length < frameHeight * w * 4)
            return {};
        /* the rows may be longer than the picture is wide: the buffer holds the frame's rows, top down */
        const auto pitch = static_cast<LONG> (length / frameHeight);
        juce::Image image (juce::Image::RGB, static_cast<int> (w), static_cast<int> (h), false, juce::SoftwareImageType());
        {
            const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::writeOnly);
            for (UINT32 y = 0; y < h; ++y)
            {
                const auto* row = first + static_cast<std::ptrdiff_t> (y) * pitch;
                for (UINT32 x = 0; x < w; ++x)
                {
                    const auto* p = row + x * 4;
                    pixels.setPixelColour (static_cast<int> (x), static_cast<int> (y), juce::Colour (p[2], p[1], p[0]));
                }
            }
        }
        buffer->Unlock();
        return image;
    }
    return {};
}
