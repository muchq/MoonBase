package wordnet

import (
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"
)

// fixture writes a tiny WordNet database: the license header the real files
// open with, index lines, data lines with glosses and examples, exception
// lists, and index.sense's tagged-occurrence counts.
func fixture(t *testing.T) string {
	t.Helper()
	dir := t.TempDir()
	header := "  1 This software and database is being provided to you  \n  2 WordNet 3.1 Copyright 2011 by Princeton University.  \n"
	files := map[string]string{
		"index.noun": header +
			"jig n 2 1 @ 2 0 00000100 00000200  \n" +
			"cast n 1 1 @ 1 1 00000300  \n" +
			"goose n 1 1 @ 1 0 00000400  \n" +
			"warm n 1 0 1 1 00000500  \n" +
			"lin n 1 1 @ 1 0 00000900  \n" +
			"ash n 2 1 @ 2 0 00001000 00001100  \n" +
			"big n 1 1 @ 1 0 00001200  \n" +
			"axis n 1 1 @ 1 0 00001400  \n" +
			"man n 1 1 @ 1 1 00001500  \n" +
			"men n 1 1 @ 1 0 00001600  \n" +
			"puss n 2 1 @ 2 0 00001800 00001900  \n" +
			"taco n 1 1 @ 1 0 00002000  \n" +
			"cow n 1 1 @ 1 0 00002100  \n",
		"index.verb": header +
			"jig v 1 1 @ 1 0 00000600  \n" +
			"cast v 1 1 @ 1 1 00000700  \n",
		"index.adj": header +
			"warm a 1 1 & 1 1 00000800  \n" +
			"galore a 1 0 1 0 00001300  \n",
		"index.adv": header,
		"data.noun": header +
			"00000100 03 n 01 jig 0 000 | a quick lively dance; \"they danced a jig\"  \n" +
			"00000200 03 n 01 jig 0 000 | a device that holds a tool  \n" +
			"00000300 03 n 01 cast 0 000 | the actors in a play  \n" +
			"00000400 03 n 01 goose 0 000 | web-footed water bird  \n" +
			"00000500 03 n 01 warm 0 000 | a warming  \n" +
			"00000900 18 n 02 Lin 0 Maya_Lin 0 000 | United States sculptor  \n" +
			"00001000 18 n 01 Ash 0 000 | a proper name, first  \n" +
			"00001100 27 n 01 ash 0 000 | the residue that remains when something is burned  \n" +
			"00001200 03 n 0b a 0 b 0 c 0 d 0 e 0 f 0 g 0 h 0 i 0 j 0 big 0 000 | the eleventh word's sense  \n" +
			"00001400 03 n 01 axis 0 000 | a straight line  \n" +
			"00001500 18 n 01 man 0 000 | an adult person who is male  \n" +
			"00001600 14 n 01 men 0 000 | the force of workers available  \n" +
			"00001800 08 n 01 puss 0 000 | obscene terms for female genitals  \n" +
			"00001900 05 n 01 puss 0 000 | a cat  \n" +
			"00002000 18 n 01 taco 0 000 | (ethnic slur) offensive term for a person of Mexican descent  \n" +
			"00002100 05 n 01 cow 0 000 | female of domestic cattle: \"`moo-cow' is a child's term\"  \n",
		"data.verb": header +
			"00000600 03 v 01 jig 0 000 | dance a jig  \n" +
			"00000700 03 v 01 cast 0 000 | throw forcefully; \"cast a stone\"  \n",
		"data.adj": header +
			"00000800 03 a 01 warm 0 000 | having or producing a comfortable degree of heat  \n" +
			"00001300 00 s 01 galore(ip) 0 000 | in great numbers;  \n",
		"data.adv": header,
		"noun.exc": "geese goose\naxes ax axis\nmen man\n",
		"verb.exc": "",
		"adj.exc":  "",
		"adv.exc":  "",
		"index.sense": "cast%1:14:00:: 00000300 1 1\n" +
			"cast%2:35:00:: 00000700 1 5\n" +
			"man%1:18:00:: 00001500 1 20\n" +
			"warm%1:04:00:: 00000500 1 1\n" +
			"warm%3:00:01:: 00000800 1 3\n",
	}
	for name, body := range files {
		if err := os.WriteFile(filepath.Join(dir, name), []byte(body), 0o644); err != nil {
			t.Fatal(err)
		}
	}
	return dir
}

