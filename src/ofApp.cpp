#include "ofApp.h"
#include <curl/curl.h>

// ---------- curl helpers ----------
static size_t writeToString(void *ptr, size_t size, size_t nmemb, void *userdata)
{
    auto *s = reinterpret_cast<std::string *>(userdata);
    s->append(reinterpret_cast<char *>(ptr), size * nmemb);
    return size * nmemb;
}

bool ofApp::httpGet(const std::string &url,
                    const std::string &apiKey,
                    const std::string &bearer,
                    const std::string &ifNoneMatch,
                    long &httpCode,
                    std::string &body,
                    std::string &outEtag)
{
    CURL *curl = curl_easy_init();
    if (!curl)
        return false;

    struct curl_slist *headers = nullptr;
    headers = curl_slist_append(headers, "Accept: application/json");
    if (!apiKey.empty())
        headers = curl_slist_append(headers, ("apikey: " + apiKey).c_str());
    if (!bearer.empty())
        headers = curl_slist_append(headers, ("Authorization: " + bearer).c_str());
    if (!ifNoneMatch.empty())
        headers = curl_slist_append(headers, ("If-None-Match: " + ifNoneMatch).c_str());

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

    CURLcode res = curl_easy_perform(curl);
    httpCode = 0;
    if (res == CURLE_OK)
    {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);

        // Capture ETag if present
        char *etag = nullptr;
        curl_easy_getinfo(curl, CURLINFO_PRIVATE, nullptr); // placeholder
        // libcurl doesn't expose headers directly; simpler approach:
        // redo with HEADERFUNCTION if you want strict ETag.
        // For brevity, we skip extracting ETag here; optional optimization.
    }

    if (headers)
        curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return (res == CURLE_OK);
}

bool ofApp::downloadSpriteIfNeeded(const std::string &url)
{
    // If sprite URL unchanged, we keep current sprite file (already cached by caller).
    // Simple download (no ETag for brevity). Add your own ETag cache if you want.
    CURL *curl = curl_easy_init();
    if (!curl)
        return false;
    ofFilePath::createEnclosingDirectory(spritePath);
    FILE *f = fopen(spritePath.c_str(), "wb");
    if (!f)
    {
        curl_easy_cleanup(curl);
        return false;
    }

    struct curl_slist *headers = nullptr;
    if (!apiKey.empty())
        headers = curl_slist_append(headers, ("apikey: " + apiKey).c_str());
    if (!bearer.empty())
        headers = curl_slist_append(headers, ("Authorization: " + bearer).c_str());

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, f);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    CURLcode res = curl_easy_perform(curl);

    if (headers)
        curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    fclose(f);

    return (res == CURLE_OK);
}

bool ofApp::loadSpriteFromFile(const std::string &path, const SpriteMeta &meta)
{
    ofImage img;
    if (!img.load(path))
        return false;
    sheet.tex = img.getTexture();
    sheet.tex.setTextureMinMagFilter(GL_NEAREST, GL_NEAREST);
    sheet.meta = meta;
    sheet.loaded = true;
    currentFrame = 0;
    timeAccum = 0;
    return true;
}

