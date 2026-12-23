#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <queue>
#include <random>
#include <sstream>
#include <thread>

#include "audio_player.h"
#include "netease_api.h"
#include "radio_engine.h"

namespace radio {

namespace {

void ensureDirTree(const std::wstring& dir) {
    if (dir.empty()) return;
    size_t pos = 0;
    if (dir.size() >= 2 && dir[1] == L':') pos = 3;
    while ((pos = dir.find(L'\\', pos)) != std::wstring::npos) {
        CreateDirectoryW(dir.substr(0, pos).c_str(), nullptr);
        ++pos;
    }
    CreateDirectoryW(dir.c_str(), nullptr);
}

std::string normalizeDir(std::string d) {
    for (auto& c : d) if (c == '/') c = '\\';
    if (!d.empty() && d.back() != '\\') d.push_back('\\');
    return d;
}

std::string readTextFile(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    DWORD sz = GetFileSize(h, nullptr);
    std::string out;
    if (sz > 0 && sz < (4u << 20)) {
        out.resize(sz);
        DWORD rd = 0;
        if (ReadFile(h, &out[0], sz, &rd, nullptr)) out.resize(rd);
        else out.clear();
    }
    CloseHandle(h);
    return out;
}

void writeTextFile(const std::wstring& path, const std::string& content) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    if (!content.empty()) WriteFile(h, content.data(), static_cast<DWORD>(content.size()), &wr, nullptr);
    CloseHandle(h);
}

struct EngineState {
    std::mutex mu;
    std::string dataDir;
    std::string cacheDir;
    std::wstring cacheDirW;
    NetEaseApi api;
    AudioPlayer audio;
    bool useAudio = true;

    Config config;
    AccountInfo account;
    std::vector<Playlist> playlists;
    std::vector<Track> queue;
    int currentIndex = -1;
    std::string currentPlaylistId;
    std::string currentPlaylistName;
    bool loading = false;
    bool audioLoaded = false;
    int64_t apiDurMs = 0;
    std::string artPath;
    std::string bgPath;
    std::string statusHint = "正在初始化...";
    int activeWebPort = 16380;
    bool inCar = false;
    std::string gameRadioText = "步行中";

    RadioEngine::ToastFn toastFn = nullptr;
    int audioSlot = 0;
    std::map<int64_t, std::pair<std::string, std::string>> artCache;  // songId -> (cover, bg)
    std::mt19937 rng{std::random_device{}()};

    std::mutex qMu;
    std::condition_variable qCv;
    std::queue<std::function<void()>> tasks;
    std::atomic<bool> running{false};
    std::atomic<uint64_t> playGen{0};
    std::thread worker;
};

EngineState& S() {
    static EngineState s;
    return s;
}

void postTask(std::function<void()> fn) {
    auto& st = S();
    {
        std::lock_guard<std::mutex> lk(st.qMu);
        if (!st.running.load()) return;
        st.tasks.push(std::move(fn));
    }
    st.qCv.notify_one();
}

std::vector<Playlist> buildBuiltinPlaylists(bool loggedIn, const std::vector<Playlist>& userLists) {
    std::vector<Playlist> out;
    if (loggedIn) {
        out.push_back({"daily", "每日推荐歌曲", "", 30, true});
        out.push_back({"fm", "私人 FM", "", 0, true});
    }
    for (const auto& p : userLists) out.push_back(p);
    out.push_back({"3778678", "网易云热歌榜", "", 200, true});
    out.push_back({"3779629", "网易云新歌榜", "", 100, true});
    out.push_back({"19723756", "网易云飙升榜", "", 100, true});
    return out;
}

}  // namespace

RadioEngine& RadioEngine::instance() {
    static RadioEngine inst;
    return inst;
}

void RadioEngine::log(const std::string& msg) {
    auto& st = S();
    if (st.dataDir.empty()) return;
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char prefix[64];
    snprintf(prefix, sizeof prefix, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    std::string line = std::string(prefix) + msg + "\r\n";
    std::wstring path = wideFromUtf8(st.dataDir + "NetEaseRadio.log");
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(h, line.data(), static_cast<DWORD>(line.size()), &wr, nullptr);
        CloseHandle(h);
    }
}

