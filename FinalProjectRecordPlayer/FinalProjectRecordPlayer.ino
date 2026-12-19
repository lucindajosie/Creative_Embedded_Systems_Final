#include "TFT_eSPI.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Arduino_JSON.h>
#include "secrets.h"
#include <time.h>
#include <ESP32Servo.h>
#include "certificates.h"
#include <Adafruit_NeoPixel.h>
#include <TJpg_Decoder.h>
#include <stdlib.h>
#include <string.h>

String accessToken = "";
String refreshToken = REFRESH_TOKEN;

unsigned long tokenReceivedAt = 0;
unsigned long tokenLifetime = 0;

unsigned long lastFetch = 0;
unsigned long fetchInterval = 5000;

Servo tonearm;

const int SERVO_PIN = 27;

const int NEOPIXEL_PIN = 26;
const int NUM_PIXELS = 8;
const int LED_BRIGHTNESS = 25;

Adafruit_NeoPixel pixels(NUM_PIXELS, NEOPIXEL_PIN, NEO_GRB + NEO_KHZ800);

#ifndef ALBUM_ART_ROOT_CA
#define ALBUM_ART_ROOT_CA SPOTIFY_ROOT_CA
#endif

String cachedAlbumImage = "";
String lastImageAttempt = "";
unsigned long lastImageAttemptAt = 0;
uint32_t albumColor = 0;

void updateAlbumLights(JSONVar& song);
void turnLightsOff();

int startAngle = 110;
int endAngle = 75;

float targetAngle = startAngle;
float currentAngle = startAngle;

unsigned long lastServoUpdate = 0;

//FILL IN YOUR OWN WIFI NAME AND PASSWORD
const char* ssid = "";
const char* password = "";

int lastProgress = 0;
int songDuration = 0;
bool songPlaying = false;

unsigned long lastSongUpdate = 0;

TFT_eSPI tft = TFT_eSPI();

//converts colors to screen format
static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

//message format for error and status messages
void drawMessage(const char* line1, const String& line2) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(line1, tft.width() / 2, tft.height() / 2 - 10, 4);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString(line2, tft.width() / 2, tft.height() / 2 + 16, 2);
  tft.setTextDatum(TL_DATUM);
}

//puts text into screen format
int drawWrapped(String text, int x, int y, int maxWidth, int font, int maxLines) {
  int lineHeight = tft.fontHeight(font);
  int lines = 0;
  text.trim();
  while (text.length() > 0 && lines < maxLines) {
    int cut = text.length();
    while (cut > 1 && tft.textWidth(text.substring(0, cut), font) > maxWidth) {
      int space = text.lastIndexOf(' ', cut - 1);
      if (space > 0) cut = space;
      else cut--;
    }
    String line = text.substring(0, cut);
    String rest = text.substring(cut);
    rest.trim();

    if (lines == maxLines - 1 && rest.length() > 0) {
      line = text;
      while (line.length() > 1 && tft.textWidth(line + "...", font) > maxWidth) {
        line.remove(line.length() - 1);
      }
      line.trim();
      line += "...";
      rest = "";
    }

    tft.drawString(line, x, y, font);
    y += lineHeight;
    lines++;
    text = rest;
  }
  return y;
}

//formats the time into song
String formatTime(int milliseconds) {
  int totalSeconds = milliseconds / 1000;
  int minutes = totalSeconds / 60;
  int seconds = totalSeconds % 60;

  String time = String(minutes) + ":";

  if (seconds < 10) {
    time += "0";
  }

  time += String(seconds);

  return time;
}

