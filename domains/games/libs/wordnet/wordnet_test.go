package wordnet

import (
	"os"
	"path/filepath"
	"testing"
)

// fixture writes a tiny WordNet database: the license header the real files
// open with, index lines, data lines with glosses and examples, and an
// exception list.
func fixture(t *testing.T) string {
	t.Helper()
	dir := t.TempDir()
	header := "  1 This software and database is being provided to you  \n  2 WordNet 3.1 Copyright 2011 by Princeton University.  \n"
	files := map[string]string{
		"index.noun": header +
			"jig n 2 1 @ 2 0 00000100 00000200  \n" +
			"cast n 1 1 @ 1 0 00000300  \n" +
			"goose n 1 1 @ 1 0 00000400  \n" +
			"warm n 1 0 1 0 00000500  \n" +
			"lin n 1 1 @ 1 0 00000900  \n" +
			"ash n 2 1 @ 2 0 00001000 00001100  \n",
		"index.verb": header +
			"jig v 1 1 @ 1 0 00000600  \n" +
			"cast v 1 1 @ 1 5 00000700  \n",
		"index.adj": header +
			"warm a 1 1 & 1 3 00000800  \n",
		"index.adv": header,
		"data.noun": header +
			"00000100 03 n 01 jig 0 000 | a quick lively dance; \"they danced a jig\"  \n" +
			"00000200 03 n 01 jig 0 000 | a device that holds a tool  \n" +
			"00000300 03 n 01 cast 0 000 | the actors in a play  \n" +
			"00000400 03 n 01 goose 0 000 | web-footed water bird  \n" +
			"00000500 03 n 01 warm 0 000 | a warming  \n" +
			"00000900 18 n 02 Lin 0 Maya_Lin 0 000 | United States sculptor  \n" +
			"00001000 18 n 01 Ash 0 000 | a proper name, first  \n" +
			"00001100 27 n 01 ash 0 000 | the residue that remains when something is burned  \n",
		"data.verb": header +
			"00000600 03 v 01 jig 0 000 | dance a jig  \n" +
			"00000700 03 v 01 cast 0 000 | throw forcefully; \"cast a stone\"  \n",
		"data.adj": header +
			"00000800 03 a 01 warm 0 000 | having or producing a comfortable degree of heat  \n",
		"data.adv": header,
		"noun.exc": "geese goose\n",
		"verb.exc": "",
		"adj.exc":  "",
		"adv.exc":  "",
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

func TestThePartOfSpeechMostOftenSeenInTextWins(t *testing.T) {
	// cast: noun tagged once, verb five times.
	if got, _ := load(t).Define("cast"); got.POS != "verb" || got.Gloss != "throw forcefully" {
		t.Fatalf("Define(cast) = %+v", got)
	}
	// warm: an untagged noun loses to a tagged adjective.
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
