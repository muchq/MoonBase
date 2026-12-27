/// How the library and its folders show their podcasts.
public enum LibraryLayout: String, Sendable {
    case list, grid
}

extension Library {
    public func libraryLayout() throws -> LibraryLayout {
        try setting(.libraryLayout).flatMap(LibraryLayout.init(rawValue:)) ?? .grid
    }

    public func setLibraryLayout(_ layout: LibraryLayout) throws {
        try setSetting(.libraryLayout, to: layout.rawValue)
    }
}
