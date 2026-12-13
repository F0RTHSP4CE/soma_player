#include "HttpAudioSource.h"

#include <WiFi.h>
#include <esp_netif.h>
#include <algorithm>

#ifdef SOMAPLAYER_USB_WIFI
#include "player/WifiConsole.h"
#endif

namespace {
Print &httpLog() {
#ifdef SOMAPLAYER_USB_WIFI
  return player::wifiLog();
#else
  return Serial;
#endif
}

bool usePublicDns() {
  auto *station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (!station) {
    httpLog().println("[DNS] Wi-Fi station interface is unavailable.");
    return false;
  }
  const IPAddress servers[] = {IPAddress(1, 1, 1, 1), IPAddress(8, 8, 8, 8)};
  const esp_netif_dns_type_t slots[] = {ESP_NETIF_DNS_MAIN, ESP_NETIF_DNS_BACKUP};
  for (size_t i = 0; i < 2; ++i) {
    esp_netif_dns_info_t dns = {};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4.addr = static_cast<uint32_t>(servers[i]);
    const esp_err_t result = esp_netif_set_dns_info(station, slots[i], &dns);
    if (result != ESP_OK) {
      httpLog().printf("[DNS] Cannot set resolver %s: %s\r\n", servers[i].toString().c_str(),
                    esp_err_to_name(result));
      return false;
    }
  }
  // Only change resolvers. WiFi.config() would also reconfigure the IP/DHCP state.
  httpLog().printf("[DNS] Using public resolvers %s / %s; DHCP IP=%s, gateway=%s\r\n",
                WiFi.dnsIP(0).toString().c_str(), WiFi.dnsIP(1).toString().c_str(),
                WiFi.localIP().toString().c_str(), WiFi.gatewayIP().toString().c_str());
  return true;
}

bool resolveHost(const String &host, IPAddress &resolved) {
  httpLog().printf("[DNS] Resolving %s; DNS=%s / %s, gateway=%s\r\n", host.c_str(),
                WiFi.dnsIP(0).toString().c_str(), WiFi.dnsIP(1).toString().c_str(),
                WiFi.gatewayIP().toString().c_str());
  if (WiFi.hostByName(host.c_str(), resolved) == 1) return true;
  if (WiFi.status() != WL_CONNECTED) {
    httpLog().println("[DNS] Wi-Fi disconnected during lookup.");
    return false;
  }
  if (WiFi.dnsIP(0) != IPAddress(1, 1, 1, 1) || WiFi.dnsIP(1) != IPAddress(8, 8, 8, 8)) {
    httpLog().println("[DNS] DHCP resolver lookup failed; retrying with public DNS.");
    if (!usePublicDns()) return false;
    if (WiFi.hostByName(host.c_str(), resolved) == 1) return true;
  }
  httpLog().println("[DNS] Public DNS lookup failed too. Check internet access / DNS filtering, or test another Wi-Fi network.");
  return false;
}
}  // namespace

