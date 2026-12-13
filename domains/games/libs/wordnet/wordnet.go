// Package wordnet reads Princeton WordNet's database files: enough to give a
// word its most common sense's gloss.
package wordnet

import (
	"bufio"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
)

// Entry is a word's most common sense. Base is the lemma an inflected word is
// defined through, empty when the word is defined as itself.
type Entry struct {
	POS   string
	Gloss string
	Base  string
}

type pos struct{ file, name, senseType string }

// Tie order: the most frequent part of speech overall comes first. senseType
// is the digit index.sense keys use; adjective satellites (5) count as 3.
var parts = []pos{{"noun", "noun", "1"}, {"verb", "verb", "2"}, {"adj", "adjective", "3"}, {"adv", "adverb", "4"}}

// Morphy's detachment rules, per part of speech.
var suffixes = map[string][][2]string{
	"noun": {{"s", ""}, {"ses", "s"}, {"xes", "x"}, {"zes", "z"}, {"ches", "ch"}, {"shes", "sh"}, {"men", "man"}, {"ies", "y"}},
	"verb": {{"s", ""}, {"ies", "y"}, {"es", "e"}, {"es", ""}, {"ed", "e"}, {"ed", ""}, {"ing", "e"}, {"ing", ""}},
	"adj":  {{"er", ""}, {"est", ""}, {"er", "e"}, {"est", "e"}},
}

// A sense WordNet itself labels a slur or an obscenity defines nothing a word
// game should show.
var labelledOffensive = regexp.MustCompile(`(?i)ethnic slur|\b(offensive|obscene|derogatory|disparaging)( and insulting)? (term|name|word)s?\b`)

// A synset's gloss, and the words it lists in lower case: a capitalized word
// is a proper name, which defines nothing in a word game.
type synset struct {
	gloss  string
	common map[string]bool
}

// parseSynset reads "offset lex_filenum ss_type w_cnt word lex_id...".
func parseSynset(head, gloss string) synset {
	ss := synset{gloss: trimGloss(gloss), common: map[string]bool{}}
	f := strings.Fields(head)
	if len(f) < 4 {
		return ss
	}
	n, err := strconv.ParseInt(f[3], 16, 32)
	if err != nil {
		return ss
	}
	for i := 0; i < int(n) && 5+2*i <= len(f); i++ {
		w := f[4+2*i]
		if j := strings.IndexByte(w, '('); j >= 0 { // adjective markers: "galore(ip)"
			w = w[:j]
		}
		if w == strings.ToLower(w) {
			ss.common[w] = true
		}
	}
	return ss
}

type WordNet struct {
	glosses    map[string]map[string]string // part -> lemma -> first fit sense's gloss
	seen       map[string]map[string]int    // part -> lemma -> tagged occurrences
	exceptions map[string][]string          // inflected -> bases, any part
}

func Load(dir string) (*WordNet, error) {
	w := &WordNet{glosses: map[string]map[string]string{}, seen: map[string]map[string]int{}, exceptions: map[string][]string{}}
	for _, p := range parts {
		synsets := map[string]synset{}
		if err := eachLine(filepath.Join(dir, "data."+p.file), func(line string) {
			if i := strings.Index(line, " | "); i >= 0 {
				synsets[line[:strings.IndexByte(line, ' ')]] = parseSynset(line[:i], line[i+3:])
			}
		}); err != nil {
			return nil, err
		}
		glosses := map[string]string{}
		if err := eachLine(filepath.Join(dir, "index."+p.file), func(line string) {
			f := strings.Fields(line)
			// lemma pos synset_cnt p_cnt [ptr...] sense_cnt tagsense_cnt offset...
			if len(f) < 4 {
				return
			}
			ptrs, err := strconv.Atoi(f[3])
			if err != nil || len(f) < 7+ptrs {
				return
			}
			// Offsets come most frequent sense first.
			for _, offset := range f[6+ptrs:] {
				if ss := synsets[offset]; ss.common[f[0]] && ss.gloss != "" && !labelledOffensive.MatchString(ss.gloss) {
					glosses[f[0]] = ss.gloss
					return
				}
			}
		}); err != nil {
			return nil, err
		}
		w.glosses[p.file] = glosses
		w.seen[p.file] = map[string]int{}
		if err := eachLine(filepath.Join(dir, p.file+".exc"), func(line string) {
			if f := strings.Fields(line); len(f) >= 2 {
				w.exceptions[f[0]] = append(w.exceptions[f[0]], f[1:]...)
			}
		}); err != nil {
			return nil, err
		}
	}
	// sense_key synset_offset sense_number tag_cnt, where sense_key is
	// lemma%ss_type:lex_filenum:lex_id:head_word:head_id.
	if err := eachLine(filepath.Join(dir, "index.sense"), func(line string) {
		f := strings.Fields(line)
		if len(f) < 4 {
			return
		}
		i := strings.IndexByte(f[0], '%')
		if i < 0 || i+1 >= len(f[0]) {
			return
		}
		ssType := f[0][i+1 : i+2]
		if ssType == "5" {
			ssType = "3"
		}
		n, _ := strconv.Atoi(f[3])
		for _, p := range parts {
			if p.senseType == ssType {
				w.seen[p.file][f[0][:i]] += n
			}
		}
	}); err != nil {
		return nil, err
	}
	return w, nil
}