func load(t *testing.T) *WordNet {
	t.Helper()
	wn, err := Load(fixture(t))
	if err != nil {
		t.Fatal(err)
	}
	return wn
}

func TestALemmaGetsItsFirstSenseWithoutTheExamples(t *testing.T) {
	got, ok := load(t).Define("jig")
	want := Entry{POS: "noun", Gloss: "a quick lively dance"}
	if !ok || got != want {
		t.Fatalf("Define(jig) = %+v, %v; want %+v", got, ok, want)
	}
}

// index.sense counts tagged occurrences; index files' tagsense_cnt only
// counts senses, and ties here for both words.
func TestThePartOfSpeechMostOftenSeenInTextWins(t *testing.T) {
	// cast: noun tagged once, verb five times.
	if got, _ := load(t).Define("cast"); got.POS != "verb" || got.Gloss != "throw forcefully" {
		t.Fatalf("Define(cast) = %+v", got)
	}
	// warm: a noun seen once loses to an adjective seen three times.
	if got, _ := load(t).Define("warm"); got.POS != "adjective" {
		t.Fatalf("Define(warm) = %+v", got)
	}
}

func TestAnInflectionDefinesItsBase(t *testing.T) {
	wn := load(t)
	if got, ok := wn.Define("jigs"); !ok || got.Base != "jig" || got.Gloss != "a quick lively dance" {
		t.Fatalf("Define(jigs) = %+v, %v", got, ok)
	}
	if got, ok := wn.Define("casting"); !ok || got.Base != "cast" || got.POS != "verb" {
		t.Fatalf("Define(casting) = %+v, %v", got, ok)
	}
}

func TestAnIrregularFormComesFromTheExceptionList(t *testing.T) {
	if got, ok := load(t).Define("geese"); !ok || got.Base != "goose" {
		t.Fatalf("Define(geese) = %+v, %v", got, ok)
	}
}

func TestAProperNameIsNoDefinition(t *testing.T) {
	wn := load(t)
	if got, ok := wn.Define("lin"); ok {
		t.Fatalf("Define(lin) = %+v, want none", got)
	}
	if got, _ := wn.Define("ash"); got.Gloss != "the residue that remains when something is burned" {
		t.Fatalf("Define(ash) = %+v", got)
	}
}

// w_cnt is hex: "0b" is eleven words.
func TestASynsetWithTenOrMoreWordsListsThemAll(t *testing.T) {
	if got, ok := load(t).Define("big"); !ok || got.Gloss != "the eleventh word's sense" {
		t.Fatalf("Define(big) = %+v, %v", got, ok)
	}
}

func TestAnAdjectiveIsFoundPastItsPositionMarker(t *testing.T) {
	if got, ok := load(t).Define("galore"); !ok || got.Gloss != "in great numbers" {
		t.Fatalf("Define(galore) = %+v, %v", got, ok)
	}
}

func TestAnExceptionWithSeveralBasesTriesEach(t *testing.T) {
	if got, ok := load(t).Define("axes"); !ok || got.Base != "axis" {
		t.Fatalf("Define(axes) = %+v, %v", got, ok)
	}
}

// definitions.json rows, as Definitions.swift reads them.
func TestGlossesAreRowsOfPartOfSpeechGlossAndBase(t *testing.T) {
	got, err := load(t).Glosses(strings.NewReader("Coal\njig\ngeese\nzzz\n"), nil)
	if err != nil {
		t.Fatal(err)
	}
	want := map[string][]string{
		"jig":   {"noun", "a quick lively dance"},
		"geese": {"noun", "web-footed water bird", "goose"},
	}
	if !reflect.DeepEqual(got, want) {
		t.Fatalf("Glosses = %v, want %v", got, want)
	}
}

