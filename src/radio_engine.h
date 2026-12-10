#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace radio {

enum TriggerMode {
    TRIG_RADIO_OFF   = 0,  // 关闭游戏电台时播放
    TRIG_ON_DEMAND   = 1,  // ON DEMAND 频道播放
    TRIG_ANY_VEHICLE = 2,  // 任意载具内播放
    TRIG_MANUAL_ONLY = 3,  // 仅手动播放
};

enum PlayMode {
    MODE_LIST_LOOP   = 0,  // 列表循环
    MODE_SHUFFLE     = 1,  // 随机播放
    MODE_SINGLE_LOOP = 2,  // 单曲循环
};

enum QualityLevel {
    QUAL_STANDARD = 0,  // 标准 128k
    QUAL_EXHIGH   = 1,  // 极高 320k
    QUAL_LOSSLESS = 2,  // 无损 FLAC
};

enum PadMode {
    PAD_OFF      = 0,
    PAD_RS_DPAD  = 1,  // 右摇杆按下 + 十字键
    PAD_AX       = 2,  // A 播放暂停 / X 下一首
};

enum CardMode {
    CARD_OFF    = 0,
    CARD_AUTO   = 1,
    CARD_ALWAYS = 2,
};

struct Track {
    int64_t     id = 0;
    std::string title;
    std::string artist;
    std::string album;
    std::string coverUrl;
    int64_t     durationMs = 0;
};

struct Playlist {
    std::string id;        // numeric playlist ID, or "daily", "fm", "hot", "new", "soar"
    std::string name;
    std::string coverUrl;
    int         trackCount = 0;
    bool        isSpecial = false;
};

struct AccountInfo {
    bool        loggedIn = false;
    int64_t     uid = 0;
    std::string nickname;
    std::string avatarUrl;
    int         vipType = 0;
};

struct QrCheckResult {
    int         code = 0;  // 800 expired, 801 waiting, 802 confirming, 803 success
    std::string message;
    std::string nickname;
    std::string avatarUrl;
};

struct Config {
    bool enabled      = true;
    int  triggerMode  = TRIG_RADIO_OFF;
    int  playMode     = MODE_LIST_LOOP;
    int  quality      = QUAL_EXHIGH;
    int  volume       = 70;
    bool pauseOnExit  = true;
    int  padMode      = PAD_RS_DPAD;
    int  cardMode     = CARD_AUTO;
    int  cardPos      = 0;    // 0..5
    int  cardNudgeX   = 0;    // -50..50
    int  cardNudgeY   = 0;    // -50..50
    int  cardSize     = 100;  // 50..200
    int  webPort      = 16380;
    std::string lastPlaylistId = "daily";
};

struct Snapshot {
    bool        playing = false;
    bool        paused  = false;
    bool        loading = false;
    bool        hasTrack = false;
    Track       currentTrack;
    int         currentIndex = -1;
    int         queueSize = 0;
    std::string currentPlaylistId;
    std::string currentPlaylistName;
    int64_t     posMs = 0;
    int64_t     durMs = 0;
    uint64_t    stampMs = 0;
    std::string artPath;      // local rounded cover PNG path (UTF-8)
    std::string bgPath;       // local blurred glass background PNG path (UTF-8)
    std::string statusHint;   // human-readable Chinese status/error hint
    AccountInfo account;
    Config      config;
    int         activeWebPort = 16380;
    bool        inCar = false;
    std::string gameRadioText = "未进入载具";
};

// Global singleton engine shared by standalone ASI + built-in HTTP web server + standalone Web login tool.
class RadioEngine {
public:
    static RadioEngine& instance();

    // dataDir: e.g. "<Larp>\mods\NetEaseRadio\" (UTF-8). Creates dir, loads cookie.txt & config.ini, starts workers.
    void start(const std::string& dataDir, bool startAudio = true);
    void stop();

    std::string dataDir() const;
    std::string cacheDir() const;
    void log(const std::string& msg);

    // Toast hook for in-game notifications
    using ToastFn = void(*)(const char* utf8);
    void setToastCallback(ToastFn fn);
    void notify(const std::string& utf8);

    // Game state fed from ViceHook script fiber
    void setGameState(bool inCar, const std::string& radioText);
    void setActiveWebPort(int port);

    // Account & QR login
    bool qrCreate(std::string& outKey, std::string& outUrl, std::string& outErr);
    QrCheckResult qrCheck(const std::string& key);
    bool setRawCookie(const std::string& rawCookie, std::string& outErr);
    void logout();
    void refreshAccountAsync();

    // Playlists & Search
    std::vector<Playlist> getPlaylists();
    std::vector<Track>    getQueue();
    void loadPlaylistAsync(const std::string& playlistId, bool autoPlay = true);
    void playTrackAt(int index);
    void playSingleTrack(const Track& t);
    std::vector<Track> searchSongs(const std::string& query, std::string& outErr);

    // Playback controls
    void play();
    void pause();
    void togglePlayPause();
    void next(bool fromAutoEnd = false);
    void prev();

    // Config mutations (auto-saved to config.ini)
    Config getConfig();
    void updateConfig(const Config& cfg);
    void setVolume(int pct);
    void setPlayMode(int mode);
    void setQuality(int qual);

    // Snapshot for UI & Web API
    Snapshot getSnapshot();
    const char* iconPath(int idx);  // 0=play, 1=pause, 2=prev, 3=next

private:
    RadioEngine() = default;
    void loadConfig();
    void saveConfig(const Config& cfg);
    void loadCookieFile();
    void saveCookieFile(const std::string& cookie);
    void refreshAccountLocked();
    void loadPlaylistSync(const std::string& playlistId, bool autoPlay);
    void startTrackSync(int index, bool autoPlay, int hopCount);
    void workerLoop();
};

}  // namespace radio