//gets song info from spotify JSON
void drawSongCard(JSONVar& song) {
  String title = (const char*)song["item"]["name"];
  String artist = (const char*)song["item"]["artists"][0]["name"];
  String album = (const char*)song["item"]["album"]["name"];

  int progress = (int)song["progress_ms"];
  int duration = (int)song["item"]["duration_ms"];
  bool isPlaying = (bool)song["is_playing"];

  lastProgress = progress;
  songDuration = duration;
  songPlaying = isPlaying;
  lastSongUpdate = millis();

  float fraction = 0;
  if (duration > 0) {
    fraction = (float)progress / duration;
  }
  fraction = constrain(fraction, 0.0f, 1.0f);

  Serial.println("Song: " + title);
  Serial.println("Artist: " + artist);
  Serial.println("Album: " + album);
  Serial.println("Progress: " + String(fraction * 100) + "%");

  int W = tft.width();
  int H = tft.height();

  tft.fillScreen(TFT_BLACK);

  uint16_t spotifyGreen = rgb565(30, 215, 96);

  tft.setTextColor(spotifyGreen, TFT_BLACK);
  tft.drawString(isPlaying ? "NOW PLAYING" : "PAUSED", 8, 4, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  int y = drawWrapped(title, 8, 22, W - 16, 4, 2);

  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  y = drawWrapped(artist, 8, y + 2, W - 16, 2, 1);

  if (y + tft.fontHeight(2) + 2 <= H - 35) {
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    drawWrapped(album, 8, y + 2, W - 16, 2, 1);
  }

  int barWidth = W - 16;
  int filledWidth = fraction * barWidth;

  tft.fillRect(8, H - 30, barWidth, 6, TFT_DARKGREY);
  tft.fillRect(8, H - 30, filledWidth, 6, spotifyGreen);

  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString(formatTime(progress), 8, H - 19, 2);

  tft.setTextDatum(TR_DATUM);
  tft.drawString(formatTime(duration), W - 8, H - 19, 2);
  tft.setTextDatum(TL_DATUM);
}

//refreshes spotify
bool refreshAccessToken() {
  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }

  String url = "https://accounts.spotify.com/api/token";

  WiFiClientSecure client;
  client.setCACert(SPOTIFY_ROOT_CA);

  HTTPClient http;
  http.begin(client, url);

  http.setConnectTimeout(10000);
  http.setTimeout(10000);

  http.setAuthorization(CLIENT_ID, CLIENT_SECRET);

  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  String body = "grant_type=refresh_token";
  body += "&refresh_token=" + refreshToken;

  int httpResponseCode = http.POST(body);

  Serial.printf("Token request HTTP %d\n", httpResponseCode);

  if (httpResponseCode < 0) {
  Serial.println(http.errorToString(httpResponseCode));

  char errorBuffer[256];
  int error = client.lastError(errorBuffer, sizeof(errorBuffer));

  Serial.print("SSL error code: ");
  Serial.println(error);

  Serial.print("SSL error message: ");
  Serial.println(errorBuffer);
}

  if (httpResponseCode != 200) {
    drawMessage("Token error", "HTTP " + String(httpResponseCode));
    http.end();
    return false;
  }

  String response = http.getString();
  http.end();

  JSONVar token = JSON.parse(response);

  if (JSON.typeof(token["access_token"]) != "string") {
    drawMessage("Token error", "Invalid response");
    return false;
  }

  accessToken = (const char*)token["access_token"];

  if (JSON.typeof(token["refresh_token"]) == "string") {
    refreshToken = (const char*)token["refresh_token"];
  }

  tokenReceivedAt = millis();
  tokenLifetime = (unsigned long)(int)token["expires_in"] * 1000UL;

  Serial.println("Access token refreshed!");

  return true;
}

//requests spotify API
void fetchSong() {
  if (WiFi.status() != WL_CONNECTED) {
    drawMessage("No WiFi", "check the network");
    return;
  }

  String url = "https://api.spotify.com/v1/me/player/currently-playing";
  Serial.println("GET " + url);

  WiFiClientSecure client;
  client.setCACert(SPOTIFY_ROOT_CA);

  HTTPClient http;
  http.begin(client, url);

  http.setConnectTimeout(10000);
  http.setTimeout(10000);

  http.addHeader("Authorization", "Bearer " + accessToken);

  int httpResponseCode = http.GET();
  Serial.printf("HTTP %d\n", httpResponseCode);

  if (httpResponseCode == 204) {
    songPlaying = false;
    turnLightsOff();
    drawMessage("No song playing", "Open Spotify");
    http.end();
    return;
  }

  if (httpResponseCode == 401) {
    accessToken = "";
    drawMessage("Token expired", "Refresh token");
    http.end();
    return;
  }

  if (httpResponseCode != 200) {
  Serial.println("Request failed: " + String(httpResponseCode));
  http.end();
  return;
}

  String response = http.getString();
  http.end();

  Serial.println(response);

  JSONVar song = JSON.parse(response);

  if (JSON.typeof(song) == "undefined") {
    Serial.println("Parsing input failed!");
    drawMessage("Parse error", "Spotify");
    return;
  }

  if (JSON.typeof(song["item"]) != "object" || JSON.typeof(song["item"]["artists"]) != "array") {
    turnLightsOff();
    drawMessage("No track available", "Open Spotify");
    return;
  }

  drawSongCard(song);
  updateAlbumLights(song);
}