void RadioEngine::setToastCallback(ToastFn fn) {
    std::lock_guard<std::mutex> lk(S().mu);
    S().toastFn = fn;
}

void RadioEngine::notify(const std::string& utf8) {
    ToastFn fn = nullptr;
    {
        std::lock_guard<std::mutex> lk(S().mu);
        fn = S().toastFn;
    }
    if (fn) fn(utf8.c_str());
}

std::string RadioEngine::dataDir() const {
    std::lock_guard<std::mutex> lk(S().mu);
    return S().dataDir;
}

std::string RadioEngine::cacheDir() const {
    std::lock_guard<std::mutex> lk(S().mu);
    return S().cacheDir;
}

void RadioEngine::start(const std::string& dataDirIn, bool startAudio) {
    auto& st = S();
    if (st.running.exchange(true)) return;

    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.dataDir = normalizeDir(dataDirIn);
        st.cacheDir = st.dataDir + "cache\\";
        st.cacheDirW = wideFromUtf8(st.cacheDir);
        st.useAudio = startAudio;
        ensureDirTree(wideFromUtf8(st.dataDir));
        ensureDirTree(st.cacheDirW);
        // Clean stale audio/art temp files from previous session
        WIN32_FIND_DATAW fd{};
        HANDLE hf = FindFirstFileW((st.cacheDirW + L"art-*").c_str(), &fd);
        if (hf != INVALID_HANDLE_VALUE) {
            do { DeleteFileW((st.cacheDirW + fd.cFileName).c_str()); } while (FindNextFileW(hf, &fd));
            FindClose(hf);
        }
        hf = FindFirstFileW((st.cacheDirW + L"cur_*").c_str(), &fd);
        if (hf != INVALID_HANDLE_VALUE) {
            do { DeleteFileW((st.cacheDirW + fd.cFileName).c_str()); } while (FindNextFileW(hf, &fd));
            FindClose(hf);
        }
    }

    loadConfig();
    loadCookieFile();
    log("NetEaseRadio Standalone engine started. dataDir=" + st.dataDir);

    if (startAudio) {
        st.audio.init(st.cacheDirW, [this]() {
            postTask([this]() { this->next(true); });
        });
        st.audio.setVolume(getConfig().volume);
    }

    st.worker = std::thread([this]() { this->workerLoop(); });

    // Initial account & playlist bootstrap
    postTask([this]() {
        this->refreshAccountLocked();
        Config cfg = this->getConfig();
        std::string targetPl = cfg.lastPlaylistId;
        bool loggedIn = false;
        {
            std::lock_guard<std::mutex> lk(S().mu);
            loggedIn = S().account.loggedIn;
        }
        if (targetPl.empty() || (!loggedIn && (targetPl == "daily" || targetPl == "fm"))) {
            targetPl = loggedIn ? "daily" : "3778678";
        }
        this->loadPlaylistSync(targetPl, false);
    });
}

void RadioEngine::stop() {
    auto& st = S();
    if (!st.running.exchange(false)) return;
    st.playGen.fetch_add(1);
    st.qCv.notify_all();
    if (st.worker.joinable()) st.worker.join();
    if (st.useAudio) st.audio.shutdown();
    log("NetEaseRadio engine stopped.");
}

void RadioEngine::workerLoop() {
    auto& st = S();
    while (true) {
        std::function<void()> fn;
        {
            std::unique_lock<std::mutex> lk(st.qMu);
            st.qCv.wait(lk, [&]() { return !st.running.load() || !st.tasks.empty(); });
            if (!st.running.load() && st.tasks.empty()) break;
            if (!st.tasks.empty()) {
                fn = std::move(st.tasks.front());
                st.tasks.pop();
            }
        }
        if (fn) {
            try { fn(); } catch (...) {}
        }
    }
}