bool HttpAudioSource::open(const char *url) {
  close();
  position_ = 0;
  icy_.reset();
  const String address(url);
  if (!address.startsWith("http://")) {
    httpLog().println("[HTTP] This POC source requires a plain http:// stream URL.");
    return false;
  }
  const int pathStart = address.indexOf('/', 7);
  const String host = address.substring(7, pathStart < 0 ? address.length() : pathStart);
  IPAddress resolved;
  if (!resolveHost(host, resolved)) return false;
  httpLog().printf("[DNS] %s -> %s\r\n", host.c_str(), resolved.toString().c_str());

  if (!http_.begin(client_, url)) {
    httpLog().println("[HTTP] Could not initialize HTTPClient.");
    return false;
  }
  // HTTP/1.0 requests an unchunked response for the raw audio reader.
  http_.useHTTP10(true);
  http_.setReuse(false);
  http_.setConnectTimeout(8000);
  http_.setTimeout(10000);
  http_.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http_.setRedirectLimit(3);
  http_.setUserAgent("SomaPlayer/0.1");
  http_.addHeader("Icy-MetaData", "1");
  const char *headers[] = {"Content-Type", "Location", "Transfer-Encoding", "icy-metaint"};
  http_.collectHeaders(headers, 4);

  const uint32_t requestStartedAt = millis();
  const int result = http_.GET();
  if (result < 0) {
    httpLog().printf("[HTTP] GET failed: %d (%s), elapsed=%u ms, Wi-Fi status=%d, RSSI=%d dBm\r\n",
                  result, HTTPClient::errorToString(result).c_str(),
                  millis() - requestStartedAt, static_cast<int>(WiFi.status()), WiFi.RSSI());
    if (http_.getLocation().length()) {
      httpLog().printf("[HTTP] Last redirect: %s\r\n", http_.getLocation().c_str());
    }
    close();
    return false;
  }
  httpLog().printf("[HTTP] Status=%d, Content-Type=%s, Location=%s\r\n", result,
                http_.header("Content-Type").c_str(), http_.getLocation().c_str());
  if (result != HTTP_CODE_OK) {
    httpLog().println("[HTTP] Expected 200. Check for a redirect, captive portal, or relay rejection.");
    close();
    return false;
  }
  const String type = http_.header("Content-Type");
  if (!type.startsWith("audio/mpeg") && !type.startsWith("application/octet-stream")) {
    httpLog().println("[HTTP] Response is not MP3 audio; refusing to pass it to the decoder.");
    close();
    return false;
  }
  // The MP3 decoder needs the audio bytes, not chunk framing or ICY blocks.
  if (http_.header("Transfer-Encoding").length()) {
    httpLog().println("[HTTP] Unsupported chunked framing in the response.");
    close();
    return false;
  }
  const String interval = http_.header("icy-metaint");
  uint32_t metadataInterval = 0;
  for (size_t i = 0; i < interval.length(); ++i) {
    if (interval[i] < '0' || interval[i] > '9' || metadataInterval > (16777216U - unsigned(interval[i] - '0')) / 10) {
      httpLog().println("[HTTP] Invalid ICY metadata interval."); close(); return false;
    }
    metadataInterval = metadataInterval * 10 + unsigned(interval[i] - '0');
  }
  if (interval.length() && !metadataInterval) { close(); return false; }
  icy_.reset(metadataInterval);
  if (metadataInterval) httpLog().printf("[ICY] Metadata every %u audio bytes.\r\n", metadataInterval);
  opened_ = true;
  return true;
}

bool HttpAudioSource::close() {
  opened_ = false;
  http_.end();
  client_.stop();
  return true;
}

bool HttpAudioSource::isOpen() {
  return opened_ && (client_.available() > 0 || client_.connected());
}

uint32_t HttpAudioSource::read(void *data, uint32_t length) {
  return readAudio(data, length, true);
}

uint32_t HttpAudioSource::readNonBlock(void *data, uint32_t length) {
  return readAudio(data, length, false);
}

uint32_t HttpAudioSource::readAudio(void *data, uint32_t length, bool blocking) {
  if (!opened_ || !data || !length) return 0;
  const uint32_t startedAt = millis();
  size_t metadataBudget = 8192;
  for (;;) {
    while (blocking && !client_.available() && client_.connected()) {
      if (millis() - startedAt >= 10000) {
        httpLog().println("[HTTP] Timed out waiting for audio bytes.");
        close();
        return 0;
      }
      delay(1);
    }
    const int available = client_.available();
    if (available <= 0) {
      if (!client_.connected()) {
        httpLog().println("[HTTP] Audio connection closed by peer.");
        close();
      }
      return 0;
    }
    const uint32_t needed = icy_.metadataNeeded();
    if (needed) {
      if (!metadataBudget) return 0;
      uint8_t metadata[256];
      const size_t count = std::min(size_t(available), std::min(size_t(needed), std::min(sizeof(metadata), metadataBudget)));
      const int received = client_.read(metadata, count);
      if (received <= 0) return 0;
      metadataBudget -= received;
      if (icy_.metadataRead(metadata, received) && callback_) {
        const char *title = icy_.title();
        if (title) callback_(context_, icy_.position(), title);
      }
      continue;
    }
    const size_t count = icy_.audioLimit(std::min(static_cast<uint32_t>(available), length));
    const int received = client_.read(static_cast<uint8_t *>(data), count);
    if (received <= 0) return 0;
    position_ += received;
    icy_.audioRead(received);
    return received;
  }
}