// WordNet's only "max" is street slang for GHB; the checked-in overrides
// give such words their everyday sense, and define words WordNet lacks.
func TestAnOverrideReplacesWordNetsRow(t *testing.T) {
	overrides := map[string][]string{
		"jig":      {"noun", "a dance"},
		"zzz":      {"noun", "sleep", "zz"},
		"unlisted": {"noun", "not in the word list"},
	}
	got, err := load(t).Glosses(strings.NewReader("jig\ngeese\nzzz\n"), overrides)
	if err != nil {
		t.Fatal(err)
	}
	want := map[string][]string{
		"jig":   {"noun", "a dance"},
		"geese": {"noun", "web-footed water bird", "goose"},
		"zzz":   {"noun", "sleep", "zz"},
	}
	if !reflect.DeepEqual(got, want) {
		t.Fatalf("Glosses = %v, want %v", got, want)
	}
}

func TestOverridesAreTabSeparatedRows(t *testing.T) {
	got, err := ReadOverrides(strings.NewReader("# word\tpart\tgloss\tbase\n\nmax\tnoun\tthe largest possible quantity\nmaxes\tnoun\tthe largest possible quantity\tmax\n"))
	if err != nil {
		t.Fatal(err)
	}
	want := map[string][]string{
		"max":   {"noun", "the largest possible quantity"},
		"maxes": {"noun", "the largest possible quantity", "max"},
	}
	if !reflect.DeepEqual(got, want) {
		t.Fatalf("ReadOverrides = %v, want %v", got, want)
	}
}

func TestAMalformedOverrideIsAnError(t *testing.T) {
	for _, row := range []string{"max\n", "max\tnoun\n", "max\tnoun\tgloss\tbase\textra\n", "max\tnoun\t\n", "max\tpronoun\tgloss\n", "Max\tnoun\tgloss\n", "max\tnoun\ta\nmax\tnoun\tb\n"} {
		if _, err := ReadOverrides(strings.NewReader(row)); err == nil {
			t.Errorf("ReadOverrides(%q) succeeded", row)
		}
	}
}

// men is a lemma (a workforce) but mostly the plural of man.
func TestAnIrregularFormMoreOftenSeenAsItsBaseIsDefinedThroughIt(t *testing.T) {
	if got, ok := load(t).Define("men"); !ok || got.Base != "man" || got.Gloss != "an adult person who is male" {
		t.Fatalf("Define(men) = %+v, %v", got, ok)
	}
}

func TestASlurOrObscenitySenseIsSkipped(t *testing.T) {
	wn := load(t)
	if got, _ := wn.Define("puss"); got.Gloss != "a cat" {
		t.Fatalf("Define(puss) = %+v", got)
	}
	if got, ok := wn.Define("taco"); ok {
		t.Fatalf("Define(taco) = %+v, want none", got)
	}
}

// WordNet's own labels, as its glosses word them; a gloss about contempt or
// profanity is still a definition.
func TestWhichGlossesAreLabelledOffensive(t *testing.T) {
	for gloss, want := range map[string]bool{
		"(ethnic slur) offensive term for a person of Italian descent": true,
		"an offensive name for an unskilled Asian laborer":             true,
		"obscene terms for feces":                                      true,
		"obscene words for unacceptable behavior":                      true,
		"derogatory terms for an American Indian woman":                true,
		"a disparaging term for a British person":                      true,
		"an offensive and insulting term for any Black African":        true,
		"profane or obscene expression usually of surprise or anger":   false,
		"treat with contempt":                                          false,
		"offensively bold":                                             false,
	} {
		if got := labelledOffensive.MatchString(gloss); got != want {
			t.Errorf("labelledOffensive(%q) = %v, want %v", gloss, got, want)
		}
	}
}

func TestAnExampleAfterAColonIsTrimmed(t *testing.T) {
	if got, _ := load(t).Define("cow"); got.Gloss != "female of domestic cattle" {
		t.Fatalf("Define(cow) = %+v", got)
	}
}

func TestAnUnknownWordHasNoEntry(t *testing.T) {
	if got, ok := load(t).Define("zzz"); ok {
		t.Fatalf("Define(zzz) = %+v, want none", got)
	}
}

func TestTheLicenseIsReadFromTheDataHeader(t *testing.T) {
	got, err := License(fixture(t))
	if err != nil {
		t.Fatal(err)
	}
	want := "This software and database is being provided to you\nWordNet 3.1 Copyright 2011 by Princeton University.\n"
	if got != want {
		t.Fatalf("License = %q, want %q", got, want)
	}
}