void RadioEngine::loadConfig() {
    auto& st = S();
    std::string txt = readTextFile(wideFromUtf8(st.dataDir + "config.ini"));
    Config c;
    std::istringstream iss(txt);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        auto trimS = [](std::string s) {
            size_t a = 0, b = s.size();
            while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
            while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
            return s.substr(a, b - a);
        };
        k = trimS(k);
        v = trimS(v);
        if (k == "enabled") c.enabled = (v != "0" && v != "false");
        else if (k == "trigger_mode") c.triggerMode = std::max(0, std::min(3, atoi(v.c_str())));
        else if (k == "play_mode") c.playMode = std::max(0, std::min(2, atoi(v.c_str())));
        else if (k == "quality") c.quality = std::max(0, std::min(2, atoi(v.c_str())));
        else if (k == "volume") c.volume = std::max(0, std::min(100, atoi(v.c_str())));
        else if (k == "pause_on_exit") c.pauseOnExit = (v != "0" && v != "false");
        else if (k == "pad_mode") c.padMode = std::max(0, std::min(2, atoi(v.c_str())));
        else if (k == "card_mode") c.cardMode = std::max(0, std::min(2, atoi(v.c_str())));
        else if (k == "card_pos") c.cardPos = std::max(0, std::min(5, atoi(v.c_str())));
        else if (k == "card_nudge_x") c.cardNudgeX = std::max(-50, std::min(50, atoi(v.c_str())));
        else if (k == "card_nudge_y") c.cardNudgeY = std::max(-50, std::min(50, atoi(v.c_str())));
        else if (k == "card_size") c.cardSize = std::max(50, std::min(200, atoi(v.c_str())));
        else if (k == "web_port") { int p = atoi(v.c_str()); if (p >= 1024 && p <= 65000) c.webPort = p; }
        else if (k == "last_playlist_id" && !v.empty()) c.lastPlaylistId = v;
    }
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.config = c;
    }
    if (txt.empty()) saveConfig(c);
}

void RadioEngine::saveConfig(const Config& c) {
    std::ostringstream oss;
    oss << "[netease_radio]\r\n"
        << "enabled=" << (c.enabled ? 1 : 0) << "\r\n"
        << "trigger_mode=" << c.triggerMode << "\r\n"
        << "play_mode=" << c.playMode << "\r\n"
        << "quality=" << c.quality << "\r\n"
        << "volume=" << c.volume << "\r\n"
        << "pause_on_exit=" << (c.pauseOnExit ? 1 : 0) << "\r\n"
        << "pad_mode=" << c.padMode << "\r\n"
        << "card_mode=" << c.cardMode << "\r\n"
        << "card_pos=" << c.cardPos << "\r\n"
        << "card_nudge_x=" << c.cardNudgeX << "\r\n"
        << "card_nudge_y=" << c.cardNudgeY << "\r\n"
        << "card_size=" << c.cardSize << "\r\n"
        << "web_port=" << c.webPort << "\r\n"
        << "last_playlist_id=" << c.lastPlaylistId << "\r\n";
    writeTextFile(wideFromUtf8(S().dataDir + "config.ini"), oss.str());
}

void RadioEngine::loadCookieFile() {
    auto& st = S();
    std::string ck = readTextFile(wideFromUtf8(st.dataDir + "cookie.txt"));
    while (!ck.empty() && (ck.back() == '\r' || ck.back() == '\n' || ck.back() == ' ')) ck.pop_back();
    if (!ck.empty()) {
        st.api.setCookie(ck);
        log("Loaded saved cookie from cookie.txt (" + std::to_string(ck.size()) + " bytes)");
    }
}

void RadioEngine::saveCookieFile(const std::string& cookie) {
    writeTextFile(wideFromUtf8(S().dataDir + "cookie.txt"), cookie);
    log("Saved NetEase cookie to cookie.txt (" + std::to_string(cookie.size()) + " bytes)");
}

void RadioEngine::setGameState(bool inCar, const std::string& radioText) {
    std::lock_guard<std::mutex> lk(S().mu);
    S().inCar = inCar;
    S().gameRadioText = radioText;
}

void RadioEngine::setActiveWebPort(int port) {
    std::lock_guard<std::mutex> lk(S().mu);
    S().activeWebPort = port;
}

