#include "Leaderboard.hpp"
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

using namespace std;

// ---------------------------------------------------------------------------
// Sending one request in the background. startPost() sends it; takeReply() returns true once the
// answer is there, with an empty text if there was no connection.
// ---------------------------------------------------------------------------
#ifdef __EMSCRIPTEN__

#include <emscripten.h>

EM_JS_DEPS(leaderboard, "$UTF8ToString,$stringToUTF8");
EM_JS(void, js_post, (const char* host, const char* body), { Web.post(UTF8ToString(host), UTF8ToString(body)); });
EM_JS(int, js_take_reply, (char* out, int size), {
    if (Web.reply === null) return 0;
    stringToUTF8(Web.reply, out, size);
    Web.reply = null;
    return 1;
});

static void startPost(const string& host, const string& body) {
    js_post(host.c_str(), body.c_str());
}

static bool takeReply(string& text) {
    char buffer[1024];
    if (!js_take_reply(buffer, sizeof buffer)) return false;
    text = buffer;
    return true;
}

#else

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <atomic>
#include <memory>
#include <thread>
#pragma comment(lib, "winhttp.lib")

namespace {
    struct Reply {
        atomic<bool> done{ false };
        string text;
    };
    shared_ptr<Reply> pending;   // shared with the thread, which may outlive the game window

    string post(const string& host, const string& body) {
        string text;
        const wstring wideHost(host.begin(), host.end());
        HINTERNET session = WinHttpOpen(L"JellyDrift", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        if (session) WinHttpSetTimeouts(session, 8000, 8000, 8000, 8000);
        HINTERNET connection = session ? WinHttpConnect(session, wideHost.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
        HINTERNET request = connection ? WinHttpOpenRequest(connection, L"POST", L"/", nullptr, WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
        const DWORD size = static_cast<DWORD>(body.size());
        if (request
            && WinHttpSendRequest(request, L"Content-Type: text/plain", static_cast<DWORD>(-1),
                const_cast<char*>(body.data()), size, size, 0)
            && WinHttpReceiveResponse(request, nullptr)) {
            char buffer[1024];
            DWORD got = 0;
            while (text.size() < 4096 && WinHttpReadData(request, buffer, sizeof buffer, &got) && got > 0)
                text.append(buffer, got);
        }
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        if (session) WinHttpCloseHandle(session);
        return text;
    }
}

static void startPost(const string& host, const string& body) {
    auto reply = make_shared<Reply>();
    pending = reply;
    thread([reply, host, body]() {
        reply->text = post(host, body);
        reply->done = true;
    }).detach();
}

static bool takeReply(string& text) {
    if (!pending || !pending->done) return false;
    text = pending->text;
    pending.reset();
    return true;
}

#endif

// ---------------------------------------------------------------------------
// Leaderboard
// ---------------------------------------------------------------------------
namespace {
    const string HOST = "jelly-drift-leaderboard.gr33nops.workers.dev";
    const string FILE_PATH = "data/player.txt";
}

Leaderboard::Leaderboard()
    : waitingScore(0), waitingSeconds(0.0f), status(LOADING), rank(0), busy(false), again(false), sentScore(0) {
    load();
    if (id.size() != 32 || name.size() < MIN_NAME || name.size() > MAX_NAME) {
        random_device random;
        id.clear();
        for (int i = 0; i < 32; ++i) id += "0123456789abcdef"[random() % 16];
        name = "GUEST-" + to_string(1000 + random() % 9000);
        waitingScore = 0;
        waitingSeconds = 0.0f;
        save();
    }
    oldName = name;
}

void Leaderboard::update() {
    string reply;
    if (!busy || !takeReply(reply)) return;
    busy = false;
    handleReply(reply);
    if (again) send();
}

void Leaderboard::refresh() {
    status = LOADING;
    if (busy) again = true;
    else send();
}

void Leaderboard::submit(int score, float seconds) {
    if (score <= 0) return;
    if (score > waitingScore) {
        waitingScore = score;
        waitingSeconds = seconds;
        save();
    }
    refresh();
}

void Leaderboard::setName(const string& newName) {
    if (newName != name) {
        oldName = name;
        name = newName;
        save();
    }
    refresh();
}

void Leaderboard::send() {
    ostringstream body;
    body << "id=" << id << "&name=" << name << "&score=" << waitingScore << "&seconds=" << waitingSeconds;
    sentScore = waitingScore;
    busy = true;
    again = false;
    startPost(HOST, body.str());
}

void Leaderboard::handleReply(const string& reply) {
    istringstream in(reply);
    string word;
    in >> word;
    if (word == "OK") {
        in >> rank;
        places.clear();
        Place p;
        int me = 0;
        while (in >> p.rank >> p.score >> me >> p.name) {
            p.me = me == 1;
            places.push_back(p);
        }
        // a better run may have finished while this one was on its way
        if (waitingScore == sentScore) waitingScore = 0;
        if (!again) oldName = name;
        status = again ? LOADING : READY;
        save();
    }
    else if (word == "NAME") {
        if (again) return;               // about a name that has been changed since
        name = oldName;
        status = NAME_REFUSED;
        save();
    }
    else if (word == "SCORE") {
        if (waitingScore == sentScore) waitingScore = 0;   // it would be refused every time
        save();
        again = true;
    }
    else if (!again) status = OFFLINE;   // a waiting score is sent again next time
}

void Leaderboard::save() const {
    error_code ec;
    filesystem::create_directories("data", ec);
    ofstream file(FILE_PATH);
    if (file) file << id << ' ' << name << ' ' << waitingScore << ' ' << waitingSeconds;
}

void Leaderboard::load() {
    ifstream file(FILE_PATH);
    if (file) file >> id >> name >> waitingScore >> waitingSeconds;
}
