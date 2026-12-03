import Foundation

struct RaceInvitation: Equatable {
    let roomCode: String

    init?(roomCode: String) {
        guard roomCode.count == 6,
              roomCode.allSatisfy({ $0.isASCII && ($0.isLetter || $0.isNumber) })
        else { return nil }
        self.roomCode = roomCode.uppercased()
    }

    init?(url: URL) {
        guard let components = URLComponents(url: url, resolvingAgainstBaseURL: false),
              components.scheme == "https", components.host == "wordchains.uk",
              components.user == nil, components.password == nil, components.port == nil,
              components.percentEncodedPath.hasPrefix("/invite/")
        else { return nil }
        self.init(roomCode: String(components.percentEncodedPath.dropFirst("/invite/".count)))
    }

    var url: URL { URL(string: "https://wordchains.uk/invite/\(roomCode)")! }
}