bool RadioEngine::qrCreate(std::string& outKey, std::string& outUrl, std::string& outErr) {
    if (!S().api.qrCreateKey(outKey, outErr)) return false;
    outUrl = "https://music.163.com/login?codekey=" + outKey;
    return true;
}

QrCheckResult RadioEngine::qrCheck(const std::string& key) {
    std::vector<std::string> setCookies;
    QrCheckResult res = S().api.qrCheck(key, setCookies);
    if (res.code == 803) {
        std::string fullCk = S().api.getCookie();
        saveCookieFile(fullCk);
        refreshAccountAsync();
    }
    return res;
}

bool RadioEngine::setRawCookie(const std::string& rawCookie, std::string& outErr) {
    if (rawCookie.empty()) {
        outErr = "Cookie 不能为空";
        return false;
    }
    S().api.setCookie(rawCookie);
    AccountInfo acc = S().api.getAccount();
    if (!acc.loggedIn) {
        outErr = "Cookie 无效或已过期（未获取到网易云账号信息，请确认包含 MUSIC_U）";
        return false;
    }
    saveCookieFile(S().api.getCookie());
    refreshAccountAsync();
    return true;
}

void RadioEngine::logout() {
    auto& st = S();
    st.api.setCookie("");
    DeleteFileW(wideFromUtf8(st.dataDir + "cookie.txt").c_str());
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.account = AccountInfo{};
        st.playlists = buildBuiltinPlaylists(false, {});
        st.statusHint = "已退出登录，请网页扫码重新登录";
    }
    log("Logged out and removed cookie.txt");
}

void RadioEngine::refreshAccountAsync() {
    postTask([this]() {
        this->refreshAccountLocked();
        bool loggedIn = false;
        std::string curPl;
        {
            std::lock_guard<std::mutex> lk(S().mu);
            loggedIn = S().account.loggedIn;
            curPl = S().currentPlaylistId;
        }
        if (loggedIn && (curPl.empty() || curPl == "3778678")) {
            this->loadPlaylistSync("daily", false);
        }
    });
}

void RadioEngine::refreshAccountLocked() {
    auto& st = S();
    AccountInfo acc = st.api.getAccount();
    std::vector<Playlist> userLists;
    if (acc.loggedIn) {
        userLists = st.api.getUserPlaylists(acc.uid);
        log("Logged in as: " + acc.nickname + " (uid=" + std::to_string(acc.uid) + ", playlists=" + std::to_string(userLists.size()) + ")");
    } else {
        log("Not logged in (guest mode with public charts)");
    }
    auto merged = buildBuiltinPlaylists(acc.loggedIn, userLists);
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.account = acc;
        st.playlists = std::move(merged);
        if (acc.loggedIn) {
            st.statusHint = "已登录：" + acc.nickname;
        } else {
            st.statusHint = "未登录（按 F5 打开网页扫码登录）";
        }
    }
    if (acc.loggedIn) {
        notify("网易云电台：已登录账号「" + acc.nickname + "」");
    }
}

std::vector<Playlist> RadioEngine::getPlaylists() {
    std::lock_guard<std::mutex> lk(S().mu);
    return S().playlists;
}

std::vector<Track> RadioEngine::getQueue() {
    std::lock_guard<std::mutex> lk(S().mu);
    return S().queue;
}

void RadioEngine::loadPlaylistAsync(const std::string& playlistId, bool autoPlay) {
    postTask([this, playlistId, autoPlay]() {
        this->loadPlaylistSync(playlistId, autoPlay);
    });
}

