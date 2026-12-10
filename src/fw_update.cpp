#include "fw_update.h"

#if defined(ENABLE_OTA_AUTO)

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <cstdlib>
#include <cstring>
#include <cstdio>

#include "config.h"
#include "fw_release.h"
#include "cloud_tls.h"

namespace {

FwUpdateInfo info;
volatile bool checkRequested = false;
volatile bool checkRunning   = false;
uint32_t lastAttemptMs = 0;
bool everAttempted = false;

// Boot-time quiet period: an OTA started by hand right after power-on must not
// race a release check for the same TLS stack and heap.
constexpr uint32_t kBootDelayMs = 120000;

constexpr const char* kLatestUrl =
    "https://github.com/" FW_REPO_OWNER "/" FW_REPO_NAME "/releases/latest";

struct Ver { int major, minor, patch; };

// "V0.1", "v1.2.3", "0.4.2-beta" all reduce to the same triple. A tag that does
// not start with a digit is treated as 0.0.0, so a malformed release can never
// look newer than the running build and trigger a pointless download.
Ver parseVer(const char* s) {
  Ver v{0, 0, 0};
  if (!s) return v;
  while (*s == 'v' || *s == 'V' || *s == ' ') ++s;
  if (*s < '0' || *s > '9') return v;
  v.major = atoi(s);
  while (*s >= '0' && *s <= '9') ++s;
  if (*s == '.') { ++s; v.minor = atoi(s); while (*s >= '0' && *s <= '9') ++s; }
  if (*s == '.') { ++s; v.patch = atoi(s); }
  return v;
}

bool isNewer(const Ver& a, const Ver& b) {
  if (a.major != b.major) return a.major > b.major;
  if (a.minor != b.minor) return a.minor > b.minor;
  return a.patch > b.patch;
}

// The public "latest release" URL answers 302 -> /releases/tag/<tag>. Reading
// that one header costs a few hundred bytes instead of the multi-KB asset JSON
// api.github.com would return, and it is not subject to the per-IP API quota.
// Returns the tag, or leaves `err` set.
bool fetchLatestTag(char* tag, size_t cap, char* err, size_t errCap) {
  tag[0] = 0;
  err[0] = 0;
  for (int attempt = 0; attempt < 2; ++attempt) {
    WiFiClientSecure client;
    if (attempt == 0) configureCloudTrust(client);  // Mozilla bundle, if present
    else client.setInsecure();                      // read-only public metadata

    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(8000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    const char* keys[] = {"Location"};
    http.collectHeaders(keys, 1);

    if (!http.begin(client, kLatestUrl)) {
      snprintf(err, errCap, "begin failed");
      continue;
    }
    const int code = http.GET();
    if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
      String loc = http.header("Location");
      const int at = loc.lastIndexOf("/releases/tag/");
      if (at >= 0) {
        String t = loc.substring(at + 14);
        const int cut = t.indexOf('?');
        if (cut >= 0) t = t.substring(0, cut);
        if (t.length() > 0 && (size_t)t.length() < cap) {
          snprintf(tag, cap, "%s", t.c_str());
          http.end();
          return true;
        }
      }
      snprintf(err, errCap, "no tag in redirect");
    } else if (code == 404) {
      // Repository or release missing: a definitive answer, not a transport
      // failure, so the second attempt would only repeat it.
      snprintf(err, errCap, "no release yet");
      http.end();
      return false;
    } else {
      snprintf(err, errCap, "HTTP %d", code);
    }
    http.end();
  }
  return false;
}

void checkTask(void*) {
  char tag[24], err[48];
  const bool ok = fetchLatestTag(tag, sizeof tag, err, sizeof err);

  info.checked = true;
  info.failed  = !ok;
  info.checkedAtMs = millis();
  if (ok) {
    snprintf(info.latest, sizeof info.latest, "%s", tag);
    info.available = isNewer(parseVer(tag), parseVer(FW_VERSION));
    // The release contract fixes the asset name, so the download URL can be
    // built without listing the release's assets first.
    snprintf(info.url, sizeof info.url,
             "https://github.com/" FW_REPO_OWNER "/" FW_REPO_NAME
             "/releases/download/%s/" FW_ASSET_PREFIX "-%s-%s-ota.bin",
             tag, BOARD_VARIANT, tag);
    snprintf(info.detail, sizeof info.detail, "ok");
    Serial.printf("FW update: latest=%s current=%s%s\n", info.latest, FW_VERSION,
                  info.available ? " (update available)" : "");
  } else {
    info.available = false;
    info.latest[0] = 0;
    info.url[0] = 0;
    snprintf(info.detail, sizeof info.detail, "%s", err);
    Serial.printf("FW update: check failed (%s)\n", err);
  }

  lastAttemptMs = millis();
  everAttempted = true;
  checkRequested = false;
  checkRunning = false;
  vTaskDelete(nullptr);
}

}  // namespace

void fwUpdateTick(bool linkUp) {
  if (checkRunning || !linkUp) return;
  const bool due = checkRequested ||
                   !everAttempted ||
                   (millis() - lastAttemptMs >= FW_UPDATE_INTERVAL_MS);
  if (!due) return;
  if (!everAttempted && millis() < kBootDelayMs) return;

  checkRunning = true;
  // TLS + JSON-free redirect parsing still needs room for the mbedTLS context;
  // 10 KB is what the cloud MQTT client uses on the same chips.
  if (xTaskCreatePinnedToCore(checkTask, "fwUpdate", 10240, nullptr, 1, nullptr, 1) != pdPASS) {
    checkRunning = false;
  }
}

void fwUpdateRequestCheck() {
  checkRequested = true;
  lastAttemptMs = 0;  // let the next tick run immediately
}

bool fwUpdateBusy() { return checkRunning; }

const FwUpdateInfo& fwUpdateInfo() { return info; }

#endif  // ENABLE_OTA_AUTO
