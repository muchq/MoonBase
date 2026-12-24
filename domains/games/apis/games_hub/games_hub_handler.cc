#include "domains/games/apis/games_hub/games_hub_handler.h"

#include <string>
#include <utility>

#include "absl/status/statusor.h"
#include "domains/games/apis/games_hub/client_tag.h"
#include "domains/games/apis/games_hub/protocol_input.h"
#include "opal/core/error.h"

namespace games_hub {

GamesHubHandler::GamesHubHandler(std::shared_ptr<TicketVault> vault,
                                 std::shared_ptr<IdGenerator> ids, std::shared_ptr<GamesHub> hub)
    : vault_(std::move(vault)), ids_(std::move(ids)), hub_(std::move(hub)) {}

opal::Outcome<moonbase::games::GetSessionOutput> GamesHubHandler::GetSession(
    const moonbase::games::GetSessionInput& input,
    const opal::server::RequestContext& /*context*/) {
  std::string player_id;
  bool token_valid = false;
  if (input.resumeToken.has_value() && !HasEmbeddedNul(*input.resumeToken)) {
    if (auto resolved = vault_->ResolveResumeToken(*input.resumeToken)) {
      player_id = std::move(*resolved);
      token_valid = true;
    }
  }
  if (player_id.empty()) player_id = ids_->PlayerId();

  // A vault backed by a store can be down; a mint nothing recorded must
  // not reach the client. Unknown -> a non-leaking 500.
  absl::StatusOr<std::string> ticket = vault_->IssueTicket(player_id);
  if (!ticket.ok()) return opal::Error::Unknown("credential store unavailable");

  moonbase::games::GetSessionOutput output;
  output.playerId = player_id;
  output.ticket = *std::move(ticket);
  if (token_valid) {
    output.resumeToken = *input.resumeToken;
  } else {
    absl::StatusOr<std::string> resume = vault_->IssueResumeToken(player_id);
    if (!resume.ok()) return opal::Error::Unknown("credential store unavailable");
    output.resumeToken = *std::move(resume);
  }
  // Counted once it is certain: a mint that failed is not one.
  const ClientTag client = ClientTagOf(input.client);
  hub_->CountSessionMint(client);
  if (client.client == "ios") output.minIosVersion = std::string(kMinIosVersion);
  return output;
}

opal::Outcome<moonbase::games::ExportChessGamesOutput> GamesHubHandler::ExportChessGames(
    const moonbase::games::ExportChessGamesInput& input,
    const opal::server::RequestContext& /*context*/) {
  absl::StatusOr<std::string> pgn = hub_->ExportChessPgn(input.after.value_or(0));
  if (!pgn.ok()) return opal::Error::Unknown("game store unavailable");
  moonbase::games::ExportChessGamesOutput output;
  output.contentType = "application/x-chess-pgn";
  output.pgn = opal::Blob::FromString(*pgn);
  return output;
}

opal::Outcome<moonbase::games::GetChessGameOutput> GamesHubHandler::GetChessGame(
    const moonbase::games::GetChessGameInput& input,
    const opal::server::RequestContext& /*context*/) {
  auto review = hub_->PublishedChessReview(input.archiveId);
  if (!review.ok()) return opal::Error::Unknown("game store unavailable");
  if (!review->has_value()) {
    return opal::Error::Modeled("ChessGameNotFound", "no published game has that archive id");
  }
  moonbase::games::GetChessGameOutput output;
  output.review = **std::move(review);
  return output;
}

opal::eventstream::StreamTask GamesHubHandler::Play(
    moonbase::games::PlayInput input, moonbase::games::PlayAsyncServerStream& stream) {
  return hub_->Play(std::move(input), stream);
}

}  // namespace games_hub
