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
                       #"Tom \& Jerry’s "Q" \<3 — ok"#, "escaped, so Markdown shows them as written")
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

    func testALessThanThatStartsNoTagIsText() {
        XCTAssertEqual(notes("x < y and z > w. I <3 this. <b>Bold</b> end"), "x \\< y and z > w. I \\<3 this. Bold end")
    }

    func testABareAddressKeepsBalancedParensAndDropsWrappingPunctuation() {
        XCTAssertEqual(notes("See https://en.wikipedia.org/wiki/Foo_(bar) now"),
                       #"See [https://en.wikipedia.org/wiki/Foo\_(bar)](https://en.wikipedia.org/wiki/Foo_%28bar%29) now"#)
        XCTAssertEqual(notes("[https://a.com] 'https://b.com'"),
                       #"\[[https://a.com](https://a.com)\] '[https://b.com](https://b.com)'"#)
    }

    func testDecodedTextIsNotDecodedAgainByMarkdown() {
        XCTAssertEqual(notes("&amp;lt;p&amp;gt; &amp;copy;"), #"\&lt;p\&gt; \&copy;"#)
    }

    func testTildesStayLiteral() {
        XCTAssertEqual(notes("Costs ~5 to ~10"), #"Costs \~5 to \~10"#)
    }

    func testOnlyTheHrefAttributeIsTheTarget() {
        XCTAssertEqual(notes(#"<a data-href="https://bad.com" href="https://good.com">t</a>"#), "[t](https://good.com)")
    }

    func testATargetCannotEscapeItsParens() {
        XCTAssertEqual(notes(#"<a href="https://a.com/x\">t</a>"#), "[t](https://a.com/x%5C)")
    }

    func testAQuotedGreaterThanDoesNotEndTheTag() {
        XCTAssertEqual(notes(#"<a href="https://a.com" title="x>y">t</a>"#), "[t](https://a.com)")
    }

    func testAnAngleBracketedAddressIsKept() {
        XCTAssertEqual(notes("Write to <host@show.com> or <https://y.com>"),
                       #"Write to \<host@show.com> or \<[https://y.com](https://y.com)>"#)
    }

    func testALinkWithNoTextIsDropped() {
        XCTAssertEqual(notes(#"a<a href="https://x.com"></a>b"#), "ab")
    }

    /// As in HTML parsing, a new `<a>` closes the one still open.
    func testALinkOpenedInsideALinkClosesTheFirst() {
        XCTAssertEqual(
            notes(#"<a href="https://a.com">one <a href="https://b.com">two</a>"#),
            "[one](https://a.com) [two](https://b.com)")
    }

    func testAnUnclosedLinkKeepsItsText() {
        XCTAssertEqual(notes(#"Read <a href="https://x.com">this"#), "Read this")
    }

    func testCommentsAreDropped() {
        XCTAssertEqual(notes("a<!-- <p>hidden</p> -->b"), "ab")
    }

    func testSpacesAndParensInATargetAreEncoded() {
        XCTAssertEqual(notes(#"<a href="https://x.com/a b(c)">t</a>"#), "[t](https://x.com/a%20b%28c%29)")
    }
}
