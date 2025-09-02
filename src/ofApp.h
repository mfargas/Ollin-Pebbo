#pragma once
#include "ofMain.h"
#include <thread>
#include <atomic>
#include <mutex>
#include <string>
#include <optional>
#include "ofJson.h"

struct SpriteMeta
{
    std::string url;
    int frameW = 64;
    int frameH = 64;
    int frames = 4;
    float fps = 12.0f;
};

struct SpriteSheet
{
    ofTexture tex;
    SpriteMeta meta;
    bool loaded = false;
};

class ofApp : public ofBaseApp
{
public:
    void setup() override;
    void update() override;
    void draw() override;
    void exit() override;

private:
    // Networking
    bool fetchStateIfChanged();                          // GET avatar_state with ETag; return true if changed
    bool downloadSpriteIfNeeded(const std::string &url); // respects caching
    static bool httpGet(const std::string &url,
                        const std::string &apiKey,
                        const std::string &bearer,
                        const std::string &ifNoneMatch,
                        long &httpCode,
                        std::string &body,
                        std::string &outEtag);

    // Sprite
    bool loadSpriteFromFile(const std::string &path, const SpriteMeta &meta);

    // Background loop
    void pollLoop();

    // Animation
    SpriteSheet sheet;
    float timeAccum = 0.0f;
    int currentFrame = 0;

    // Sync
    std::thread poller;
    std::atomic<bool> running{true};
    std::mutex spriteMutex;

    // Config
    std::string restUrl; // REST endpoint with user_id & select=...
    std::string apiKey;  // Supabase anon key (required)
    std::string bearer;  // "Bearer <JWT>" (recommended)
    std::string cacheDir = "/home/pi/.ollin_cache";
    std::string spritePath = "/home/pi/.ollin_cache/sprite.png";

    // Caching tokens
    std::string stateEtag; // ETag for REST response
    long lastVersionSeen = -1;

    // Poll cadence
    int basePollMs = 2500; // ~2.5s
    int maxPollMs = 15000; // backoff cap
    int currentPollMs = basePollMs;
};