// ---------- minimal REST poll with tiny payload ----------
bool ofApp::fetchStateIfChanged()
{
    long code = 0;
    std::string body, etag;
    const std::string etagHdr = stateEtag.empty() ? "" : stateEtag;

    // GET version + sprite metadata only
    if (!httpGet(restUrl, apiKey, bearer, etagHdr, code, body, etag))
        return false;

    if (code == 304)
    {
        // Not modified; backoff up to max
        currentPollMs = std::min(maxPollMs, currentPollMs + 1000);
        return false;
    }

    if (code >= 200 && code < 300)
    {
        // Example response: [{"version":12,"sprite_url":"...","frame_w":64,...}]
        try
        {
            auto j = ofJson::parse(body);
            if (!j.is_array() || j.empty())
                return false;
            auto row = j[0];

            long version = row.value("version", -1L);
            if (version <= 0 || version == lastVersionSeen)
            {
                currentPollMs = std::min(maxPollMs, currentPollMs + 1000);
                return false;
            }

            SpriteMeta meta;
            meta.url = row.value("sprite_url", "");
            meta.frameW = row.value("frame_w", 64);
            meta.frameH = row.value("frame_h", 64);
            meta.frames = row.value("frames", 4);
            meta.fps = row.value("fps", 12.0f);

            if (meta.url.empty())
                return false;

            // Download new sprite
            if (!downloadSpriteIfNeeded(meta.url))
                return false;

            // Hot-reload sprite
            {
                std::lock_guard<std::mutex> lock(spriteMutex);
                if (!loadSpriteFromFile(spritePath, meta))
                    return false;
                lastVersionSeen = version;
                stateEtag.clear();          // optional: set to response ETag if you parse headers
                currentPollMs = basePollMs; // reset backoff on change
            }
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    // On network/server error, be gentle
    currentPollMs = std::min(maxPollMs, currentPollMs + 2000);
    return false;
}

// ---------- oF lifecycle ----------
void ofApp::setup()
{
    ofSetWindowTitle("Ollin Avatar");
    ofHideCursor();
    ofSetFrameRate(60);
    ofDisableAntiAliasing();
    ofBackground(0);

    // env vars
    if (const char *p = std::getenv("OLLIN_SUPABASE_REST_URL"))
        restUrl = p;
    if (const char *p = std::getenv("OLLIN_SUPABASE_API_KEY"))
        apiKey = p;
    if (const char *p = std::getenv("OLLIN_BEARER"))
        bearer = p;

    ofDirectory(cacheDir).create(true);
    // show something immediately
    SpriteMeta boot;
    boot.url = "local:fallback";
    loadSpriteFromFile(ofToDataPath("fallback.png"), boot);

    poller = std::thread(&ofApp::pollLoop, this);
}

void ofApp::update()
{
    if (!sheet.loaded)
        return;
    timeAccum += ofGetLastFrameTime();
    const float frameTime = 1.0f / std::max(1.0f, sheet.meta.fps);
    while (timeAccum >= frameTime)
    {
        timeAccum -= frameTime;
        currentFrame = (currentFrame + 1) % std::max(1, sheet.meta.frames);
    }
}

void ofApp::draw()
{
    if (!sheet.loaded)
        return;
    std::lock_guard<std::mutex> lock(spriteMutex);

    const int winW = ofGetWidth(), winH = ofGetHeight();
    float scale = std::floor(std::min(winW / float(sheet.meta.frameW),
                                      winH / float(sheet.meta.frameH)) *
                             0.8f);
    scale = std::max(1.0f, scale);

    int drawW = int(sheet.meta.frameW * scale);
    int drawH = int(sheet.meta.frameH * scale);
    int x = (winW - drawW) / 2;
    int y = (winH - drawH) / 2;

    const float texW = sheet.tex.getWidth();
    const float texH = sheet.tex.getHeight();
    float u0 = (currentFrame * sheet.meta.frameW) / texW;
    float v0 = 0.0f;
    float u1 = ((currentFrame + 1) * sheet.meta.frameW) / texW;
    float v1 = sheet.meta.frameH / texH;

    sheet.tex.bind();
    ofMesh m;
    m.setMode(OF_PRIMITIVE_TRIANGLE_STRIP);
    m.addVertex({float(x), float(y), 0});
    m.addTexCoord({u0 * texW, v0 * texH});
    m.addVertex({float(x + drawW), float(y), 0});
    m.addTexCoord({u1 * texW, v0 * texH});
    m.addVertex({float(x), float(y + drawH), 0});
    m.addTexCoord({u0 * texW, v1 * texH});
    m.addVertex({float(x + drawW), float(y + drawH), 0});
    m.addTexCoord({u1 * texW, v1 * texH});
    m.draw();
    sheet.tex.unbind();
}

void ofApp::exit()
{
    running = false;
    if (poller.joinable())
        poller.join();
}

void ofApp::pollLoop()
{
    // small startup jitter so many devices don't stampede at once
    ofSleepMillis(ofRandom(200, 800));
    while (running)
    {
        fetchStateIfChanged();
        // sleep with jitter to avoid lockstep polling if many devices
        const int jitter = (int)ofRandom(-250, 250);
        ofSleepMillis(std::max(500, currentPollMs + jitter));
    }
}
