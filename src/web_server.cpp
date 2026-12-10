#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "nlohmann/json.hpp"
#include "netease_api.h"
#include "qrcodegen.hpp"
#include "radio_engine.h"
#include "web_server.h"
#include "web_ui.h"

using json = nlohmann::json;
using qrcodegen::QrCode;

namespace radio {

namespace {

struct ServerState {
    std::atomic<bool> running{false};
    std::atomic<int>  boundPort{0};
    SOCKET            listenSock = INVALID_SOCKET;
    std::thread       acceptThread;
    bool              wsaInited = false;
};

ServerState& WS() {
    static ServerState s;
    return s;
}

std::string urlDecode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            char hex[3] = {s[i + 1], s[i + 2], 0};
            out.push_back(static_cast<char>(strtol(hex, nullptr, 16)));
            i += 2;
        } else if (s[i] == '+') {
            out.push_back(' ');
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string queryParam(const std::string& query, const std::string& key) {
    size_t pos = 0;
    while (pos < query.size()) {
        size_t amp = query.find('&', pos);
        if (amp == std::string::npos) amp = query.size();
        size_t eq = query.find('=', pos);
        if (eq != std::string::npos && eq < amp) {
            if (query.substr(pos, eq - pos) == key) {
                return urlDecode(query.substr(eq + 1, amp - eq - 1));
            }
        }
        pos = amp + 1;
    }
    return {};
}

std::string buildQrSvg(const std::string& text) {
    const QrCode qr = QrCode::encodeText(text.c_str(), QrCode::Ecc::MEDIUM);
    const int border = 2;
    const int sz = qr.getSize() + border * 2;
    std::ostringstream sb;
    sb << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
       << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " << sz << " " << sz
       << "\" shape-rendering=\"crispEdges\">\n"
       << "<rect width=\"100%\" height=\"100%\" fill=\"#ffffff\"/>\n"
       << "<path d=\"";
    for (int y = 0; y < qr.getSize(); ++y) {
        for (int x = 0; x < qr.getSize(); ++x) {
            if (qr.getModule(x, y)) {
                sb << "M" << (x + border) << "," << (y + border) << "h1v1h-1z";
            }
        }
    }
    sb << "\" fill=\"#000000\"/>\n</svg>\n";
    return sb.str();
}

void sendResponse(SOCKET sock, int code, const char* statusText, const char* contentType, const std::string& body) {
    std::ostringstream hdr;
    hdr << "HTTP/1.1 " << code << " " << statusText << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Cache-Control: no-store\r\n"
        << "Connection: close\r\n\r\n";
    std::string h = hdr.str();
    send(sock, h.data(), static_cast<int>(h.size()), 0);
    size_t sent = 0;
    while (sent < body.size()) {
        int n = send(sock, body.data() + sent, static_cast<int>(std::min<size_t>(body.size() - sent, 65536)), 0);
        if (n <= 0) break;
        sent += static_cast<size_t>(n);
    }
}

json trackToJson(const Track& t) {
    return json{
        {"id", t.id},
        {"title", t.title},
        {"artist", t.artist},
        {"album", t.album},
        {"coverUrl", t.coverUrl},
        {"durationMs", t.durationMs},
    };
}

}  // namespace

WebServer& WebServer::instance() {
    static WebServer inst;
    return inst;
}

int WebServer::start(int preferredPort) {
    auto& ws = WS();
    if (ws.running.load()) return ws.boundPort.load();

    WSADATA wd{};
    if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return 0;
    ws.wsaInited = true;

    SOCKET s = INVALID_SOCKET;
    int chosenPort = 0;
    for (int p = preferredPort; p < preferredPort + 10; ++p) {
        s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) break;
        BOOL reuse = TRUE;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // 127.0.0.1 only for security
        addr.sin_port = htons(static_cast<u_short>(p));
        if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0 && listen(s, 16) == 0) {
            chosenPort = p;
            break;
        }
        closesocket(s);
        s = INVALID_SOCKET;
    }

    if (s == INVALID_SOCKET || chosenPort == 0) {
        WSACleanup();
        ws.wsaInited = false;
        return 0;
    }

    ws.listenSock = s;
    ws.boundPort.store(chosenPort);
    ws.running.store(true);
    RadioEngine::instance().setActiveWebPort(chosenPort);
    RadioEngine::instance().log("Web console started at http://127.0.0.1:" + std::to_string(chosenPort));
    ws.acceptThread = std::thread([this]() { this->acceptLoop(); });
    return chosenPort;
}

void WebServer::stop() {
    auto& ws = WS();
    if (!ws.running.exchange(false)) return;
    if (ws.listenSock != INVALID_SOCKET) {
        closesocket(ws.listenSock);
        ws.listenSock = INVALID_SOCKET;
    }
    if (ws.acceptThread.joinable()) ws.acceptThread.join();
    if (ws.wsaInited) {
        WSACleanup();
        ws.wsaInited = false;
    }
    ws.boundPort.store(0);
}

int WebServer::port() const {
    return WS().boundPort.load();
}

