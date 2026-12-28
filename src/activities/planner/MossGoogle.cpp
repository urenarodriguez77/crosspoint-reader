#include "MossGoogle.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <SecureHttpClient.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "MossGoogleRoots.h"
#include "MossMerge.h"
#include "MossPages.h"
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

// Drive ids of the folders and of each synced file, with the content as it
// was after the last sync: our hash of it, and Drive's MD5 of it.
// Lines: "<name>\t<drive id>\t<hash>\t<md5>". Backups before step 7 have no md5.
struct Entry {
  std::string name;
  std::string id;
  uint32_t hash = 0;
  std::string md5;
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
      const size_t c = line.find('\t', b + 1);
      out.push_back({line.substr(0, a), line.substr(a + 1, b - a - 1),
                     static_cast<uint32_t>(strtoul(line.c_str() + b + 1, nullptr, 10)),
                     c == std::string::npos ? std::string() : line.substr(c + 1)});
    }
    pos = end + 1;
  }
}

void saveState(const std::vector<Entry>& entries) {
  String text;
  for (const auto& e : entries) {
    if (e.name.empty()) continue;  // forgotten
    text += e.name.c_str();
    text += '\t';
    text += e.id.c_str();
    text += '\t';
    text += String(e.hash);
    text += '\t';
    text += e.md5.c_str();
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

// Creates the file, or replaces its content when `id` is known. Updates `id`
// and `md5` (Drive's checksum of what it now holds).
bool upload(Google& g, const std::string& access, const std::string& name, const std::string& parent,
            const std::string& content, std::string& id, std::string& md5, std::string& error) {
  if (!id.empty()) {
    const int status = g.call("PATCH", std::string(UPLOAD_URL) + "/" + id + "?uploadType=media&fields=id,md5Checksum",
                              content, "text/plain; charset=UTF-8", access);
    JsonDocument doc;
    if (status == 200 && !deserializeJson(doc, g.body())) {
      md5 = doc["md5Checksum"] | "";
      return true;
    }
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
  const int status = g.call("POST", std::string(UPLOAD_URL) + "?uploadType=multipart&fields=id,md5Checksum", body,
                            (std::string("multipart/related; boundary=") + BOUNDARY).c_str(), access);
  JsonDocument doc;
  if (status == 200 && !deserializeJson(doc, g.body())) {
    id = doc["id"] | "";
    md5 = doc["md5Checksum"] | "";
  }
  if (id.empty()) error = describe(status, g.body());
  return !id.empty();
}

// A file in a Drive folder. With the drive.file scope Drive only lists files
// Moss created, so files added in Drive by other apps are not seen.
struct Remote {
  std::string id;
  std::string name;
  std::string md5;
  size_t size = 0;
};

bool listFolder(Google& g, const std::string& access, const std::string& folder, std::vector<Remote>& out,
                std::string& error) {
  out.clear();
  const std::string q = "'" + folder + "' in parents and trashed=false";
  const int status = g.call("GET",
                            std::string(FILES_URL) + "?pageSize=1000&fields=files(id,name,md5Checksum,size)&q=" +
                                pluginhttp::urlEncodeQuery(q),
                            "", nullptr, access);
  JsonDocument doc;
  if (status != 200 || deserializeJson(doc, g.body())) {
    error = describe(status, g.body());
    return false;
  }
  for (JsonObject f : doc["files"].as<JsonArray>()) {
    Remote r;
    r.id = f["id"] | "";
    r.name = f["name"] | "";
    r.md5 = f["md5Checksum"] | "";
    r.size = static_cast<size_t>(strtoul(f["size"] | "0", nullptr, 10));
    if (!r.id.empty() && !r.md5.empty()) out.push_back(std::move(r));  // md5 is missing on Google Docs
  }
  return true;
}

bool download(Google& g, const std::string& access, const std::string& id, std::string& out, std::string& error) {
  const int status = g.call("GET", std::string(FILES_URL) + "/" + id + "?alt=media", "", nullptr, access);
  if (status != 200) {
    error = describe(status, g.body());
    return false;
  }
  out = g.body();
  return true;
}

// Moves a Drive file to the trash (it can be restored there for 30 days).
bool trash(Google& g, const std::string& access, const std::string& id, std::string& error) {
  const int status = g.call("PATCH", std::string(FILES_URL) + "/" + id + "?fields=id", "{\"trashed\":true}",
                            "application/json", access);
  if (status == 200 || status == 404) return true;
  error = describe(status, g.body());
  return false;
}

bool writeLocal(const std::string& path, const std::string& content) {
  String text;
  text.reserve(content.size());
  text.concat(content.c_str(), content.size());
  return Storage.writeFile(path.c_str(), text);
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

namespace {
constexpr const char* BASE_DIR = "/moss/.sync/base";
constexpr const char* WRITING_DIR = "/moss/writing";

// How a file is reconciled when both Moss and Drive changed it.
enum class Kind {
  Tasks,  // tasks.txt: merged task by task
  Lines,  // inbox and the focus and routine logs: merged line by line
  Page,   // writing page: Drive's copy is kept as a new page
  Other,  // anything else: Drive's copy is kept as "name (Drive).ext"
};

Kind kindOf(const std::string& key) {
  if (key == "tasks.txt") return Kind::Tasks;
  if (key == "inbox.txt" || key == "focus-log.csv" || key == "routine-log.txt" || key == "mood-log.txt" ||
      key == "wins.txt")
    return Kind::Lines;
  if (key.compare(0, 8, "writing/") == 0) return Kind::Page;
  return Kind::Other;
}

bool mergeable(const Kind kind) { return kind == Kind::Tasks || kind == Kind::Lines; }

std::string basePath(const std::string& key) { return std::string(BASE_DIR) + "/" + key; }

struct Job {
  std::string key;  // state key, e.g. "writing/page-001.md"
  std::string local;
  std::string driveName;
  const std::string* parent;
};

class Syncer {
 public:
  Syncer(Google& g, const std::string& access, std::vector<Entry>& state, SyncResult& result)
      : g(g), access(access), state(state), result(result) {}

  // Brings one file up to date on both sides. `remote` is its Drive copy, if any.
  void file(const Job& job, const Remote* remote);

  // Saves the Drive copies kept because both sides changed, as new files on
  // both sides. Runs after every folder is synced so a new page number cannot
  // clash with a page still to come down from Drive.
  void keepCopies();

 private:
  struct Copy {
    Kind kind;
    std::string from;  // local path of the file both sides changed
    std::string content;
    const std::string* parent;
  };
  std::vector<Copy> copies;

  Entry& entry(const std::string& key) {
    for (auto& e : state) {
      if (e.name == key) return e;
    }
    state.push_back({key, "", 0, ""});
    return state.back();
  }
  void fail(const Job& job, const std::string& error) {
    ++result.failed;
    if (result.error.empty()) result.error = job.driveName + ": " + error;
  }
  // Remembers `content` as the synced version, the base for the next merge.
  void record(const Job& job, Entry& e, const std::string& content, const std::string& md5) {
    e.hash = fnv1a(content);
    e.md5 = md5;
    if (mergeable(kindOf(job.key))) writeLocal(basePath(job.key), content);
  }
  bool push(const Job& job, Entry& e, const std::string& content) {
    std::string md5;
    std::string error;
    if (!upload(g, access, job.driveName, *job.parent, content, e.id, md5, error)) {
      fail(job, error);
      return false;
    }
    record(job, e, content, md5);
    ++result.sent;
    return true;
  }
  static void forget(Entry& e) { e.name.clear(); }

  Google& g;
  const std::string& access;
  std::vector<Entry>& state;
  SyncResult& result;
};

void Syncer::file(const Job& job, const Remote* remote) {
  const Kind kind = kindOf(job.key);
  Entry& e = entry(job.key);
  std::string error;

  std::string local;
  bool hasLocal = false;
  if (HalFile f = Storage.open(job.local.c_str())) {
    const size_t size = f.size();
    f.close();
    if (size > MAX_FILE_BYTES) {
      fail(job, "too big to sync");
      return;
    }
    hasLocal = true;
    if (size > 0 && !Storage.readFileToString("MOSS", job.local, MAX_FILE_BYTES, local)) {
      fail(job, "could not read the card");
      return;
    }
  }
  const uint32_t localHash = fnv1a(local);

  if (!remote) {
    if (!hasLocal) {
      forget(e);  // gone on both sides
    } else if (e.id.empty()) {
      push(job, e, local);  // new on Moss
    } else if (kind == Kind::Page && localHash == e.hash) {
      // Deleted in Drive and not changed here: delete it here too.
      if (Storage.remove(job.local.c_str())) ++result.removed;
      forget(e);
    } else {
      e.id.clear();  // deleted in Drive but needed here: upload it again
      push(job, e, local);
    }
    return;
  }

  std::string remoteText;
  bool fetched = false;
  auto fetch = [&]() {
    if (fetched) return true;
    if (remote->size > MAX_FILE_BYTES) {
      error = "too big in Drive";
      return false;
    }
    fetched = download(g, access, remote->id, remoteText, error);
    return fetched;
  };

  // The base is the content both sides had after the last sync.
  const bool baseKnown = e.id == remote->id;
  bool remoteChanged = true;
  if (baseKnown && !e.md5.empty()) {
    remoteChanged = remote->md5 != e.md5;
  } else if (baseKnown) {
    // Synced by the one-way backup, which kept no MD5: compare contents.
    if (!fetch()) return fail(job, error);
    remoteChanged = fnv1a(remoteText) != e.hash;
  }
  e.id = remote->id;
  const bool localChanged = !baseKnown || !hasLocal || localHash != e.hash;

  if (!hasLocal) {
    if (baseKnown && !remoteChanged) {
      // Deleted on Moss and not changed in Drive: move Drive's copy to the trash.
      if (!trash(g, access, remote->id, error)) return fail(job, error);
      forget(e);
      ++result.removed;
      return;
    }
    // New or changed in Drive: bring it here.
    if (!fetch()) return fail(job, error);
    if (kind == Kind::Page) Storage.ensureDirectoryExists(WRITING_DIR);
    if (!writeLocal(job.local, remoteText)) return fail(job, "could not write the card");
    record(job, e, remoteText, remote->md5);
    ++result.received;
    return;
  }
  if (!localChanged && !remoteChanged) {
    if (e.md5.empty()) record(job, e, local, remote->md5);  // first sync after the one-way backup
    ++result.unchanged;
    return;
  }
  if (!remoteChanged) {
    push(job, e, local);
    return;
  }
  if (!fetch()) return fail(job, error);
  if (fnv1a(remoteText) == localHash) {
    record(job, e, remoteText, remote->md5);  // same edit on both sides
    ++result.unchanged;
    return;
  }
  if (!localChanged) {
    if (!writeLocal(job.local, remoteText)) return fail(job, "could not write the card");
    record(job, e, remoteText, remote->md5);
    ++result.received;
    return;
  }

  // Both sides changed.
  if (mergeable(kind)) {
    std::string base;
    const std::string path = basePath(job.key);
    if (baseKnown && Storage.exists(path.c_str())) Storage.readFileToString("MOSS", path, MAX_FILE_BYTES, base);
    const std::string merged =
        kind == Kind::Tasks ? mossmerge::merge(base, local, remoteText, mossmerge::taskKey, mossmerge::combineTask)
                            : mossmerge::merge(base, local, remoteText, mossmerge::wholeLine, mossmerge::keepLocal);
    if (!writeLocal(job.local, merged)) return fail(job, "could not write the card");
    if (push(job, e, merged)) {
      --result.sent;
      ++result.merged;
    }
    return;
  }
  // Keep both: ours replaces Drive's, and Drive's is saved as a new file.
  if (push(job, e, local)) copies.push_back({kind, job.local, std::move(remoteText), job.parent});
}

void Syncer::keepCopies() {
  for (auto& c : copies) {
    std::string path;
    if (c.kind == Kind::Page) {
      path = MossPages::nextPath();
    } else {
      const size_t dot = c.from.rfind('.');
      path = c.from.substr(0, dot) + " (Drive)" + c.from.substr(dot);
    }
    const std::string name = path.substr(path.rfind('/') + 1);
    const Job job{c.kind == Kind::Page ? "writing/" + name : name, path, name, c.parent};
    if (path.empty() || !writeLocal(path, c.content)) {
      fail({"", "", c.from.substr(c.from.rfind('/') + 1), c.parent}, "could not save Drive's copy");
      continue;
    }
    ++result.conflicts;
    push(job, entry(job.key), c.content);
  }
  copies.clear();
}

const Remote* findRemote(const std::vector<Remote>& remotes, const std::string& id, const std::string& name) {
  for (const auto& r : remotes) {
    if (!id.empty() && r.id == id) return &r;
  }
  if (!id.empty()) return nullptr;  // our copy is gone; a same-named file is not ours to match
  for (const auto& r : remotes) {
    if (r.name == name) return &r;
  }
  return nullptr;
}

// Every file in one folder pair: on the card, in Drive, or remembered from the last sync.
void syncFolder(Syncer& syncer, std::vector<Entry>& state, const char* dir, const std::string& prefix,
                const std::string& parent, const std::vector<Remote>& remotes) {
  std::vector<std::string> names;
  listFiles(dir, names);
  for (const auto& e : state) {
    if (e.name.empty() || e.name[0] == '@' || e.name.compare(0, prefix.size(), prefix) != 0) continue;
    const std::string n = e.name.substr(prefix.size());
    if (n.find('/') == std::string::npos) names.push_back(n);
  }
  for (const auto& r : remotes) {
    if (backedUp(r.name.c_str())) names.push_back(r.name);
  }
  std::sort(names.begin(), names.end());
  names.erase(std::unique(names.begin(), names.end()), names.end());
  for (const auto& n : names) {
    const std::string key = prefix + n;
    std::string id;
    for (const auto& e : state) {
      if (e.name == key) id = e.id;
    }
    syncer.file({key, std::string(dir) + "/" + n, n, &parent}, findRemote(remotes, id, n));
  }
}
}  // namespace

bool sync(SyncResult& result) {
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
  auto folderId = [&](const char* key) -> std::string {
    for (const auto& e : state) {
      if (e.name == key) return e.id;
    }
    return "";
  };
  auto setFolderId = [&](const char* key, const std::string& id) {
    for (auto& e : state) {
      if (e.name == key) {
        e.id = id;
        return;
      }
    }
    state.push_back({key, id, 0, ""});
  };

  std::string rootId = folderId("@root");
  if (!ensureFolder(g, access, ROOT_NAME, "", rootId, result.error)) return false;
  if (folderId("@root") != rootId) {
    state.clear();  // new folder: every file goes up again
    setFolderId("@root", rootId);
  }
  std::string writingId = folderId("@writing");
  const std::string knownWriting = writingId;
  if (!ensureFolder(g, access, "writing", rootId, writingId, result.error)) return false;
  if (writingId != knownWriting) {
    // New writing folder: forget the old page ids so pages go up again.
    for (auto& e : state) {
      if (e.name.compare(0, 8, "writing/") == 0) e.id.clear();
    }
    setFolderId("@writing", writingId);
  }

  std::vector<Remote> rootFiles;
  std::vector<Remote> writingFiles;
  if (!listFolder(g, access, rootId, rootFiles, result.error)) return false;
  if (!listFolder(g, access, writingId, writingFiles, result.error)) return false;

  Storage.ensureDirectoryExists(BASE_DIR);
  Syncer syncer(g, access, state, result);
  syncFolder(syncer, state, "/moss", "", rootId, rootFiles);
  syncFolder(syncer, state, WRITING_DIR, "writing/", writingId, writingFiles);
  syncer.keepCopies();
  saveState(state);
  return true;
}
}  // namespace mossgoogle
