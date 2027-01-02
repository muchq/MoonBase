#ifndef DOMAINS_GAMES_APIS_GAMES_HUB_CLIENT_TAG_H
#define DOMAINS_GAMES_APIS_GAMES_HUB_CLIENT_TAG_H

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/games/apis/games_hub/hub_metrics.h"

namespace games_hub {

/// Who minted a session, as GetSession's `client` query names it: `web`,
/// or `ios/<version>`. Both labels come from the declared lists below, so
/// every series is declared at zero (#1327, #1384) and nothing a client
/// sends can mint a new one: an unknown client is `other`, an unknown
/// version `other`.
struct ClientTag {
  std::string client;
  std::string version;
  bool operator==(const ClientTag&) const = default;
};

/// The app versions a mint may be counted under. An app release adds its
/// version here; client_tag_test holds the app's Info.plist to it.
inline constexpr std::array<std::string_view, 37> kIosVersions = {
    "0.1.9",  "0.1.10", "0.1.11", "0.1.12", "0.1.13", "0.1.14", "0.1.15", "0.1.16",
    "0.1.17", "0.1.18", "0.1.19", "0.1.20", "0.1.21", "0.1.22", "0.1.23", "0.1.24",
    "1.0.0",  "1.0.1",  "1.0.2",  "1.0.3",  "1.0.4",  "1.0.5",  "1.0.6",  "1.0.7",
    "1.0.8",  "1.0.9",  "1.0.10", "1.0.11", "1.0.12", "1.0.13", "1.0.14", "1.0.15",
    "1.0.16", "1.0.17", "1.0.18", "1.0.19", "1.0.20"};

/// The oldest app version that can play multiplayer, told to each iOS mint
/// (#1965). Raise it when the hub needs something older apps lack, and only
/// to a version already in the App Store: an older app is sent there to
/// update. Apps before 1.0.17 don't read it.
inline constexpr std::string_view kMinIosVersion = "1.0.17";

ClientTag ClientTagOf(const std::optional<std::string>& sent);

/// hub_session_mints under every tag ClientTagOf can return.
std::vector<CounterSeries> ClientTagSeries();

}  // namespace games_hub

#endif  // DOMAINS_GAMES_APIS_GAMES_HUB_CLIENT_TAG_H
