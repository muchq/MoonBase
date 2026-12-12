import PodcastKit
import XCTest

final class ShowNotesTests: XCTestCase {
    private func notes(_ html: String) -> String { ShowNotes.markdown(fromHTML: html) }

    func testPlainTextPassesThrough() {
        XCTAssertEqual(notes("Tim joins the show."), "Tim joins the show.")
    }

    func testParagraphsAreSeparatedByABlankLine() {
        XCTAssertEqual(notes("<p>One.</p>\n  <p>Two.</p>"), "One.\n\nTwo.")
    }

    func testABreakIsANewline() {
        XCTAssertEqual(notes("One.<br>Two.<br/>Three.<BR />"), "One.\nTwo.\nThree.")
    }

    func testListItemsAreBulleted() {
        XCTAssertEqual(notes("<ul><li>First</li><li>Second</li></ul>"), "• First\n• Second")
    }

    func testAWebLinkKeepsItsTextAndTarget() {
        XCTAssertEqual(
            notes(#"Visit <a href="https://megaphone.fm/adchoices">megaphone.fm/adchoices</a>."#),
            "Visit [megaphone.fm/adchoices](https://megaphone.fm/adchoices).")
    }

    func testALinkThatIsNotTheWebIsJustText() {
        XCTAssertEqual(notes(#"<a href="javascript:alert(1)">click</a>"#), "click")
    }

    func testABareWebAddressBecomesALink() {
        XCTAssertEqual(notes("More at https://example.com/show."),
                       "More at [https://example.com/show](https://example.com/show).")
    }

    func testEntitiesAreDecoded() {
        XCTAssertEqual(notes("Tom &amp; Jerry&#8217;s &quot;Q&quot; &lt;3&nbsp;&#x2014; ok"),
                       "Tom & Jerry’s \"Q\" <3 — ok")
    }

    func testMarkdownCharactersInTheTextStayLiteral() {
        XCTAssertEqual(notes("2*3_[x]`y`\\"), #"2\*3\_\[x\]\`y\`\\"#)
    }

    func testScriptsAndStylesAreDropped() {
        XCTAssertEqual(notes("<style>p{color:red}</style>Hi<script>alert(1)</script>"), "Hi")
    }

    func testWhitespaceCollapsesAndBlankLinesDoNotPileUp() {
        XCTAssertEqual(notes("  a \n\t b <p></p><p></p><p>c</p>  "), "a b\n\nc")
    }

    func testOtherTagsAreStripped() {
        XCTAssertEqual(notes("<div><strong>Bold</strong> <em>claim</em></div>"), "Bold claim")
    }
}