void RadioEngine::loadPlaylistSync(const std::string& playlistId, bool autoPlay) {
    auto& st = S();
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.loading = true;
        st.statusHint = "正在加载歌单...";
    }

    std::vector<Track> tracks;
    std::string plName;
    std::string err;
    bool ok = false;

    if (playlistId == "daily") {
        plName = "每日推荐歌曲";
        ok = st.api.getDailyRecommend(tracks, err);
    } else if (playlistId == "fm") {
        plName = "私人 FM";
        ok = st.api.getPersonalFM(tracks, err);
    } else {
        ok = st.api.getPlaylistTracks(playlistId, plName, tracks, err);
    }
    if (ok && !err.empty()) {
        log("loadPlaylist partial (" + playlistId + "): " + err);
    }

    if (!ok || tracks.empty()) {
        std::lock_guard<std::mutex> lk(st.mu);
        st.loading = false;
        st.statusHint = err.empty() ? "歌单为空或加载失败" : err;
        log("loadPlaylist failed (" + playlistId + "): " + st.statusHint);
        return;
    }

    int startIdx = 0;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.queue = std::move(tracks);
        st.currentPlaylistId = playlistId;
        st.currentPlaylistName = plName;
        st.currentIndex = 0;
        st.audioLoaded = false;
        st.loading = false;
        st.config.lastPlaylistId = playlistId;
        if (st.config.playMode == MODE_SHUFFLE && st.queue.size() > 1) {
            std::uniform_int_distribution<int> dist(0, static_cast<int>(st.queue.size()) - 1);
            startIdx = dist(st.rng);
            st.currentIndex = startIdx;
        }
        st.statusHint = "已加载：" + plName + "（" + std::to_string(st.queue.size()) + " 首）";
        saveConfig(st.config);
    }
    log("Loaded playlist '" + plName + "' (" + playlistId + "), tracks=" + std::to_string(S().queue.size()));

    if (autoPlay) {
        startTrackSync(startIdx, true, 0);
    }
}

void RadioEngine::playTrackAt(int index) {
    postTask([this, index]() {
        this->startTrackSync(index, true, 0);
    });
}

void RadioEngine::playSingleTrack(const Track& t) {
    postTask([this, t]() {
        auto& st = S();
        int idx = 0;
        {
            std::lock_guard<std::mutex> lk(st.mu);
            bool found = false;
            for (size_t i = 0; i < st.queue.size(); ++i) {
                if (st.queue[i].id == t.id) { idx = static_cast<int>(i); found = true; break; }
            }
            if (!found) {
                st.queue.insert(st.queue.begin(), t);
                idx = 0;
                if (st.currentPlaylistName.empty()) st.currentPlaylistName = "搜索播放";
            }
        }
        this->startTrackSync(idx, true, 0);
    });
}

std::vector<Track> RadioEngine::searchSongs(const std::string& query, std::string& outErr) {
    std::vector<Track> tracks;
    S().api.searchSongs(query, tracks, outErr);
    return tracks;
}

