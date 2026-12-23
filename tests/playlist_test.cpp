// C++17: link with src/netease_api.cpp and winhttp; no network or account required.
#include "netease_api.h"
#include "nlohmann/json.hpp"
#include <cassert>
#include <iostream>

using nlohmann::json;
using radio::detail::parsePlaylist;

int main() {
    std::string name, err;
    std::vector<radio::Track> tracks;
    auto noFetch = [](const std::string&, std::string&) { assert(false); return false; };

    // Cloud tracks can have a valid title and cover but an explicit null album name.
    const char* cloud = R"({"code":200,"playlist":{"name":"test","trackIds":[{"id":1},{"id":2}],
        "tracks":[{"id":1,"name":"upload","pc":{},"al":{"name":null,"picUrl":"https://example.org/cover"}},
                  {"id":2,"name":"next"}]}})";
    assert(parsePlaylist(cloud, noFetch, name, tracks, err));
    assert(err.empty() && tracks.size() == 2 && tracks[1].id == 2);
    assert(tracks[0].id == 1 && tracks[0].title == "upload" && tracks[0].album.empty());
    assert(tracks[0].coverUrl == "https://example.org/cover");

    const char* mixed = R"({"code":200,"playlist":{"name":null,
        "trackIds":[null,{"id":1},{"id":2},{"id":3},{"id":1}],
        "tracks":[{"id":2,"name":"keep","al":{"name":null,"picUrl":null}},
                  {"id":2},{"id":9},{"id":10}]}})";
    auto reversed = [](const std::string& ids, std::string& body) {
        assert(json::parse(ids) == json::parse(R"([{"id":1},{"id":3}])"));
        body = R"({"songs":[{"id":3,"name":null},null,{"id":1,"name":"first"},{"id":2,"name":"wrong"}]})";
        return true;
    };
    assert(parsePlaylist(mixed, reversed, name, tracks, err));
    assert(err.empty() && tracks.size() == 4 && tracks[0].title == "first");
    assert(tracks[1].title == "keep" && tracks[2].id == 3 && tracks[3].title == "first");

    const char* unindexed = R"({"code":200,"playlist":{"tracks":[{"id":7},{"id":2},{"id":7}]}})";
    assert(parsePlaylist(unindexed, noFetch, name, tracks, err));
    assert(tracks.size() == 3 && tracks[0].id == 7 && tracks[1].id == 2 && tracks[2].id == 7);

    json input = {{"code",200}};
    for (int i = 1; i <= 201; ++i) input["playlist"]["trackIds"].push_back({{"id",i}});
    int calls = 0;
    auto damaged = [&](const std::string& ids, std::string& body) {
        auto batch = json::parse(ids);
        ++calls;
        assert(batch.size() == (calls == 3 ? 40 : 80));
        body = calls == 2 ? "broken private content" : json{{"songs",batch}}.dump();
        return true;
    };
    assert(parsePlaylist(input.dump(), damaged, name, tracks, err));
    assert(calls == 3 && tracks.size() == 120 && tracks[79].id == 80 && tracks[80].id == 161);
    assert(tracks.back().id == 200 && err.find("120/200") != std::string::npos);
    assert(err.find("private") == std::string::npos);

    assert(!parsePlaylist("bad response", noFetch, name, tracks, err));
    assert(tracks.empty() && err.find("JSON") != std::string::npos);
    assert(!parsePlaylist(R"({"code":403})", noFetch, name, tracks, err));
    assert(err.find("403") != std::string::npos);
    std::cout << "Playlist regression checks passed" << std::endl;
}
