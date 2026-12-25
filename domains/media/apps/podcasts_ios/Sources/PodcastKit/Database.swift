import Foundation
#if canImport(SQLite3)
import SQLite3
#else
import CSQLite
#endif

public enum SQLValue: Equatable, Sendable {
    case null
    case int(Int64)
    case double(Double)
    case text(String)
}

public struct Row {
    fileprivate var values: [String: SQLValue]

    /// `.null` for a column the query did not select.
    public subscript(_ name: String) -> SQLValue { values[name] ?? .null }

    func string(_ name: String) -> String? {
        if case .text(let s) = self[name] { return s }
        return nil
    }

    func int(_ name: String) -> Int64? {
        if case .int(let i) = self[name] { return i }
        return nil
    }

    func double(_ name: String) -> Double? {
        switch self[name] {
        case .double(let d): return d
        case .int(let i): return Double(i)
        default: return nil
        }
    }
}

public enum DatabaseError: Error, Equatable {
    case sqlite(code: Int32, message: String)
    case newerSchema(found: Int, known: Int)

    /// A UNIQUE, NOT NULL, CHECK or foreign key constraint refused a write.
    public var isConstraintViolation: Bool {
        if case .sqlite(let code, _) = self { return code == SQLITE_CONSTRAINT }
        return false
    }
}

/// One SQLite connection, usable from any thread. A transaction holds the
/// connection for its whole body, so other threads' statements wait rather
/// than landing inside it.
public final class Database: @unchecked Sendable {
    private var handle: OpaquePointer?
    private let lock = NSRecursiveLock()

    public init(path: String) throws {
        let flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX
        let code = sqlite3_open_v2(path, &handle, flags, nil)
        guard code == SQLITE_OK else {
            let error = DatabaseError.sqlite(code: code, message: String(cString: sqlite3_errstr(code)))
            sqlite3_close(handle)
            throw error
        }
        try execute("PRAGMA foreign_keys = ON; PRAGMA journal_mode = WAL")
    }

    deinit { sqlite3_close(handle) }

    /// Runs one or more statements that take no parameters.
    public func execute(_ sql: String) throws {
        try lock.withLock { try check(sqlite3_exec(handle, sql, nil, nil, nil)) }
    }

    public func run(_ sql: String, _ params: [SQLValue] = []) throws {
        _ = try query(sql, params)
    }

    public func query(_ sql: String, _ params: [SQLValue] = []) throws -> [Row] {
        try lock.withLock { try unlockedQuery(sql, params) }
    }

    private func unlockedQuery(_ sql: String, _ params: [SQLValue]) throws -> [Row] {
        var statement: OpaquePointer?
        // The tail points into the C string, so read it before that is freed.
        let rest = try sql.withCString { cSQL -> String in
            var tail: UnsafePointer<CChar>?
            try check(sqlite3_prepare_v2(handle, cSQL, -1, &statement, &tail))
            return tail.map { String(cString: $0) } ?? ""
        }
        defer { sqlite3_finalize(statement) }
        guard rest.allSatisfy(\.isWhitespace) else {
            throw DatabaseError.sqlite(code: SQLITE_MISUSE, message: "one statement per query; use execute for scripts")
        }

        let expected = Int(sqlite3_bind_parameter_count(statement))
        guard expected == params.count else {
            throw DatabaseError.sqlite(code: SQLITE_RANGE, message: "expected \(expected) parameters, got \(params.count)")
        }
        for (i, value) in params.enumerated() {
            let index = Int32(i + 1)
            switch value {
            case .null: try check(sqlite3_bind_null(statement, index))
            case .int(let v): try check(sqlite3_bind_int64(statement, index, v))
            case .double(let v): try check(sqlite3_bind_double(statement, index, v))
            case .text(let v): try check(sqlite3_bind_text(statement, index, v, -1, SQLITE_TRANSIENT))
            }
        }

        var rows: [Row] = []
        while true {
            let code = sqlite3_step(statement)
            if code == SQLITE_DONE { return rows }
            guard code == SQLITE_ROW else { try check(code); return rows }
            var values: [String: SQLValue] = [:]
            for column in 0..<sqlite3_column_count(statement) {
                let name = String(cString: sqlite3_column_name(statement, column))
                switch sqlite3_column_type(statement, column) {
                case SQLITE_INTEGER: values[name] = .int(sqlite3_column_int64(statement, column))
                case SQLITE_FLOAT: values[name] = .double(sqlite3_column_double(statement, column))
                case SQLITE_TEXT: values[name] = .text(String(cString: sqlite3_column_text(statement, column)))
                default: values[name] = .null
                }
            }
            rows.append(Row(values: values))
        }
    }

    /// Rows changed by the last statement; read it inside a transaction.
    public var changes: Int { lock.withLock { Int(sqlite3_changes(handle)) } }

    /// Inside another transaction it's part of that one, which commits or rolls back both.
    public func transaction<T>(_ body: () throws -> T) throws -> T {
        lock.lock()
        defer { lock.unlock() }
        guard sqlite3_get_autocommit(handle) != 0 else { return try body() }
        try execute("BEGIN IMMEDIATE")
        do {
            let result = try body()
            try execute("COMMIT")
            return result
        } catch {
            try? execute("ROLLBACK")
            throw error
        }
    }

    public func userVersion() throws -> Int {
        Int(try query("PRAGMA user_version")[0].int("user_version") ?? 0)
    }

    /// Applies `steps[userVersion...]`, each in its own transaction with the
    /// version bump, so a failed step leaves the database at the last good one.
    /// Foreign keys are off while steps run, so rebuilding a parent table does
    /// not cascade into its children; a step that leaves a dangling reference
    /// fails instead.
    public func migrate(_ steps: [String]) throws {
        try lock.withLock {
            let current = try userVersion()
            guard current <= steps.count else { throw DatabaseError.newerSchema(found: current, known: steps.count) }
            try execute("PRAGMA foreign_keys = OFF")
            defer { try? execute("PRAGMA foreign_keys = ON") }
            for (index, sql) in steps.enumerated().dropFirst(current) {
                try transaction {
                    try execute(sql)
                    if let violation = try query("PRAGMA foreign_key_check").first {
                        throw DatabaseError.sqlite(code: SQLITE_CONSTRAINT,
                                                   message: "migration \(index + 1) leaves a dangling reference in \(violation.string("table") ?? "?")")
                    }
                    try execute("PRAGMA user_version = \(index + 1)")
                }
            }
        }
    }

    private func check(_ code: Int32) throws {
        guard code == SQLITE_OK || code == SQLITE_ROW || code == SQLITE_DONE else {
            throw DatabaseError.sqlite(code: code, message: String(cString: sqlite3_errmsg(handle)))
        }
    }
}

private let SQLITE_TRANSIENT = unsafeBitCast(-1, to: sqlite3_destructor_type.self)
