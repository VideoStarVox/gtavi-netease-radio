#pragma once

#include "radio_engine.h"
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace radio {

namespace detail {
using FetchSongs = std::function<bool(const std::string& ids, std::string& response)>;
bool parsePlaylist(const std::string& body, const FetchSongs& fetchSongs,
                   std::string& name, std::vector<Track>& tracks, std::string& err);
}  // namespace detail

class NetEaseApi {
public:
    void setCookie(const std::string& cookieStr);
    std::string getCookie() const;
    void mergeSetCookies(const std::vector<std::string>& setCookieHeaders);

    bool qrCreateKey(std::string& outKey, std::string& outErr);
    QrCheckResult qrCheck(const std::string& key, std::vector<std::string>& outSetCookies);

    AccountInfo getAccount();
    std::vector<Playlist> getUserPlaylists(int64_t uid);
    bool getPlaylistTracks(const std::string& playlistId, std::string& outName, std::vector<Track>& outTracks, std::string& outErr);
    bool getDailyRecommend(std::vector<Track>& outTracks, std::string& outErr);
    bool getPersonalFM(std::vector<Track>& outTracks, std::string& outErr);
    bool searchSongs(const std::string& query, std::vector<Track>& outTracks, std::string& outErr);
    bool getSongUrl(int64_t songId, int qualityLevel, std::string& outUrl, int64_t& outDurMs, std::string& outType, std::string& outErr);

    bool downloadToFile(const std::string& url, const std::wstring& destPath, size_t maxBytes = 64u << 20);

private:
    bool postForm(const std::wstring& path, const std::string& formBody,
                  std::string& outBody, std::vector<std::string>* outSetCookies = nullptr,
                  std::string* outErr = nullptr);

    mutable std::mutex mu_;
    std::string cookie_;
};

std::string utf8FromWide(const std::wstring& w);
std::wstring wideFromUtf8(const std::string& s);
std::string urlEncode(const std::string& s);

}  // namespace radio
