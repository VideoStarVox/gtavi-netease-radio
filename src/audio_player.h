#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace radio {

// Windows Media Foundation (MFPlay) audio player + WIC album cover & NetEase Red icon generator.
class AudioPlayer {
public:
    AudioPlayer();
    ~AudioPlayer();

    void init(const std::wstring& cacheDir, std::function<void()> onTrackEnded);
    void shutdown();

    bool loadAndPlay(const std::wstring& filePath, bool startPlaying, int volumePct);
    void play();
    void pause();
    void stop();
    void setVolume(int pct);

    bool isPlaying() const;
    bool isPaused() const;
    int64_t getPositionMs() const;
    int64_t getDurationMs() const;

    // WIC image utilities (all cached inside cacheDir on H:)
    bool buildCoverAndBg(const std::wstring& rawImagePath, const std::wstring& outCoverPng, const std::wstring& outBgPng);
    const char* iconPath(int idx) const;  // 0=play, 1=pause, 2=prev, 3=next

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace radio
