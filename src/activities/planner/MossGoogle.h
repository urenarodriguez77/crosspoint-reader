#pragma once

#include <string>

// Moss sync with Google Drive. Signs in with Google's device flow (the user
// types a short code on their phone) and keeps the files in /moss and the
// "Moss sync" folder in their Drive the same, in both directions.
//
// The user's own OAuth client goes in /moss/google.json:
//   {"client_id": "....apps.googleusercontent.com", "client_secret": "..."}
// Moss keeps its sign-in token and the Drive file ids in /moss/.sync/.
// All calls block; run them with Wi-Fi up and the clock set.
namespace mossgoogle {

constexpr const char* CONFIG_PATH = "/moss/google.json";

bool hasConfig();
bool signedIn();
void signOut();

struct DeviceCode {
  std::string deviceCode;
  std::string userCode;
  std::string verifyUrl;
  int intervalSec = 5;
  unsigned long expiresAtMs = 0;
};

enum class Poll { Waiting, SlowDown, Done, Denied, Expired, Failed };

// Asks Google for a sign-in code. `error` explains a failure.
bool startSignIn(DeviceCode& out, std::string& error);
// Checks once whether the user has entered the code. Saves the token on Done.
Poll pollSignIn(const DeviceCode& code, std::string& error);

struct SyncResult {
  int sent = 0;       // uploaded to Drive
  int received = 0;   // downloaded from Drive
  int merged = 0;     // changed on both sides and merged (tasks, inbox)
  int conflicts = 0;  // changed on both sides; Drive's copy kept as a new file
  int removed = 0;    // deleted on one side, so deleted on the other
  int unchanged = 0;
  int failed = 0;
  std::string error;  // first failure, for the screen
};
// Brings /moss and the Drive folder up to date with each other. Returns false
// if nothing could be done (no sign-in, no folder); per-file failures are
// counted in `result`.
bool sync(SyncResult& result);

}  // namespace mossgoogle
