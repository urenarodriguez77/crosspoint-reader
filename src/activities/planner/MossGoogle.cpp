#include "MossGoogle.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <SecureHttpClient.h>

#include <cstring>
#include <vector>

#include "MossGoogleRoots.h"
#include "util/PluginHttp.h"

namespace mossgoogle {
namespace {
constexpr const char* SYNC_DIR = "/moss/.sync";
constexpr const char* TOKEN_PATH = "/moss/.sync/google-token.json";
constexpr const char* STATE_PATH = "/moss/.sync/drive-state.txt";
constexpr const char* DEVICE_URL = "https://oauth2.googleapis.com/device/code";
constexpr const char* TOKEN_URL = "https://oauth2.googleapis.com/token";
constexpr const char* FILES_URL = "https://www.googleapis.com/drive/v3/files";
constexpr const char* UPLOAD_URL = "https://www.googleapis.com/upload/drive/v3/files";
constexpr const char* SCOPE = "https://www.googleapis.com/auth/drive.file";
constexpr const char* FOLDER_MIME = "application/vnd.google-apps.folder";
constexpr const char* ROOT_NAME = "Moss sync";
constexpr const char* BOUNDARY = "moss-part-boundary";
// Biggest file Moss writes is a 64 KB writing page.
constexpr size_t MAX_FILE_BYTES = 70 * 1024;
constexpr size_t MAX_SMALL_JSON = 4096;
constexpr uint32_t TIMEOUT_MS = 20000;

struct Config {
  std::string clientId;
  std::string clientSecret;
};

bool loadJson(const char* path, JsonDocument& doc) {
  std::string text;
  if (!Storage.exists(path) || !Storage.readFileToString("MOSS", path, MAX_SMALL_JSON, text)) return false;
  return !deserializeJson(doc, text);
}

bool loadConfig(Config& out) {
  JsonDocument doc;
  if (!loadJson(CONFIG_PATH, doc)) return false;
  out.clientId = doc["client_id"] | "";
  out.clientSecret = doc["client_secret"] | "";
  return !out.clientId.empty() && !out.clientSecret.empty();
}

std::string loadRefreshToken() {
  JsonDocument doc;
  if (!loadJson(TOKEN_PATH, doc)) return "";
  return doc["refresh_token"] | "";
}

bool saveRefreshToken(const std::string& token) {
  if (!Storage.ensureDirectoryExists(SYNC_DIR)) return false;
  JsonDocument doc;
  doc["refresh_token"] = token;
  std::string text;
  serializeJson(doc, text);
  return Storage.writeFile(TOKEN_PATH, String(text.c_str()));
}

// One HTTPS request to Google, with the certificate checked against Google's
// roots. Returns the HTTP status, or a negative number when there was no answer.
class Google {
 public:
  Google() {
    http.setCACert(GOOGLE_ROOTS);
    http.setTimeout(TIMEOUT_MS);
    http.setUserAgent("Moss-CrossPoint/" CROSSPOINT_VERSION);
  }
  ~Google() { http.end(); }

  int call(const char* method, const std::string& url, const std::string& body, const char* contentType,
           const std::string& bearer = "") {
    if (!http.begin(url)) return -2;
    if (contentType) http.addHeader("Content-Type", contentType);
    if (!bearer.empty()) http.addHeader("Authorization", "Bearer " + bearer);
    const int status = http.sendRequest(method, body);
    if (status < 0) LOG_ERR("MOSS", "%s %s: no answer (%d)", method, url.c_str(), status);
    return status;
  }
  const std::string& body() const { return http.getString(); }

