import XCTest
@testable import PodcastKit

final class DatabaseTests: XCTestCase {
    func testValuesRoundTrip() throws {
        let db = try Database(path: ":memory:")
        try db.execute("CREATE TABLE t(a, b, c, d)")
        try db.run("INSERT INTO t VALUES (?, ?, ?, ?)", [.int(Int64.max), .double(1.5), .text("é 💥"), .null])
        let row = try XCTUnwrap(db.query("SELECT * FROM t").first)
        XCTAssertEqual(row["a"], .int(Int64.max))
        XCTAssertEqual(row["b"], .double(1.5))
        XCTAssertEqual(row["c"], .text("é 💥"))
        XCTAssertEqual(row["d"], .null)
        XCTAssertEqual(row["missing"], .null)
    }

    func testSyntaxErrorCarriesSQLiteMessage() throws {
        let db = try Database(path: ":memory:")
        XCTAssertThrowsError(try db.execute("SELEC 1")) { error in
            XCTAssertTrue("\(error)".contains("syntax error"), "\(error)")
        }
    }

    func testWrongParameterCountIsAnError() throws {
        let db = try Database(path: ":memory:")
        XCTAssertThrowsError(try db.query("SELECT ?, ?", [.int(1)]))
    }

    func testTransactionRollsBackOnThrow() throws {
        let db = try Database(path: ":memory:")
        try db.execute("CREATE TABLE t(a)")
        struct Boom: Error {}
        XCTAssertThrowsError(try db.transaction {
            try db.run("INSERT INTO t VALUES (1)")
            throw Boom()
        })
        try db.transaction { try db.run("INSERT INTO t VALUES (2)") }
        XCTAssertEqual(try db.query("SELECT a FROM t").map { $0["a"] }, [.int(2)])
    }

    func testATransactionInsideAnotherIsPartOfIt() throws {
        let db = try Database(path: ":memory:")
        try db.execute("CREATE TABLE t(a)")
        struct Boom: Error {}
        XCTAssertThrowsError(try db.transaction {
            try db.transaction { try db.run("INSERT INTO t VALUES (1)") }
            throw Boom()
        }) { XCTAssertTrue($0 is Boom, "\($0)") }
        XCTAssertEqual(try db.query("SELECT a FROM t").count, 0)
    }

    func testForeignKeysAreEnforced() throws {
        let db = try Database(path: ":memory:")
        try db.execute("CREATE TABLE p(id INTEGER PRIMARY KEY); CREATE TABLE c(p INTEGER REFERENCES p(id))")
        XCTAssertThrowsError(try db.run("INSERT INTO c VALUES (7)"))
    }

    func testConcurrentTransactionsDoNotInterleave() throws {
        let path = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString).path
        defer { try? FileManager.default.removeItem(atPath: path) }
        let db = try Database(path: path)
        try db.execute("CREATE TABLE t(a)")
        let failures = NSLock()
        var errors: [Error] = []
        DispatchQueue.concurrentPerform(iterations: 200) { i in
            do {
                try db.transaction {
                    try db.run("INSERT INTO t VALUES (?)", [.int(Int64(i))])
                    try db.run("INSERT INTO t VALUES (?)", [.int(Int64(i))])
                }
            } catch {
                failures.withLock { errors.append(error) }
            }
        }
        XCTAssertEqual(errors.count, 0, "\(errors.first.map { "\($0)" } ?? "")")
        XCTAssertEqual(try db.query("SELECT count(*) AS n FROM t")[0]["n"], .int(400))
    }

    // MARK: migrations

    func testConstraintViolationsAreRecognised() throws {
        let db = try Database(path: ":memory:")
        try db.execute("CREATE TABLE t(x TEXT UNIQUE)")
        try db.run("INSERT INTO t VALUES ('a')")
        XCTAssertThrowsError(try db.run("INSERT INTO t VALUES ('a')")) {
            XCTAssertEqual(($0 as? DatabaseError)?.isConstraintViolation, true)
        }
        XCTAssertThrowsError(try db.run("INSERT INTO missing VALUES (1)")) {
            XCTAssertEqual(($0 as? DatabaseError)?.isConstraintViolation, false)
        }
    }

    private func tempPath() -> String {
        FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString + ".sqlite").path
    }

    func testMigrateAppliesOnlyPendingSteps() throws {
        let path = tempPath()
        defer { try? FileManager.default.removeItem(atPath: path) }
        let v1 = ["CREATE TABLE a(x)"]
        try Database(path: path).migrate(v1)
        // Re-running step 1 would fail: the table exists.
        let db = try Database(path: path)
        try db.migrate(v1 + ["CREATE TABLE b(y)"])
        XCTAssertEqual(try db.userVersion(), 2)
        XCTAssertEqual(try db.query("SELECT name FROM sqlite_master ORDER BY name").map { $0["name"] },
                       [.text("a"), .text("b")])
    }

    func testFailedStepLeavesVersionAndSchemaUntouched() throws {
        let db = try Database(path: ":memory:")
        XCTAssertThrowsError(try db.migrate(["CREATE TABLE a(x)", "CREATE TABLE a(x)"]))
        XCTAssertEqual(try db.userVersion(), 1)
        XCTAssertEqual(try db.query("SELECT count(*) AS n FROM sqlite_master")[0]["n"], .int(1))
    }

    func testRebuildingAParentTableKeepsItsChildren() throws {
        let db = try Database(path: ":memory:")
        let v1 = """
            CREATE TABLE p(id INTEGER PRIMARY KEY);
            CREATE TABLE c(p INTEGER REFERENCES p(id) ON DELETE CASCADE);
            INSERT INTO p VALUES (1); INSERT INTO c VALUES (1);
            """
        let rebuild = """
            CREATE TABLE p_new(id INTEGER PRIMARY KEY, extra TEXT);
            INSERT INTO p_new(id) SELECT id FROM p;
            DROP TABLE p;
            ALTER TABLE p_new RENAME TO p;
            """
        try db.migrate([v1, rebuild])
        XCTAssertEqual(try db.query("SELECT count(*) AS n FROM c")[0]["n"], .int(1))
        XCTAssertThrowsError(try db.run("INSERT INTO c VALUES (99)"), "foreign keys are back on")
    }

    func testMigrationLeavingDanglingReferencesIsRolledBack() throws {
        let db = try Database(path: ":memory:")
        let v1 = """
            CREATE TABLE p(id INTEGER PRIMARY KEY);
            CREATE TABLE c(p INTEGER REFERENCES p(id));
            INSERT INTO p VALUES (1); INSERT INTO c VALUES (1);
            """
        XCTAssertThrowsError(try db.migrate([v1, "DELETE FROM p"]))
        XCTAssertEqual(try db.userVersion(), 1)
        XCTAssertEqual(try db.query("SELECT count(*) AS n FROM p")[0]["n"], .int(1))
    }

    func testQueryRefusesASecondStatement() throws {
        let db = try Database(path: ":memory:")
        try db.execute("CREATE TABLE t(a)")
        XCTAssertThrowsError(try db.run("INSERT INTO t VALUES (1); INSERT INTO t VALUES (2)"))
        XCTAssertNoThrow(try db.run("INSERT INTO t VALUES (3);  \n"))
    }

    func testDatabaseFromNewerAppIsRefused() throws {
        let db = try Database(path: ":memory:")
        try db.migrate(["CREATE TABLE a(x)", "CREATE TABLE b(x)"])
        XCTAssertThrowsError(try db.migrate(["CREATE TABLE a(x)"])) { error in
            XCTAssertEqual(error as? DatabaseError, .newerSchema(found: 2, known: 1))
        }
    }
}