void RadioEngine::startTrackSync(int index, bool autoPlay, int hopCount) {
    auto& st = S();
    const uint64_t gen = st.playGen.fetch_add(1) + 1;

    Track track;
    int quality = QUAL_EXHIGH;
    int vol = 70;
    int qSize = 0;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        qSize = static_cast<int>(st.queue.size());
        if (qSize == 0) {
            st.loading = false;
            st.statusHint = "播放列表为空，请先在网页端选择歌单";
            return;
        }
        if (index < 0) index = (index % qSize + qSize) % qSize;
        if (index >= qSize) index = index % qSize;
        st.currentIndex = index;
        track = st.queue[static_cast<size_t>(index)];
        quality = st.config.quality;
        vol = st.config.volume;
        st.loading = true;
        st.apiDurMs = track.durationMs;
        st.statusHint = "正在缓冲：" + track.title;
    }

    // 1. Fetch & render album cover (up to 64 unique tracks per session for ViceHook texture budget)
    std::string covPath, bgPath;
    bool needCover = false;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        auto it = st.artCache.find(track.id);
        if (it != st.artCache.end()) {
            covPath = it->second.first;
            bgPath = it->second.second;
        } else if (!track.coverUrl.empty() && st.artCache.size() < 64) {
            needCover = true;
        }
    }
    if (needCover) {
        std::wstring rawImg = st.cacheDirW + L"raw_cover.jpg";
        std::string url = track.coverUrl;
        if (url.find('?') == std::string::npos) url += "?param=240y240";
        if (st.api.downloadToFile(url, rawImg, 4u << 20)) {
            std::wstring covW = st.cacheDirW + L"art-" + std::to_wstring(track.id) + L"-cover.png";
            std::wstring bgW  = st.cacheDirW + L"art-" + std::to_wstring(track.id) + L"-bg.png";
            if (st.audio.buildCoverAndBg(rawImg, covW, bgW)) {
                covPath = utf8FromWide(covW);
                bgPath = (GetFileAttributesW(bgW.c_str()) != INVALID_FILE_ATTRIBUTES) ? utf8FromWide(bgW) : "";
                std::lock_guard<std::mutex> lk(st.mu);
                st.artCache[track.id] = {covPath, bgPath};
            }
            DeleteFileW(rawImg.c_str());
        }
    }
    if (st.playGen.load() != gen) return;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.artPath = covPath;
        st.bgPath = bgPath;
    }

    // 2. Fetch playable audio URL
    std::string audioUrl, audioType, err;
    int64_t urlDurMs = 0;
    if (!st.api.getSongUrl(track.id, quality, audioUrl, urlDurMs, audioType, err)) {
        log("No audio URL for '" + track.title + "' (id=" + std::to_string(track.id) + "): " + err);
        if (hopCount < 5 && qSize > 1 && st.playGen.load() == gen) {
            startTrackSync((index + 1) % qSize, autoPlay, hopCount + 1);
            return;
        }
        std::lock_guard<std::mutex> lk(st.mu);
        st.loading = false;
        st.statusHint = err;
        return;
    }
    if (st.playGen.load() != gen) return;

    // 3. Download track to alternating local slot under <dataDir>\cache\ so MFPlay plays with zero TLS/Referer friction
    std::wstring ext = L".mp3";
    if (audioType == "flac") ext = L".flac";
    else if (audioType == "m4a" || audioType == "aac") ext = L".m4a";
    int slot = 0;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.audioSlot = 1 - st.audioSlot;
        slot = st.audioSlot;
    }
    std::wstring localAudio = st.cacheDirW + L"cur_" + std::to_wstring(slot) + ext;
    if (!st.api.downloadToFile(audioUrl, localAudio, 80u << 20)) {
        log("Audio download failed for '" + track.title + "'");
        if (hopCount < 5 && qSize > 1 && st.playGen.load() == gen) {
            startTrackSync((index + 1) % qSize, autoPlay, hopCount + 1);
            return;
        }
        std::lock_guard<std::mutex> lk(st.mu);
        st.loading = false;
        st.statusHint = "音频下载失败，请检查网络";
        return;
    }
    if (st.playGen.load() != gen) return;

    // 4. Load into MFPlay & play
    bool loaded = true;
    if (st.useAudio) {
        loaded = st.audio.loadAndPlay(localAudio, autoPlay, vol);
    }
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.loading = false;
        st.audioLoaded = loaded;
        if (urlDurMs > 0) st.apiDurMs = urlDurMs;
        st.statusHint = loaded ? (autoPlay ? "正在播放" : "已暂停") : "本地音频解码器加载失败";
    }
    log("Track ready: " + track.artist + " - " + track.title + " (" + audioType + ", loaded=" + (loaded ? "1" : "0") + ")");
}

void RadioEngine::play() {
    postTask([this]() {
        auto& st = S();
        bool loaded = false;
        int idx = 0;
        int qSize = 0;
        std::string lastPl;
        {
            std::lock_guard<std::mutex> lk(st.mu);
            loaded = st.audioLoaded;
            idx = st.currentIndex >= 0 ? st.currentIndex : 0;
            qSize = static_cast<int>(st.queue.size());
            lastPl = st.config.lastPlaylistId;
        }
        if (loaded && st.useAudio) {
            st.audio.play();
            std::lock_guard<std::mutex> lk(st.mu);
            st.statusHint = "正在播放";
        } else if (qSize > 0) {
            startTrackSync(idx, true, 0);
        } else {
            loadPlaylistSync(lastPl.empty() ? "3778678" : lastPl, true);
        }
    });
}

void RadioEngine::pause() {
    postTask([this]() {
        auto& st = S();
        if (st.useAudio) st.audio.pause();
        std::lock_guard<std::mutex> lk(st.mu);
        st.statusHint = "已暂停";
    });
}