//initializes hardware (esp32, servo, neopixel strip), connects to wifi, synchronizes clock, connects to spotify
void setup() {
  Serial.begin(115200);

  pixels.begin();
  pixels.setBrightness(LED_BRIGHTNESS);
  turnLightsOff();

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

  tonearm.setPeriodHertz(50);
  tonearm.attach(SERVO_PIN, 1000, 2000);
  tonearm.write(startAngle);

  Serial.print("display dimensions: ");
  Serial.print(tft.width());
  Serial.print(" x ");
  Serial.println(tft.height());
  
drawMessage("Connecting...", ssid);

WiFi.mode(WIFI_STA);
WiFi.disconnect();
delay(1000);

Serial.println("Scanning WiFi networks...");
int n = WiFi.scanNetworks();

for (int i = 0; i < n; i++) {
  Serial.print(WiFi.SSID(i));
  Serial.print(" | Signal: ");
  Serial.println(WiFi.RSSI(i));
}

WiFi.scanDelete();

WiFi.begin(ssid, password);

while (WiFi.status() != WL_CONNECTED) {
  delay(1000);
  Serial.print("WiFi status: ");
  Serial.println(WiFi.status());
}


  Serial.println("Connected to WiFi");
  Serial.println(WiFi.localIP());


drawMessage("Syncing clock", "Please wait");

configTime(0, 0, "pool.ntp.org", "time.google.com", "time.nist.gov");

struct tm timeinfo;

while (!getLocalTime(&timeinfo, 10000)) {
  Serial.println("Waiting for time synchronization...");

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected!");
    WiFi.reconnect();
  }

  IPAddress ntpIP;

  if (WiFi.hostByName("time.google.com", ntpIP)) {
    Serial.print("Time server IP: ");
    Serial.println(ntpIP);
  } else {
    Serial.println("Time server DNS failed");
  }

  delay(1000);
}

Serial.print("Current ESP32 time: ");
Serial.println(&timeinfo, "%Y-%m-%d %H:%M:%S");


  drawMessage("Connecting...", "Spotify");

  if (refreshAccessToken()) {
    fetchSong();
  }

  lastFetch = millis();
}

//updates tonearm and gets spotify info
void loop() {
  updateTonearm();
  unsigned long now = millis();

  if (now - lastFetch >= fetchInterval) {
    lastFetch = now;

    if (accessToken == "" ||
        tokenLifetime <= 60000 ||
        now - tokenReceivedAt >= tokenLifetime - 60000) {

      if (!refreshAccessToken()) {
        return;
      }
    }

    fetchSong();
  }
}

//calculates servo angle based on song progress and moves tonearm to the angle
void updateTonearm() {
  unsigned long now = millis();

  if (songDuration <= 0) {
    return;
  }

  if (now - lastServoUpdate >= 30) {
    lastServoUpdate = now;

    unsigned long estimatedProgress = lastProgress;

    if (songPlaying) {
      estimatedProgress += now - lastSongUpdate;
    }

    float fraction = (float)estimatedProgress / songDuration;
    fraction = constrain(fraction, 0.0f, 1.0f);

    targetAngle = startAngle + fraction * (endAngle - startAngle);

    float difference = targetAngle - currentAngle;

    if (abs(difference) > 0.5) {
      currentAngle += difference * 0.1;
    } else {
      currentAngle = targetAngle;
    }

    tonearm.write(round(currentAngle));
  }
}

const size_t MAX_IMAGE_BYTES = 32768;

class AlbumImageBuffer : public Stream {
public:
  uint8_t* data;
  size_t length = 0;
  size_t capacity;

  //allocates memory for album cover
  explicit AlbumImageBuffer(size_t size) : capacity(size) {
    data = (uint8_t*)malloc(capacity);
  }

  ~AlbumImageBuffer() { free(data); }

  size_t write(uint8_t value) override {
    return write(&value, 1);
  }