 private:
  freeink::SecureHttpClient http;
};

std::string form(std::initializer_list<std::pair<const char*, std::string>> fields) {
  std::string out;
  for (const auto& f : fields) {
    if (!out.empty()) out += '&';
    out += f.first;
    out += '=';
    out += pluginhttp::urlEncodeQuery(f.second);
  }
  return out;
}

std::string describe(const int status, const std::string& body) {
  if (status < 0) return "No answer from Google. Check Wi-Fi.";
  JsonDocument doc;
  std::string detail;
  if (!deserializeJson(doc, body)) {
    detail = doc["error_description"] | "";
    if (detail.empty()) detail = doc["error"]["message"] | "";
    if (detail.empty()) detail = doc["error"] | "";
  }
  return "Google said " + std::to_string(status) + (detail.empty() ? "" : ": " + detail);
}

uint32_t fnv1a(const std::string& s) {
  uint32_t h = 2166136261u;
  for (const char c : s) {
    h ^= static_cast<uint8_t>(c);
    h *= 16777619u;
  }
  return h;
}

// Drive ids of the folder and of each uploaded file, with the content hash
// last sent. Lines: "<name>\t<drive id>\t<hash>".
struct Entry {
  std::string name;
  std::string id;
  uint32_t hash = 0;
};

void loadState(std::vector<Entry>& out) {
  out.clear();
  std::string text;
  if (!Storage.exists(STATE_PATH) || !Storage.readFileToString("MOSS", STATE_PATH, 16 * 1024, text)) return;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(pos, end - pos);
    const size_t a = line.find('\t');
    const size_t b = a == std::string::npos ? a : line.find('\t', a + 1);
    if (b != std::string::npos) {
      out.push_back({line.substr(0, a), line.substr(a + 1, b - a - 1),
                     static_cast<uint32_t>(strtoul(line.c_str() + b + 1, nullptr, 10))});
    }
    pos = end + 1;
  }
}

void saveState(const std::vector<Entry>& entries) {
  String text;
  for (const auto& e : entries) {
    text += e.name.c_str();
    text += '\t';
    text += e.id.c_str();
    text += '\t';
    text += String(e.hash);
    text += '\n';
  }
  Storage.writeFile(STATE_PATH, text);
}

Entry* find(std::vector<Entry>& entries, const std::string& name) {
  for (auto& e : entries) {
    if (e.name == name) return &e;
  }
  return nullptr;
}

bool refreshAccess(Google& g, const Config& cfg, std::string& access, std::string& error) {
  const std::string refresh = loadRefreshToken();
  if (refresh.empty()) {
    error = "Not signed in.";
    return false;
  }
  const int status = g.call("POST", TOKEN_URL,
                            form({{"client_id", cfg.clientId},
                                  {"client_secret", cfg.clientSecret},
                                  {"refresh_token", refresh},
                                  {"grant_type", "refresh_token"}}),
                            "application/x-www-form-urlencoded");
  JsonDocument doc;
  const bool parsed = !deserializeJson(doc, g.body());
  if (status == 200 && parsed) access = doc["access_token"] | "";
  if (access.empty()) {
    const std::string reason = doc["error"] | "";
    if (reason == "invalid_grant") {
      // Google ended the sign-in (every 7 days while the app is in Testing).
      // Forget it so the screen offers "Sign in to Google" again.
      Storage.remove(TOKEN_PATH);
      error = "Google ended the sign-in. Sign in again.";
    } else {
      error = describe(status, g.body());
    }
    return false;
  }
  return true;
}

// Finds or makes a folder this app created; `parent` empty means My Drive.
bool ensureFolder(Google& g, const std::string& access, const std::string& name, const std::string& parent,
                  std::string& id, std::string& error) {
  if (!id.empty()) {
    const int status = g.call("GET", std::string(FILES_URL) + "/" + id + "?fields=trashed", "", nullptr, access);
    JsonDocument doc;
    if (status == 200 && !deserializeJson(doc, g.body()) && !(doc["trashed"] | false)) return true;
    if (status != 404 && status != 200) {
      error = describe(status, g.body());
      return false;
    }
    id.clear();  // deleted or in the trash: make a new one
  }
  std::string q = "name='" + name + "' and mimeType='" + FOLDER_MIME + "' and trashed=false";
  if (!parent.empty()) q += " and '" + parent + "' in parents";
  int status = g.call("GET", std::string(FILES_URL) + "?fields=files(id)&q=" + pluginhttp::urlEncodeQuery(q), "",
                      nullptr, access);
  JsonDocument doc;
  if (status == 200 && !deserializeJson(doc, g.body())) id = doc["files"][0]["id"] | "";
  if (!id.empty()) return true;

  JsonDocument meta;
  meta["name"] = name;
  meta["mimeType"] = FOLDER_MIME;
  if (!parent.empty()) meta["parents"].add(parent);
  std::string body;
  serializeJson(meta, body);
  status = g.call("POST", std::string(FILES_URL) + "?fields=id", body, "application/json", access);
  doc.clear();
  if (status == 200 && !deserializeJson(doc, g.body())) id = doc["id"] | "";
  if (id.empty()) error = describe(status, g.body());
  return !id.empty();
}

// Creates the file, or replaces its content when `id` is known. Updates `id`.
bool upload(Google& g, const std::string& access, const std::string& name, const std::string& parent,
            const std::string& content, std::string& id, std::string& error) {
  if (!id.empty()) {
    const int status = g.call("PATCH", std::string(UPLOAD_URL) + "/" + id + "?uploadType=media&fields=id", content,
                              "text/plain; charset=UTF-8", access);
    if (status == 200) return true;
    if (status != 404) {
      error = describe(status, g.body());
      return false;
    }
    id.clear();  // removed in Drive: upload it again
  }
  JsonDocument meta;
  meta["name"] = name;
  meta["parents"].add(parent);
  std::string metaJson;
  serializeJson(meta, metaJson);
  std::string body;
  body.reserve(content.size() + metaJson.size() + 256);
  body.append("--").append(BOUNDARY).append("\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n");
  body.append(metaJson).append("\r\n--").append(BOUNDARY);
  body.append("\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\n").append(content);
  body.append("\r\n--").append(BOUNDARY).append("--\r\n");
  const int status = g.call("POST", std::string(UPLOAD_URL) + "?uploadType=multipart&fields=id", body,
                            (std::string("multipart/related; boundary=") + BOUNDARY).c_str(), access);
  JsonDocument doc;
  if (status == 200 && !deserializeJson(doc, g.body())) id = doc["id"] | "";
  if (id.empty()) error = describe(status, g.body());
  return !id.empty();
}

bool backedUp(const char* name) {
  // Hidden files and the OAuth client secret stay on the card.
  if (name[0] == '.' || strcmp(name, "google.json") == 0) return false;
  const char* dot = strrchr(name, '.');
  return dot && (strcmp(dot, ".txt") == 0 || strcmp(dot, ".md") == 0 || strcmp(dot, ".csv") == 0);
}

void listFiles(const char* dir, std::vector<std::string>& names) {
  HalFile root = Storage.open(dir);
  if (!root || !root.isDirectory()) return;
  char name[64];
  for (auto file = root.openNextFile(); file; file = root.openNextFile()) {
    if (file.isDirectory()) continue;
    file.getName(name, sizeof(name));
    if (backedUp(name)) names.emplace_back(name);
  }
  root.close();
}
}  // namespace

