#pragma once

#include <string>

// Moss backup to Google Drive. Signs in with Google's device flow (the user
// types a short code on their phone) and copies the files in /moss to a
// "Moss sync" folder in their Drive. One way only: Drive never changes Moss.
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

struct BackupResult {
  int sent = 0;       // files uploaded
  int unchanged = 0;  // files already up to date
  int failed = 0;
  std::string error;  // first failure, for the screen
};
// Uploads every changed file in /moss. Returns false if nothing could be done
// (no sign-in, no folder); per-file failures are counted in `result`.
bool backup(BackupResult& result);

}  // namespace mossgoogle
