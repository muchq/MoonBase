// glosses writes the WordNet definition of each word in a list, as JSON:
// word -> [part of speech, gloss] or [part of speech, gloss, base form].
// Words WordNet lacks are left out.
package main

import (
	"bufio"
	"encoding/json"
	"flag"
	"log"
	"os"
	"strings"

	"github.com/muchq/moonbase/domains/games/libs/wordnet"
)

func main() {
	dict := flag.String("dict", "", "WordNet dict directory")
	words := flag.String("words", "", "word list, one per line")
	out := flag.String("out", "", "definitions JSON to write")
	license := flag.String("license", "", "WordNet license to write")
	flag.Parse()

	wn, err := wordnet.Load(*dict)
	if err != nil {
		log.Fatal(err)
	}
	in, err := os.Open(*words)
	if err != nil {
		log.Fatal(err)
	}
	defs := map[string][]string{}
	s := bufio.NewScanner(in)
	for s.Scan() {
		w := strings.ToLower(strings.TrimSpace(s.Text()))
		if e, ok := wn.Define(w); ok {
			defs[w] = []string{e.POS, e.Gloss}
			if e.Base != "" {
				defs[w] = append(defs[w], e.Base)
			}
		}
	}
	if err := s.Err(); err != nil {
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