bool hasConfig() {
  Config cfg;
  return loadConfig(cfg);
}

bool signedIn() { return !loadRefreshToken().empty(); }

void signOut() {
  Storage.remove(TOKEN_PATH);
  Storage.remove(STATE_PATH);
}

bool startSignIn(DeviceCode& out, std::string& error) {
  Config cfg;
  if (!loadConfig(cfg)) {
    error = "Put google.json in the moss folder first.";
    return false;
  }
  Google g;
  const int status = g.call("POST", DEVICE_URL, form({{"client_id", cfg.clientId}, {"scope", SCOPE}}),
                            "application/x-www-form-urlencoded");
  JsonDocument doc;
  if (status != 200 || deserializeJson(doc, g.body())) {
    error = describe(status, g.body());
    return false;
  }
  out.deviceCode = doc["device_code"] | "";
  out.userCode = doc["user_code"] | "";
  out.verifyUrl = doc["verification_url"] | "https://www.google.com/device";
  out.intervalSec = doc["interval"] | 5;
  out.expiresAtMs = millis() + static_cast<unsigned long>(doc["expires_in"] | 1800) * 1000UL;
  if (out.deviceCode.empty() || out.userCode.empty()) {
    error = "Google sent no code.";
    return false;
  }
  return true;
}

Poll pollSignIn(const DeviceCode& code, std::string& error) {
  if (static_cast<long>(millis() - code.expiresAtMs) > 0) return Poll::Expired;
  Config cfg;
  if (!loadConfig(cfg)) return Poll::Failed;
  Google g;
  const int status = g.call("POST", TOKEN_URL,
                            form({{"client_id", cfg.clientId},
                                  {"client_secret", cfg.clientSecret},
                                  {"device_code", code.deviceCode},
                                  {"grant_type", "urn:ietf:params:oauth:grant-type:device_code"}}),
                            "application/x-www-form-urlencoded");
  JsonDocument doc;
  if (status < 0 || deserializeJson(doc, g.body())) {
    error = describe(status, g.body());
    return Poll::Waiting;  // try again on the next poll
  }
  if (status == 200) {
    const std::string refresh = doc["refresh_token"] | "";
    if (refresh.empty() || !saveRefreshToken(refresh)) {
      error = "Could not save the sign-in.";
      return Poll::Failed;
    }
    Storage.remove(STATE_PATH);  // a new account gets its own folder
    return Poll::Done;
  }
  const std::string err = doc["error"] | "";
  if (err == "authorization_pending") return Poll::Waiting;
  if (err == "slow_down") return Poll::SlowDown;
  if (err == "access_denied") return Poll::Denied;
  if (err == "expired_token") return Poll::Expired;
  error = describe(status, g.body());
  return Poll::Failed;
}

