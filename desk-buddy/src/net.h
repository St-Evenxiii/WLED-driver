#pragma once
// Wi-Fi, time, weather and the phone page. Runs in its own task so the face never stutters.
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "buddy.h"
#include "certs.h"
#include "config.h"
#include "icon.h"

namespace net {

using buddy::World;

struct Settings {
  String ssid, pass, owner, city;
  float lat = 0, lon = 0;
  bool hasPlace = false, fahrenheit = true, use12h = true, sound = true;
  int from = SLEEP_FROM, to = SLEEP_TO;
  long offset = 0;             // seconds from UTC
  bool hasOffset = false;
  bool anywhere = true;        // collect notes sent from outside the home
  String topic, lastId;        // the private link's secret part, and the last note collected
};

static Settings cfg;
static Preferences prefs;
static WebServer web(80);
static DNSServer dns;
static SemaphoreHandle_t lock_;
static World shared;           // guarded by lock_
static const int QUEUE = 5;
static char notes[QUEUE][161]; // notes waiting to be shown; guarded by lock_
static int waiting = 0;        // guarded by lock_
static volatile bool noteOnScreen = false;
static volatile bool askSetup = false, askSkip = false, soundOn = true;
static bool setupMode = false;
static String networks;        // <option> list for the setup page

static void load() {
  prefs.begin("buddy");
  cfg.ssid = prefs.getString("ssid", "");
  cfg.pass = prefs.getString("pass", "");
  cfg.owner = prefs.getString("owner", OWNER_NAME);
  cfg.city = prefs.getString("city", "");
  cfg.lat = prefs.getFloat("lat", 0);
  cfg.lon = prefs.getFloat("lon", 0);
  cfg.hasPlace = prefs.getBool("place", false);
  cfg.fahrenheit = prefs.getBool("f", true);
  cfg.use12h = prefs.getBool("h12", true);
  cfg.sound = prefs.getBool("sound", true);
  cfg.from = prefs.getInt("from", SLEEP_FROM);
  cfg.to = prefs.getInt("to", SLEEP_TO);
  cfg.offset = prefs.getLong("off", 0);
  cfg.hasOffset = prefs.getBool("hasoff", false);
  soundOn = cfg.sound;
  cfg.anywhere = prefs.getBool("any", true);
  cfg.topic = prefs.getString("topic", "");
  cfg.lastId = prefs.getString("last", "");
}

static void save() {
  prefs.putString("ssid", cfg.ssid);
  prefs.putString("pass", cfg.pass);
  prefs.putString("owner", cfg.owner);
  prefs.putString("city", cfg.city);
  prefs.putFloat("lat", cfg.lat);
  prefs.putFloat("lon", cfg.lon);
  prefs.putBool("place", cfg.hasPlace);
  prefs.putBool("f", cfg.fahrenheit);
  prefs.putBool("h12", cfg.use12h);
  prefs.putBool("sound", cfg.sound);
  prefs.putBool("any", cfg.anywhere);
  prefs.putInt("from", cfg.from);
  prefs.putInt("to", cfg.to);
  prefs.putLong("off", cfg.offset);
  prefs.putBool("hasoff", cfg.hasOffset);
  soundOn = cfg.sound;
}

// Makes a fresh private link. The old one stops working.
static void newTopic() {
  static const char LETTERS[] = "abcdefghjkmnpqrstuvwxyz23456789-_";   // the first 32 are used
  String t = "buddy-";
  for (int i = 0; i < 24; i++) t += LETTERS[esp_random() & 31];
  cfg.topic = t;
  cfg.lastId = "";
  prefs.putString("topic", cfg.topic);
  prefs.putString("last", "");
}

static bool addNote(const String& t) {
  xSemaphoreTake(lock_, portMAX_DELAY);
  bool ok = waiting < QUEUE;
  if (ok) strlcpy(notes[waiting++], t.c_str(), sizeof notes[0]);
  xSemaphoreGive(lock_);
  return ok;
}

static String esc(const String& s) {
  String o;
  for (char c : s) {
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else if (c == '\'') o += "&#39;";
    else o += c;
  }
  return o;
}

// The screen's fonts only have plain letters, so tidy up what phones type.
static String plain(const String& in, size_t max) {
  String s = in;
  s.replace("\u2019", "'"); s.replace("\u2018", "'");
  s.replace("\u201c", "\""); s.replace("\u201d", "\"");
  s.replace("\u2026", "..."); s.replace("\u2014", "-"); s.replace("\u2013", "-");
  s.replace("\u2764", "<3");
  String o;
  for (char c : s) {
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (c >= 32 && c < 127 && o.length() < max) o += c;
  }
  o.trim();
  return o;
}

static String hhmm(int m) {
  char s[8];
  snprintf(s, sizeof s, "%02d:%02d", m / 60, m % 60);
  return s;
}
static int minutesOf(const String& s, int other) {
  int h, m;
  return sscanf(s.c_str(), "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60 ? h * 60 + m : other;
}

// --- phone page ---
static const char HEAD[] PROGMEM = R"(<!DOCTYPE html><html lang=en><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>Desk buddy</title>
<link rel=icon href=/icon.png><link rel=apple-touch-icon href=/icon.png><link rel=manifest href=/app.json>
<meta name=apple-mobile-web-app-title content="Desk buddy"><meta name=theme-color content="#fff3dc"><style>
body{margin:0;background:#fff3dc;color:#10262f;font:18px/1.5 system-ui,sans-serif}
main{max-width:460px;margin:auto;padding:24px 20px 48px}h1{margin:0 0 4px;font-size:30px}
label{display:block;margin:18px 0 4px;font-weight:600}.c{font-weight:400}
input,select,textarea,button{box-sizing:border-box;width:100%;font:inherit;padding:12px;border:2px solid #10262f;border-radius:12px;background:#fff;color:#10262f}
input[type=checkbox]{width:22px;height:22px;vertical-align:-5px;margin-right:8px}
button{margin-top:18px;background:#10262f;color:#fff;font-weight:700}
.q{background:none;color:#10262f}
.r{display:flex;gap:12px}.r>*{flex:1}details{margin-top:32px}summary{font-weight:600;padding:8px 0}
</style><main>)";

static bool sameSite() {       // other websites must not be able to post to the buddy
  if (!web.hasHeader("Origin")) return true;
  String o = web.header("Origin");
  if (o == "http://" + web.hostHeader()) return true;
  web.send(403, "text/plain", "Please use the buddy's own page.");
  return false;
}

static void settingsForm(String& p) {
  p += F("<form method=post action=/save>");
  p += F("<label for=s>Wi-Fi network</label>");
  if (setupMode) {
    p += F("<select id=s name=ssid>");
    p += networks;
    p += F("</select><label for=o>Not in the list? Type its name</label><input id=o name=other maxlength=32>"
           "<label for=p>Wi-Fi password</label><input id=p name=pass type=password maxlength=63>");
  } else {
    p += "<p>" + esc(cfg.ssid) + "</p>";
  }
  p += "<label for=n>Your name</label><input id=n name=owner maxlength=14 value=\"" + esc(cfg.owner) + "\">";
  p += "<label for=c>Your city, for the weather</label><input id=c name=city maxlength=60 value=\"" + esc(cfg.city) + "\">";
  p += "<div class=r><div><label for=a>Bedtime</label><input id=a name=from type=time value=" + hhmm(cfg.from) + "></div>";
  p += "<div><label for=b>Wakes up</label><input id=b name=to type=time value=" + hhmm(cfg.to) + "></div></div>";
  auto box = [&](const char* n, bool on, const char* t) {
    p += String("<label class=c><input type=checkbox name=") + n + (on ? " checked>" : ">") + t + "</label>";
  };
  box("any", cfg.anywhere, "Get notes from anywhere");
  box("sound", cfg.sound, "Make sounds");
  box("f", cfg.fahrenheit, "Fahrenheit");
  box("h12", cfg.use12h, "12-hour clock");
  p += F("<input type=hidden name=off id=z><button>Save</button></form>"
         "<script>document.getElementById('z').value=-60*new Date().getTimezoneOffset()</script>");
}

static void pageHome() {
  String p = FPSTR(HEAD);
  if (setupMode) {
    p += F("<h1>Hello!</h1>Pick your Wi-Fi and I'll do the rest.");
    settingsForm(p);
    p += F("<details><summary>Update the software</summary><form method=post action=/update enctype=multipart/form-data>"
           "<label for=u>Choose the file desk-buddy-update.bin</label><input id=u name=file type=file required>"
           "<button>Update</button></form></details>");
  } else {
    if (web.hasArg("sent")) p += F("<p><b>Sent!</b></p>");
    if (web.hasArg("full")) p += F("<p><b>There are already a few notes waiting. Try again later.</b></p>");
    p += "<h1>Send " + esc(cfg.owner) + " a note</h1><form method=post action=/note>"
         "<label for=t>It pops up on the desk buddy</label>"
         "<textarea id=t name=text rows=4 maxlength=160 required></textarea><button>Send</button></form>"
         "<details><summary>Send notes from anywhere</summary>";
    if (cfg.anywhere) {
      String link = "https://ntfy.sh/" + cfg.topic;
      p += "<label for=l>Private link</label><input id=l readonly onclick=this.select() value=\"" + link + "\">"
           "<p>Save this link on your phone, or share it with someone you trust. Open it anywhere, type a note and "
           "send it. It arrives within a minute or so.</p><p><a href=\"" + link + "\">Open the link</a></p>"
           "<p>Anyone with the link can send and read recent notes, and they pass through the free service ntfy.sh, "
           "so keep secrets out of them.</p>"
           "<form method=post action=/newlink><button class=q>Make a new link and stop the old one</button></form>";
    } else {
      p += F("<p>This is off. You can turn it on in Settings.</p>");
    }
    p += F("</details><details><summary>Settings</summary>");
    settingsForm(p);
    p += F("<form method=post action=/setup><button class=q>Change Wi-Fi or update</button></form></details>"
           "<p class=c>Tip: use your browser's <b>Add to Home Screen</b> to keep this as an app.</p>");
  }
  web.send(200, "text/html", p);
}

static void postNote() {
  if (!sameSite()) return;
  String t = plain(web.arg("text"), 160);
  bool sent = !setupMode && t.length() && addNote(t);
  web.sendHeader("Location", sent ? "/?sent=1" : t.length() ? "/?full=1" : "/");
  web.send(303);
}

static void postNewLink() {
  if (!sameSite()) return;
  newTopic();
  web.sendHeader("Location", "/");
  web.send(303);
}

static void postSave() {
  if (!sameSite()) return;
  if (setupMode) {
    String s = web.arg("other");
    if (!s.length()) s = web.arg("ssid");
    String w = web.arg("pass");
    // A blank password for the network it already knows means "keep the one you have".
    if (s.length() && (s != cfg.ssid || w.length())) { cfg.ssid = s; cfg.pass = w; }
  }
  String o = plain(web.arg("owner"), 14);
  if (o.length()) cfg.owner = o;
  String city = web.arg("city").substring(0, 60);
  city.trim();
  if (city != cfg.city) { cfg.city = city; cfg.hasPlace = false; }
  cfg.from = minutesOf(web.arg("from"), cfg.from);
  cfg.to = minutesOf(web.arg("to"), cfg.to);
  cfg.anywhere = web.hasArg("any");
  cfg.sound = web.hasArg("sound");
  cfg.fahrenheit = web.hasArg("f");
  cfg.use12h = web.hasArg("h12");
  if (web.arg("off").length()) { cfg.offset = web.arg("off").toInt(); cfg.hasOffset = true; }
  save();
  String p = FPSTR(HEAD);
  p += F("<h1>All set!</h1><p>The buddy is waking up again. You can close this page.</p>");
  web.send(200, "text/html", p);
  delay(1500);
  ESP.restart();
}

// Moves to the buddy's own Wi-Fi, whose password is only on its screen.
static void postSetup() {
  if (!sameSite()) return;
  String p = FPSTR(HEAD);
  p += F("<h1>Look at the buddy</h1><p>Scan the code on its screen to carry on. "
         "To go back without changing anything, tap Skip for now.</p>");
  web.send(200, "text/html", p);
  delay(500);
  askSetup = true;
}

// Software update from the phone. Only while on the buddy's own Wi-Fi, so only
// someone who can see its screen can do it. A failed update leaves the old software in place.
static bool updating = false, updated = false;
static void receiveUpdate() {
  HTTPUpload& f = web.upload();
  if (f.status == UPLOAD_FILE_START) {
    bool own = !web.hasHeader("Origin") || web.header("Origin") == "http://" + web.hostHeader();
    updated = false;
    updating = setupMode && own && Update.begin(UPDATE_SIZE_UNKNOWN);
  } else if (f.status == UPLOAD_FILE_WRITE) {
    if (updating && Update.write(f.buf, f.currentSize) != f.currentSize) { Update.abort(); updating = false; }
  } else if (f.status == UPLOAD_FILE_END) {
    updated = updating && Update.end(true);
    updating = false;
  } else if (updating) {
    Update.abort();
    updating = false;
  }
}
static void postUpdate() {
  if (!sameSite()) return;
  String p = FPSTR(HEAD);
  p += updated ? F("<h1>Updated!</h1><p>The buddy is starting again.</p>")
               : F("<h1>That didn't work</h1><p>Nothing was changed. Check that you chose desk-buddy-update.bin, "
                   "then <a href=/>try again</a>.</p>");
  web.send(200, "text/html", p);
  if (!updated) return;
  delay(1500);
  ESP.restart();
}

static void startWeb() {
  static bool ready = false;
  if (ready) return;
  ready = true;
  static const char* keep[] = {"Origin"};
  web.collectHeaders(keep, 1);
  web.on("/", HTTP_GET, pageHome);
  web.on("/note", HTTP_POST, postNote);
  web.on("/save", HTTP_POST, postSave);
  web.on("/newlink", HTTP_POST, postNewLink);
  web.on("/setup", HTTP_POST, postSetup);
  web.on("/update", HTTP_POST, postUpdate, receiveUpdate);
  web.on("/icon.png", HTTP_GET, [] { web.send_P(200, "image/png", (const char*)ICON, sizeof ICON); });
  web.on("/app.json", HTTP_GET, [] {
    web.send(200, "application/manifest+json",
             F("{\"name\":\"Desk buddy\",\"start_url\":\"/\",\"display\":\"standalone\",\"background_color\":\"#fff3dc\","
               "\"theme_color\":\"#fff3dc\",\"icons\":[{\"src\":\"/icon.png\",\"sizes\":\"180x180\",\"type\":\"image/png\"}]}"));
  });
  web.onNotFound([] {          // makes phones open the setup page by themselves
    if (setupMode) {
      web.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
      web.send(302);
    } else web.send(404, "text/plain", "Not here");
  });
  web.begin();
}

static void startSetup() {
  setupMode = true;
  WiFi.disconnect();
  WiFi.mode(WIFI_AP_STA);
  int n = WiFi.scanNetworks();
  networks = "";
  for (int i = 0; i < n && i < 20; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    String opt = String(s == cfg.ssid ? "<option selected>" : "<option>") + esc(s) + "</option>";
    if (networks.indexOf(opt) < 0) networks += opt;
  }
  WiFi.scanDelete();
  char pass[16];
  snprintf(pass, sizeof pass, "%08u", (unsigned)(esp_random() % 100000000u));
  WiFi.softAP("Buddy-setup", pass);
  dns.start(53, "*", WiFi.softAPIP());
  startWeb();
  xSemaphoreTake(lock_, portMAX_DELAY);
  strlcpy(shared.apName, "Buddy-setup", sizeof shared.apName);
  strlcpy(shared.apPass, pass, sizeof shared.apPass);
  shared.net = World::SETUP;
  xSemaphoreGive(lock_);
}

static void stopSetup() {
  setupMode = false;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  if (cfg.ssid.length()) WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str());
}

// --- weather, from open-meteo.com (free, no account) ---
static bool getJson(const String& url, JsonDocument& doc) {
  HTTPClient http;
  http.setConnectTimeout(6000);
  http.setTimeout(6000);
  http.useHTTP10(true);        // lets the JSON be read straight from the stream
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(url)) return false;
  bool ok = http.GET() == 200 && !deserializeJson(doc, http.getStream());
  http.end();
  return ok;
}

static String urlEncode(const String& s) {
  String o;
  char h[4];
  for (uint8_t c : s) {
    if (isalnum(c)) o += (char)c;
    else { snprintf(h, sizeof h, "%%%02X", c); o += h; }
  }
  return o;
}

static bool fetchWeather() {
  if (!cfg.city.length()) return true;
  JsonDocument doc;
  if (!cfg.hasPlace) {
    // The search wants the city alone, so drop anything after a comma.
    String name = cfg.city.substring(0, cfg.city.indexOf(',') < 0 ? cfg.city.length() : cfg.city.indexOf(','));
    if (!getJson("http://geocoding-api.open-meteo.com/v1/search?count=1&name=" + urlEncode(name), doc)) return false;
    if (doc["results"][0]["latitude"].isNull()) return true;   // unknown city: nothing to retry
    cfg.lat = doc["results"][0]["latitude"];
    cfg.lon = doc["results"][0]["longitude"];
    cfg.hasPlace = true;
    save();
    doc.clear();
  }
  String u = "http://api.open-meteo.com/v1/forecast?timezone=auto&current=temperature_2m,weather_code&latitude=" +
             String(cfg.lat, 3) + "&longitude=" + String(cfg.lon, 3);
  if (cfg.fahrenheit) u += "&temperature_unit=fahrenheit";
  if (!getJson(u, doc) || doc["current"]["temperature_2m"].isNull()) return false;
  long off = doc["utc_offset_seconds"] | cfg.offset;
  if (off != cfg.offset || !cfg.hasOffset) { cfg.offset = off; cfg.hasOffset = true; save(); }  // follows daylight saving
  xSemaphoreTake(lock_, portMAX_DELAY);
  shared.temp = lroundf(doc["current"]["temperature_2m"].as<float>());
  shared.weatherCode = doc["current"]["weather_code"] | 0;
  shared.unit = cfg.fahrenheit ? 'F' : 'C';
  shared.hasWeather = true;
  xSemaphoreGive(lock_);
  return true;
}

// --- notes from anywhere, through ntfy.sh (free, no account) ---
// Collects at most one note, the oldest not yet seen. Returns seconds until the next look.
static int fetchNote() {
  WiFiClientSecure tls;
  tls.setCACert(NTFY_ROOTS);
  tls.setHandshakeTimeout(8);
  HTTPClient http;
  http.setConnectTimeout(6000);
  http.setTimeout(6000);
  http.useHTTP10(true);
  String since = cfg.lastId.length() ? cfg.lastId : String("all");
  if (!http.begin(tls, "https://ntfy.sh/" + cfg.topic + "/json?poll=1&since=" + since)) return 60;
  int code = http.GET();
  int next = code == 429 ? 900 : code == 200 ? 60 : 120;   // back off when asked to
  if (code == 200) {
    JsonDocument doc;          // one message per line; this reads just the first
    if (!deserializeJson(doc, http.getStream())) {
      String id = doc["id"] | "", event = doc["event"] | "";
      if (id.length() && event == "message") {
        String t = plain(String(doc["message"] | ""), 160);
        if (!t.length() || addNote(t)) {
          cfg.lastId = id;
          prefs.putString("last", id);
          next = 3;            // there may be more
        }
      }
    }
  }
  http.end();
  return next;
}

static void updateClock(World::Net state) {
  time_t t = time(nullptr);
  bool ok = t > 1700000000 && cfg.hasOffset;
  struct tm tm;
  t += cfg.offset;
  gmtime_r(&t, &tm);
  xSemaphoreTake(lock_, portMAX_DELAY);
  shared.net = state;
  shared.minutes = ok ? tm.tm_hour * 60 + tm.tm_min : -1;
  if (ok) strftime(shared.date, sizeof shared.date, "%A %d %b", &tm);
  xSemaphoreGive(lock_);
}

static void task(void*) {
  WiFi.persistent(false);
  WiFi.setHostname("buddy");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (!cfg.topic.length()) newTopic();   // after Wi-Fi starts: the chip needs its radio on for good random numbers
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  uint32_t startedAt = millis(), nextWeather = 0, nextNote = 0;
  bool wasOnline = false;
  if (cfg.ssid.length()) WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str());
  else if (!prefs.getBool("skipped", false)) startSetup();

  for (;;) {
    if (askSetup) { askSetup = false; if (!setupMode) startSetup(); }
    if (askSkip) {
      askSkip = false;
      if (setupMode) { prefs.putBool("skipped", true); stopSetup(); startedAt = millis(); }
    }
    if (setupMode) dns.processNextRequest();
    if (setupMode || wasOnline) web.handleClient();

    if (!setupMode) {
      bool on = WiFi.status() == WL_CONNECTED;
      if (on && !wasOnline) {
        wasOnline = true;
        MDNS.begin("buddy");
        startWeb();
        nextWeather = nextNote = millis();
        xSemaphoreTake(lock_, portMAX_DELAY);
        strlcpy(shared.address, WiFi.localIP().toString().c_str(), sizeof shared.address);
        xSemaphoreGive(lock_);
      }
      if (!on && wasOnline) { wasOnline = false; MDNS.end(); startedAt = millis(); }
      if (on && (int32_t)(millis() - nextWeather) >= 0)
        nextWeather = millis() + (fetchWeather() ? 20 : 1) * 60000UL;
      if (on && cfg.anywhere && !waiting && !noteOnScreen && (int32_t)(millis() - nextNote) >= 0)
        nextNote = millis() + fetchNote() * 1000UL;
      bool trying = cfg.ssid.length() && millis() - startedAt < 30000;
      updateClock(on ? World::ONLINE : trying ? World::CONNECTING : World::OFFLINE);
    }
    delay(10);
  }
}

static void begin() {
  lock_ = xSemaphoreCreateMutex();
  load();
  strlcpy(shared.owner, cfg.owner.c_str(), sizeof shared.owner);
  shared.use12h = cfg.use12h;
  shared.sleepFrom = cfg.from;
  shared.sleepTo = cfg.to;
  xTaskCreatePinnedToCore(task, "net", 10240, nullptr, 1, nullptr, 0);
}

// Copies the latest news to the buddy. Called from the drawing loop.
static void sync(buddy::Buddy& b, uint32_t now) {
  char n[161] = "";
  xSemaphoreTake(lock_, portMAX_DELAY);
  b.world = shared;
  if (waiting && !b.showingNote()) {        // one at a time
    memcpy(n, notes[0], sizeof n);
    waiting--;
    memmove(notes[0], notes[1], sizeof notes[0] * (QUEUE - 1));
  }
  xSemaphoreGive(lock_);
  if (n[0]) b.showNote(n, now);
  noteOnScreen = b.showingNote();
  if (b.wantSetup) { b.wantSetup = false; askSetup = true; }
  if (b.wantSkipSetup) { b.wantSkipSetup = false; askSkip = true; }
}

}  // namespace net