void RadioEngine::togglePlayPause() {
    auto& st = S();
    if (st.useAudio && st.audio.isPlaying()) pause();
    else play();
}

void RadioEngine::next(bool fromAutoEnd) {
    postTask([this, fromAutoEnd]() {
        auto& st = S();
        int idx = 0, qSize = 0, mode = MODE_LIST_LOOP;
        std::string plId;
        {
            std::lock_guard<std::mutex> lk(st.mu);
            idx = st.currentIndex;
            qSize = static_cast<int>(st.queue.size());
            mode = st.config.playMode;
            plId = st.currentPlaylistId;
        }
        if (qSize == 0) {
            loadPlaylistSync("3778678", true);
            return;
        }
        int nextIdx = idx;
        if (fromAutoEnd && mode == MODE_SINGLE_LOOP) {
            nextIdx = idx < 0 ? 0 : idx;
        } else if (plId == "fm" && idx + 1 >= qSize) {
            // Auto-refill Personal FM!
            loadPlaylistSync("fm", true);
            return;
        } else if (mode == MODE_SHUFFLE && qSize > 1) {
            std::lock_guard<std::mutex> lk(st.mu);
            std::uniform_int_distribution<int> dist(0, qSize - 1);
            do { nextIdx = dist(st.rng); } while (nextIdx == idx);
        } else {
            nextIdx = (idx + 1) % qSize;
        }
        startTrackSync(nextIdx, true, 0);
    });
}

void RadioEngine::prev() {
    postTask([this]() {
        auto& st = S();
        int idx = 0, qSize = 0;
        {
            std::lock_guard<std::mutex> lk(st.mu);
            idx = st.currentIndex;
            qSize = static_cast<int>(st.queue.size());
        }
        if (qSize == 0) return;
        int prevIdx = (idx - 1 + qSize) % qSize;
        startTrackSync(prevIdx, true, 0);
    });
}

Config RadioEngine::getConfig() {
    std::lock_guard<std::mutex> lk(S().mu);
    return S().config;
}

void RadioEngine::updateConfig(const Config& cfg) {
    auto& st = S();
    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.config = cfg;
    }
    if (st.useAudio) st.audio.setVolume(cfg.volume);
    saveConfig(cfg);
}

void RadioEngine::setVolume(int pct) {
    pct = std::max(0, std::min(100, pct));
    Config c = getConfig();
    c.volume = pct;
    updateConfig(c);
}

void RadioEngine::setPlayMode(int mode) {
    Config c = getConfig();
    c.playMode = std::max(0, std::min(2, mode));
    updateConfig(c);
}

void RadioEngine::setQuality(int qual) {
    Config c = getConfig();
    c.quality = std::max(0, std::min(2, qual));
    updateConfig(c);
}

Snapshot RadioEngine::getSnapshot() {
    auto& st = S();
    Snapshot out;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        out.loading = st.loading;
        out.currentIndex = st.currentIndex;
        out.queueSize = static_cast<int>(st.queue.size());
        if (st.currentIndex >= 0 && st.currentIndex < out.queueSize) {
            out.hasTrack = true;
            out.currentTrack = st.queue[static_cast<size_t>(st.currentIndex)];
        }
        out.currentPlaylistId = st.currentPlaylistId;
        out.currentPlaylistName = st.currentPlaylistName;
        out.artPath = st.artPath;
        out.bgPath = st.bgPath;
        out.statusHint = st.statusHint;
        out.account = st.account;
        out.config = st.config;
        out.activeWebPort = st.activeWebPort;
        out.inCar = st.inCar;
        out.gameRadioText = st.gameRadioText;
        out.durMs = st.apiDurMs;
    }
    if (st.useAudio) {
        out.playing = st.audio.isPlaying();
        out.paused = st.audio.isPaused();
        out.posMs = st.audio.getPositionMs();
        int64_t mfDur = st.audio.getDurationMs();
        if (mfDur > 0) out.durMs = mfDur;
    }
    out.stampMs = GetTickCount64();
    return out;
}

const char* RadioEngine::iconPath(int idx) {
    return S().audio.iconPath(idx);
}

}  // namespace radio
