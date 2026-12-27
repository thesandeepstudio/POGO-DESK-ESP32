// Kathmandu weather from open-meteo.com (free, no key). Only the place is sent.
#pragma once

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

const char* WEATHER_PLACE = "Kathmandu";
const char* WEATHER_URL =
    "https://api.open-meteo.com/v1/forecast?latitude=27.72&longitude=85.32"
    "&current=temperature_2m,weather_code"
    "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset"
    "&timezone=Asia%2FKathmandu&forecast_days=4";

struct Weather {
  bool known;
  int now, code;
  int sunUp, sunDown;                // minutes after midnight, 0 = unknown
  int high[4], low[4], dayCode[4];   // today and the next 3 days
};

static Weather sWeather = {};
static volatile uint32_t sWeatherAt = 0;   // millis() of the last good answer
static portMUX_TYPE sWeatherMux = portMUX_INITIALIZER_UNLOCKED;

static Weather weatherNow() {
  portENTER_CRITICAL(&sWeatherMux);
  Weather w = sWeather;
  portEXIT_CRITICAL(&sWeatherMux);
  return w;
}

static const char* weatherWord(int code) {
  if (code <= 1) return "Sunny";
  if (code <= 3) return "Cloudy";
  if (code <= 48) return "Foggy";
  if (code <= 57) return "Drizzle";
  if (code == 61 || code == 80) return "Light rain";
  if (code <= 67) return "Rain";
  if (code <= 77) return "Snow";
  if (code <= 82) return "Heavy rain";
  if (code <= 86) return "Snow";
  return "Thunderstorm";
}
static bool weatherSunny(int code) { return code <= 1; }
static bool weatherWet(int code) { return code >= 51; }

static bool weatherFetch() {
  WiFiClientSecure client;
  client.setInsecure();          // public weather only
  client.setTimeout(10);
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(client, WEATHER_URL)) return false;
  int code = http.GET();
  String body = code == 200 ? http.getString() : String();
  http.end();
  JsonDocument doc;
  if (code != 200 || deserializeJson(doc, body)) { Serial.printf("Weather: %d\n", code); return false; }
  if (!doc["current"]["temperature_2m"].is<float>() || doc["daily"]["weather_code"].size() < 4) return false;
  Weather w = {};
  w.known = true;
  w.now = lroundf(doc["current"]["temperature_2m"].as<float>());
  w.code = doc["current"]["weather_code"];
  auto minutes = [](const char* s) {   // "2026-12-26T06:52"
    int h, m;
    return s && strlen(s) >= 16 && sscanf(s + 11, "%d:%d", &h, &m) == 2 ? h * 60 + m : 0;
  };
  w.sunUp = minutes(doc["daily"]["sunrise"][0]);
  w.sunDown = minutes(doc["daily"]["sunset"][0]);
  for (int i = 0; i < 4; i++) {
    w.high[i] = lroundf(doc["daily"]["temperature_2m_max"][i].as<float>());
    w.low[i] = lroundf(doc["daily"]["temperature_2m_min"][i].as<float>());
    w.dayCode[i] = doc["daily"]["weather_code"][i];
  }
  portENTER_CRITICAL(&sWeatherMux);
  sWeather = w;
  sWeatherAt = millis();
  portEXIT_CRITICAL(&sWeatherMux);
  return true;
}