void WebServer::acceptLoop() {
    auto& ws = WS();
    while (ws.running.load()) {
        sockaddr_in cli{};
        int cliLen = sizeof(cli);
        SOCKET c = accept(ws.listenSock, reinterpret_cast<sockaddr*>(&cli), &cliLen);
        if (c == INVALID_SOCKET) {
            if (!ws.running.load()) break;
            Sleep(20);
            continue;
        }
        std::thread([this, c]() { this->handleClient(static_cast<uintptr_t>(c)); }).detach();
    }
}

void WebServer::handleClient(uintptr_t rawSock) {
    SOCKET sock = static_cast<SOCKET>(rawSock);
    DWORD timeoutMs = 4000;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

    std::string req;
    char buf[4096];
    size_t headerEnd = std::string::npos;
    size_t contentLen = 0;

    while (req.size() < 262144) {
        int n = recv(sock, buf, sizeof(buf), 0);
        if (n <= 0) break;
        req.append(buf, static_cast<size_t>(n));
        if (headerEnd == std::string::npos) {
            headerEnd = req.find("\r\n\r\n");
            if (headerEnd != std::string::npos) {
                std::string hdrs = req.substr(0, headerEnd);
                std::string lowerH = hdrs;
                for (auto& ch : lowerH) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
                size_t cl = lowerH.find("content-length:");
                if (cl != std::string::npos) {
                    contentLen = static_cast<size_t>(strtoul(lowerH.c_str() + cl + 15, nullptr, 10));
                }
            }
        }
        if (headerEnd != std::string::npos && req.size() >= headerEnd + 4 + contentLen) break;
    }

    if (headerEnd == std::string::npos) {
        closesocket(sock);
        return;
    }

    size_t firstLineEnd = req.find("\r\n");
    std::string firstLine = req.substr(0, firstLineEnd);
    std::istringstream fls(firstLine);
    std::string method, target;
    fls >> method >> target;
    std::string path = target, query;
    size_t qpos = target.find('?');
    if (qpos != std::string::npos) {
        path = target.substr(0, qpos);
        query = target.substr(qpos + 1);
    }
    std::string body = req.substr(headerEnd + 4, contentLen);

    auto& eng = RadioEngine::instance();

    if (method == "GET" && (path == "/" || path == "/index.html")) {
        sendResponse(sock, 200, "OK", "text/html; charset=utf-8", kWebUiHtml);
    } else if (method == "GET" && path == "/api/qr/svg") {
        std::string text = queryParam(query, "text");
        if (text.empty()) {
            sendResponse(sock, 400, "Bad Request", "text/plain", "missing text");
        } else {
            sendResponse(sock, 200, "OK", "image/svg+xml; charset=utf-8", buildQrSvg(text));
        }
    } else if (method == "GET" && path == "/api/qr/create") {
        std::string key, url, err;
        bool ok = eng.qrCreate(key, url, err);
        json j = {{"ok", ok}, {"key", key}, {"url", url}, {"error", err}};
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", j.dump());
    } else if (method == "GET" && path == "/api/qr/check") {
        std::string key = queryParam(query, "key");
        QrCheckResult r = eng.qrCheck(key);
        json j = {{"code", r.code}, {"message", r.message}, {"nickname", r.nickname}, {"avatarUrl", r.avatarUrl}};
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", j.dump());
    } else if (method == "POST" && path == "/api/cookie") {
        try {
            auto jb = json::parse(body);
            std::string err;
            bool ok = eng.setRawCookie(jb.value("cookie", std::string()), err);
            sendResponse(sock, 200, "OK", "application/json; charset=utf-8", json{{"ok", ok}, {"error", err}}.dump());
        } catch (...) {
            sendResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", R"({"ok":false,"error":"JSON 格式错误"})");
        }
    } else if (method == "POST" && path == "/api/logout") {
        eng.logout();
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
    } else if (method == "GET" && path == "/api/state") {
        Snapshot s = eng.getSnapshot();
        json j = {
            {"playing", s.playing},
            {"paused", s.paused},
            {"loading", s.loading},
            {"hasTrack", s.hasTrack},
            {"currentTrack", trackToJson(s.currentTrack)},
            {"currentIndex", s.currentIndex},
            {"queueSize", s.queueSize},
            {"currentPlaylistId", s.currentPlaylistId},
            {"currentPlaylistName", s.currentPlaylistName},
            {"posMs", s.posMs},
            {"durMs", s.durMs},
            {"statusHint", s.statusHint},
            {"inCar", s.inCar},
            {"gameRadioText", s.gameRadioText},
            {"activeWebPort", s.activeWebPort},
            {"account", {
                {"loggedIn", s.account.loggedIn},
                {"uid", s.account.uid},
                {"nickname", s.account.nickname},
                {"avatarUrl", s.account.avatarUrl},
                {"vipType", s.account.vipType},
            }},
            {"config", {
                {"enabled", s.config.enabled},
                {"triggerMode", s.config.triggerMode},
                {"playMode", s.config.playMode},
                {"quality", s.config.quality},
                {"volume", s.config.volume},
                {"pauseOnExit", s.config.pauseOnExit},
                {"padMode", s.config.padMode},
                {"cardMode", s.config.cardMode},
                {"cardPos", s.config.cardPos},
                {"cardSize", s.config.cardSize},
            }}
        };
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", j.dump());
    } else if (method == "GET" && path == "/api/playlists") {
        auto pls = eng.getPlaylists();
        json arr = json::array();
        for (const auto& p : pls) {
            arr.push_back({{"id", p.id}, {"name", p.name}, {"coverUrl", p.coverUrl}, {"trackCount", p.trackCount}, {"isSpecial", p.isSpecial}});
        }
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", arr.dump());
    } else if (method == "GET" && path == "/api/queue") {
        auto q = eng.getQueue();
        auto s = eng.getSnapshot();
        json arr = json::array();
        for (const auto& t : q) arr.push_back(trackToJson(t));
        json j = {{"currentIndex", s.currentIndex}, {"tracks", arr}};
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", j.dump());
    } else if (method == "POST" && path == "/api/playlist/load") {
        try {
            auto jb = json::parse(body);
            eng.loadPlaylistAsync(jb.value("id", std::string("3778678")), jb.value("play", true));
            sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
        } catch (...) {
            sendResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", R"({"ok":false})");
        }
    } else if (method == "GET" && path == "/api/search") {
        std::string q = queryParam(query, "q");
        std::string err;
        auto tracks = eng.searchSongs(q, err);
        json arr = json::array();
        for (const auto& t : tracks) arr.push_back(trackToJson(t));
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", json{{"ok", err.empty()}, {"error", err}, {"tracks", arr}}.dump());
    } else if (method == "POST" && path == "/api/track/select") {
        try {
            auto jb = json::parse(body);
            eng.playTrackAt(jb.value("index", 0));
            sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
        } catch (...) {
            sendResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", R"({"ok":false})");
        }
    } else if (method == "POST" && path == "/api/track/play") {
        try {
            auto jb = json::parse(body);
            Track t;
            t.id = jb.value("id", static_cast<int64_t>(0));
            t.title = jb.value("title", std::string());
            t.artist = jb.value("artist", std::string());
            t.album = jb.value("album", std::string());
            t.coverUrl = jb.value("coverUrl", std::string());
            t.durationMs = jb.value("durationMs", static_cast<int64_t>(0));
            if (t.id > 0) eng.playSingleTrack(t);
            sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
        } catch (...) {
            sendResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", R"({"ok":false})");
        }
    } else if (method == "POST" && path == "/api/play") {
        eng.play();
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
    } else if (method == "POST" && path == "/api/pause") {
        eng.pause();
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
    } else if (method == "POST" && path == "/api/toggle") {
        eng.togglePlayPause();
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
    } else if (method == "POST" && path == "/api/next") {
        eng.next(false);
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
    } else if (method == "POST" && path == "/api/prev") {
        eng.prev();
        sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
    } else if (method == "POST" && path == "/api/volume") {
        try {
            auto jb = json::parse(body);
            eng.setVolume(jb.value("volume", 70));
            sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
        } catch (...) {
            sendResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", R"({"ok":false})");
        }
    } else if (method == "POST" && path == "/api/config") {
        try {
            auto jb = json::parse(body);
            Config c = eng.getConfig();
            if (jb.contains("enabled")) c.enabled = jb["enabled"].get<bool>();
            if (jb.contains("triggerMode")) c.triggerMode = jb["triggerMode"].get<int>();
            if (jb.contains("pauseOnExit")) c.pauseOnExit = jb["pauseOnExit"].get<bool>();
            if (jb.contains("playMode")) c.playMode = jb["playMode"].get<int>();
            if (jb.contains("quality")) c.quality = jb["quality"].get<int>();
            if (jb.contains("padMode")) c.padMode = jb["padMode"].get<int>();
            if (jb.contains("cardMode")) c.cardMode = jb["cardMode"].get<int>();
            if (jb.contains("cardPos")) c.cardPos = jb["cardPos"].get<int>();
            if (jb.contains("cardSize")) c.cardSize = jb["cardSize"].get<int>();
            eng.updateConfig(c);
            sendResponse(sock, 200, "OK", "application/json; charset=utf-8", R"({"ok":true})");
        } catch (...) {
            sendResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", R"({"ok":false})");
        }
    } else if (method == "GET" && path == "/api/cover") {
        Snapshot s = eng.getSnapshot();
        std::string data;
        if (!s.artPath.empty()) {
            HANDLE h = CreateFileW(wideFromUtf8(s.artPath).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                DWORD sz = GetFileSize(h, nullptr);
                if (sz > 0 && sz < (4u << 20)) {
                    data.resize(sz);
                    DWORD rd = 0;
                    if (ReadFile(h, &data[0], sz, &rd, nullptr)) data.resize(rd);
                    else data.clear();
                }
                CloseHandle(h);
            }
        }
        if (data.empty()) sendResponse(sock, 404, "Not Found", "text/plain", "no cover");
        else sendResponse(sock, 200, "OK", "image/png", data);
    } else {
        sendResponse(sock, 404, "Not Found", "text/plain; charset=utf-8", "Not Found");
    }

    closesocket(sock);
}

}  // namespace radio