  size_t write(const uint8_t* buffer, size_t size) override {
    if (!data || size > capacity - length) {
      setWriteError();
      return 0;
    }
    memcpy(data + length, buffer, size);
    length += size;
    return size;
  }

  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

uint32_t colorCount[64];
uint32_t redSum[64], greenSum[64], blueSum[64];
uint32_t totalRed, totalGreen, totalBlue, totalPixels, colorfulPixels;

//turns off the lights
void turnLightsOff() {
  pixels.clear();
  pixels.show();
}

//sets pixels to album color and sends to strip
void showAlbumColor(uint32_t color) {
  pixels.fill(color);
  pixels.show();
}

//groups pixels on color and brightness
bool collectAlbumColors(int16_t x, int16_t y, uint16_t w,
                        uint16_t h, uint16_t* bitmap) {
  for (uint32_t i = 0; i < (uint32_t)w * h; i++) {
    uint16_t p = bitmap[i];
    uint8_t r = ((p >> 11) & 31) * 255 / 31;
    uint8_t g = ((p >> 5) & 63) * 255 / 63;
    uint8_t b = (p & 31) * 255 / 31;

    totalRed += r;
    totalGreen += g;
    totalBlue += b;
    totalPixels++;

    int brightest = max(r, max(g, b));
    int darkest = min(r, min(g, b));

    if (brightest >= 45 && brightest - darkest >= 35) {
      int group = (r >> 6) * 16 + (g >> 6) * 4 + (b >> 6);
      colorCount[group]++;
      redSum[group] += r;
      greenSum[group] += g;
      blueSum[group] += b;
      colorfulPixels++;
    }
  }
  return true;
}

//downloads album cover and finds group with most colorful pixels
bool getAlbumColor(const String& imageURL, uint32_t& color) {
  if (!imageURL.startsWith("https://")) return false;

  WiFiClientSecure client;
  client.setCACert(ALBUM_ART_ROOT_CA);

  HTTPClient http;
  if (!http.begin(client, imageURL)) return false;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);

  int status = http.GET();
  if (status != 200) {
    Serial.printf("Album art HTTP %d\n", status);
    if (status < 0) {
      char errorBuffer[256];
      client.lastError(errorBuffer, sizeof(errorBuffer));
      Serial.println(errorBuffer);
    }
    http.end();
    return false;
  }

  int size = http.getSize();
  if (size == 0 || size > (int)MAX_IMAGE_BYTES) {
    Serial.println("Album image is empty or too large");
    http.end();
    return false;
  }

  AlbumImageBuffer image(size > 0 ? (size_t)size : MAX_IMAGE_BYTES);
  if (!image.data) {
    Serial.println("Not enough memory for album image");
    http.end();
    return false;
  }

  int received = http.writeToStream(&image);
  http.end();

  if (received <= 0 || (size_t)received != image.length ||
      (size > 0 && received != size)) {
    Serial.println("Album image download failed");
    return false;
  }


  memset(colorCount, 0, sizeof(colorCount));
  memset(redSum, 0, sizeof(redSum));
  memset(greenSum, 0, sizeof(greenSum));
  memset(blueSum, 0, sizeof(blueSum));
  totalRed = totalGreen = totalBlue = totalPixels = colorfulPixels = 0;

  TJpgDec.setJpgScale(1);
  TJpgDec.setSwapBytes(false);
  TJpgDec.setCallback(collectAlbumColors);

  if (TJpgDec.drawJpg(0, 0, image.data, image.length) != JDR_OK ||
      totalPixels == 0) {
    Serial.println("Could not decode album JPEG");
    return false;
  }

  int bestGroup = 0;
  for (int i = 1; i < 64; i++) {
    if (colorCount[i] > colorCount[bestGroup]) bestGroup = i;
  }

  uint8_t r, g, b;
  if (colorCount[bestGroup] > 0 && colorfulPixels * 20 >= totalPixels) {
    r = redSum[bestGroup] / colorCount[bestGroup];
    g = greenSum[bestGroup] / colorCount[bestGroup];
    b = blueSum[bestGroup] / colorCount[bestGroup];
  } else {
    r = totalRed / totalPixels;
    g = totalGreen / totalPixels;
    b = totalBlue / totalPixels;
  }

  color = pixels.Color(r, g, b);
  Serial.printf("Album color: R=%u G=%u B=%u\n", r, g, b);
  return true;
}

//controls when lights change color
void updateAlbumLights(JSONVar& song) {
  if (!songPlaying) {
    turnLightsOff();
    return;
  }

  JSONVar images = song["item"]["album"]["images"];
  if (JSON.typeof(images) != "array" || images.length() == 0) {
    turnLightsOff();
    return;
  }
  String imageURL = "";
  for (int i = images.length() - 1; i >= 0; i--) {
    if (JSON.typeof(images[i]["url"]) != "string") continue;
    imageURL = (const char*)images[i]["url"];
    if (imageURL != "") break;
  }

  if (imageURL == "") {
    turnLightsOff();
    return;
  }

  if (imageURL == cachedAlbumImage) {
    showAlbumColor(albumColor);
    return;
  }

  turnLightsOff();

  if (imageURL == lastImageAttempt &&
      millis() - lastImageAttemptAt < 30000UL) return;

  lastImageAttempt = imageURL;
  lastImageAttemptAt = millis();

  uint32_t newColor;
  if (getAlbumColor(imageURL, newColor)) {
    cachedAlbumImage = imageURL;
    albumColor = newColor;
    showAlbumColor(albumColor);
  }
}
