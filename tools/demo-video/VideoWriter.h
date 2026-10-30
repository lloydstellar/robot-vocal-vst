#pragma once

#include <juce_graphics/juce_graphics.h>

#include <memory>

/**
 * Writes an MP4 with Windows Media Foundation: H.264 video from ARGB images
 * and AAC audio from float samples, so a film needs no encoder installed.
 */
class VideoWriter
{
public:
    VideoWriter (const juce::File& file, int width, int height, int fps, int sampleRate);
    ~VideoWriter();

    /** Empty while all is well, otherwise what failed first. */
    juce::String error() const;

    /** The next frame: an ARGB image of the film's size. */
    void addFrame (const juce::Image& frame);

    /** The next stereo samples, clipped to 16 bits. */
    void addAudio (const float* left, const float* right, int frames);

    /** Writes the index and closes the file; false when anything failed. */
    bool finish();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

/** The frame of an MP4 at [seconds], decoded with Media Foundation: for checking a film without a player. */
juce::Image readVideoFrame (const juce::File& file, double seconds);
