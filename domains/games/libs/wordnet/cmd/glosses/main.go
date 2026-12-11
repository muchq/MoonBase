// glosses writes the WordNet definition of each word in a list, as JSON:
// word -> [part of speech, gloss] or [part of speech, gloss, base form].
// An overrides file's rows replace WordNet's; words neither defines are
// left out.
package main

import (
	"encoding/json"
	"flag"
	"log"
	"os"

	"github.com/muchq/moonbase/domains/games/libs/wordnet"
)

func main() {
	dict := flag.String("dict", "", "WordNet dict directory")
	words := flag.String("words", "", "word list, one per line")
	out := flag.String("out", "", "definitions JSON to write")
	license := flag.String("license", "", "WordNet license to write")
	overridesPath := flag.String("overrides", "", "optional TSV of rows that replace WordNet's")
	flag.Parse()

	wn, err := wordnet.Load(*dict)
	if err != nil {
		log.Fatal(err)
	}
	in, err := os.Open(*words)
	if err != nil {
		log.Fatal(err)
	}
	var overrides map[string][]string
	if *overridesPath != "" {
		f, err := os.Open(*overridesPath)
		if err != nil {
			log.Fatal(err)
		}
		overrides, err = wordnet.ReadOverrides(f)
		f.Close()
		if err != nil {
			log.Fatal(err)
		}
	}
	defs, err := wn.Glosses(in, overrides)
	if err != nil {
		log.Fatal(err)
	}
	j, err := json.Marshal(defs)
	if err != nil {
		log.Fatal(err)
	}
	if err := os.WriteFile(*out, j, 0o644); err != nil {
		log.Fatal(err)
	}
	text, err := wordnet.License(*dict)
	if err != nil {
		log.Fatal(err)
	}
	if err := os.WriteFile(*license, []byte(text), 0o644); err != nil {
		log.Fatal(err)
	}
}