bool backup(BackupResult& result) {
  result = {};
  Config cfg;
  if (!loadConfig(cfg)) {
    result.error = "Put google.json in the moss folder first.";
    return false;
  }
  Google g;
  std::string access;
  if (!refreshAccess(g, cfg, access, result.error)) return false;

  std::vector<Entry> state;
  loadState(state);
  auto folderEntry = [&](const char* key) -> Entry& {
    if (Entry* e = find(state, key)) return *e;
    state.push_back({key, "", 0});
    return state.back();
  };
  std::string rootId = folderEntry("@root").id;
  if (!ensureFolder(g, access, ROOT_NAME, "", rootId, result.error)) return false;
  if (folderEntry("@root").id != rootId) {
    state.clear();  // new folder: every file goes up again
    state.push_back({"@root", rootId, 0});
    state.push_back({"@writing", "", 0});
  }

  struct Job {
    std::string local;  // path on the card
    std::string name;   // state key, e.g. "writing/page-001.md"
    std::string driveName;
    bool inWriting;
  };
  std::vector<Job> jobs;
  std::vector<std::string> names;
  listFiles("/moss", names);
  for (const auto& n : names) jobs.push_back({"/moss/" + n, n, n, false});
  names.clear();
  listFiles("/moss/writing", names);
  for (const auto& n : names) jobs.push_back({"/moss/writing/" + n, "writing/" + n, n, true});

  if (!names.empty()) {
    const std::string known = folderEntry("@writing").id;
    std::string writingId = known;
    if (!ensureFolder(g, access, "writing", rootId, writingId, result.error)) return false;
    if (writingId != known) {
      // New writing folder: its pages go up again.
      for (auto& e : state) {
        if (e.name.compare(0, 8, "writing/") == 0) e.id.clear();
      }
      find(state, "@writing")->id = writingId;
    }
  }
  const std::string writingId = folderEntry("@writing").id;

  // Entries are added below while references to them are held.
  state.reserve(state.size() + jobs.size());
  for (const auto& job : jobs) {
    std::string content;
    if (!Storage.readFileToString("MOSS", job.local, MAX_FILE_BYTES, content)) content.clear();  // empty file
    const uint32_t hash = fnv1a(content);
    Entry& entry = folderEntry(job.name.c_str());
    if (!entry.id.empty() && entry.hash == hash) {
      ++result.unchanged;
      continue;
    }
    std::string error;
    if (upload(g, access, job.driveName, job.inWriting ? writingId : rootId, content, entry.id, error)) {
      entry.hash = hash;
      ++result.sent;
    } else {
      ++result.failed;
      if (result.error.empty()) result.error = job.driveName + ": " + error;
    }
  }
  saveState(state);
  return true;
}

}  // namespace mossgoogle