// Define gives a word's sense from whichever reading of it WordNet's corpus
// tagged most often: the word itself or an irregular form's base (men is
// mostly man), in any part of speech. A word that is neither is defined
// through a regular base, found by morphy's suffix rules.
func (w *WordNet) Define(word string) (Entry, bool) {
	if e, ok := w.best(word, append([]string{word}, w.exceptions[word]...), nil); ok {
		return e, true
	}
	return w.best(word, nil, func(p pos) []string {
		var bases []string
		for _, s := range suffixes[p.file] {
			if strings.HasSuffix(word, s[0]) && len(word) > len(s[0]) {
				bases = append(bases, strings.TrimSuffix(word, s[0])+s[1])
			}
		}
		return bases
	})
}

// best picks the candidate lemma and part of speech seen most often, the
// earliest candidate and part on a tie. Candidates are the same for every part
// unless perPart gives them.
func (w *WordNet) best(word string, candidates []string, perPart func(pos) []string) (Entry, bool) {
	var best Entry
	most := -1
	for _, p := range parts {
		lemmas := candidates
		if perPart != nil {
			lemmas = perPart(p)
		}
		for _, lemma := range lemmas {
			gloss, ok := w.glosses[p.file][lemma]
			if !ok || w.seen[p.file][lemma] <= most {
				continue
			}
			most = w.seen[p.file][lemma]
			best = Entry{POS: p.name, Gloss: gloss}
			if lemma != word {
				best.Base = lemma
			}
		}
	}
	return best, most >= 0
}

// Glosses defines each word of a list, one per line, as a definitions.json
// row: [part of speech, gloss] or [part of speech, gloss, base]. A word's
// override row wins over WordNet; words neither defines are left out.
func (w *WordNet) Glosses(words io.Reader, overrides map[string][]string) (map[string][]string, error) {
	defs := map[string][]string{}
	s := bufio.NewScanner(words)
	for s.Scan() {
		word := strings.ToLower(strings.TrimSpace(s.Text()))
		if row, ok := overrides[word]; ok {
			defs[word] = row
		} else if e, ok := w.Define(word); ok {
			defs[word] = []string{e.POS, e.Gloss}
			if e.Base != "" {
				defs[word] = append(defs[word], e.Base)
			}
		}
	}
	return defs, s.Err()
}

// ReadOverrides reads rows that replace WordNet's, for words whose everyday
// sense it lacks or doesn't rank first: "word<TAB>part of speech<TAB>gloss
// [<TAB>base]", skipping blank lines and # comments.
func ReadOverrides(r io.Reader) (map[string][]string, error) {
	names := map[string]bool{}
	for _, p := range parts {
		names[p.name] = true
	}
	rows := map[string][]string{}
	s := bufio.NewScanner(r)
	for n := 1; s.Scan(); n++ {
		line := s.Text()
		if strings.TrimSpace(line) == "" || strings.HasPrefix(line, "#") {
			continue
		}
		f := strings.Split(line, "\t")
		switch {
		case len(f) < 3 || len(f) > 4 || f[2] == "":
			return nil, fmt.Errorf("override line %d: want word, part of speech, gloss and an optional base", n)
		case f[0] != strings.ToLower(f[0]) || f[0] == "":
			return nil, fmt.Errorf("override line %d: %q is not a lowercase word", n, f[0])
		case !names[f[1]]:
			return nil, fmt.Errorf("override line %d: unknown part of speech %q", n, f[1])
		case rows[f[0]] != nil:
			return nil, fmt.Errorf("override line %d: %q overridden twice", n, f[0])
		}
		rows[f[0]] = f[1:]
	}
	return rows, s.Err()
}

// License is the notice WordNet's data files open with, one line per line.
func License(dir string) (string, error) {
	var b strings.Builder
	err := eachLine(filepath.Join(dir, "data.noun"), func(line string) {
		if !strings.HasPrefix(line, "  ") {
			return
		}
		text := strings.TrimSpace(line)
		if i := strings.IndexByte(text, ' '); i >= 0 {
			text = text[i+1:]
		} else {
			text = ""
		}
		b.WriteString(strings.TrimSpace(text) + "\n")
	})
	return b.String(), err
}

// trimGloss keeps a gloss's definition, dropping the quoted examples that
// follow "; " or ": ".
func trimGloss(g string) string {
	g = strings.TrimSpace(g)
	for _, sep := range []string{`; "`, `: "`} {
		if i := strings.Index(g, sep); i > 0 {
			g = g[:i]
		}
	}
	return strings.TrimSpace(strings.TrimSuffix(g, ";"))
}

func eachLine(path string, f func(string)) error {
	file, err := os.Open(path)
	if err != nil {
		return err
	}
	defer file.Close()
	s := bufio.NewScanner(file)
	s.Buffer(make([]byte, 1<<20), 1<<20)
	for s.Scan() {
		f(s.Text())
	}
	return s.Err()
}
